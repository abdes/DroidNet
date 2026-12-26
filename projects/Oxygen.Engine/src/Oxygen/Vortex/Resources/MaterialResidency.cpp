//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <Oxygen/Base/Hash.h>
#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/ScopeGuard.h>
#include <Oxygen/Content/EvictionEvents.h>
#include <Oxygen/Content/IAssetLoader.h>
#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Core/Bindless/Generated.BindlessAbi.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/MaterialDomain.h>
#include <Oxygen/Data/MaterialTextureSlot.h>
#include <Oxygen/Data/PakFormat_render.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Nexus/IndexPool.h>
#include <Oxygen/Vortex/RendererTag.h>
#include <Oxygen/Vortex/Resources/ITextureResidency.h>
#include <Oxygen/Vortex/Resources/MaterialResidency.h>
#include <Oxygen/Vortex/Resources/ResidentMaterials.h>
#include <Oxygen/Vortex/Resources/ResidentTextures.h>
#include <Oxygen/Vortex/ScenePrep/Handles.h>
#include <Oxygen/Vortex/ScenePrep/MaterialRef.h>
#include <Oxygen/Vortex/Types/MaterialShadingConstants.h>
#include <Oxygen/Vortex/Types/ProceduralGridMaterialConstants.h>
#include <Oxygen/Vortex/Types/TextureRevision.h>
#include <Oxygen/Vortex/Upload/AtlasBuffer.h>
#include <Oxygen/Vortex/Upload/StagingProvider.h>
#include <Oxygen/Vortex/Upload/Types.h>
#include <Oxygen/Vortex/Upload/UploadCoordinator.h>

namespace oxygen::vortex::resources {

namespace {

  using upload::AtlasBuffer;

  //! The slots of a material that shaders sample.
  enum class Slot : std::uint8_t {
    kBaseColor,
    kNormal,
    kMetallic,
    kRoughness,
    kAmbientOcclusion,
    kEmissive,
    kCount,
  };
  template <typename T>
  using PerSlot = std::array<T, static_cast<std::size_t>(Slot::kCount)>;

  //! What `constants` has as the texture of `slot`.
  [[nodiscard]] auto IndexOf(
    MaterialShadingConstants& constants, const Slot slot) -> ShaderVisibleIndex&
  {
    switch (slot) {
    case Slot::kNormal:
      return constants.normal_texture_index;
    case Slot::kMetallic:
      return constants.metallic_texture_index;
    case Slot::kRoughness:
      return constants.roughness_texture_index;
    case Slot::kAmbientOcclusion:
      return constants.ambient_occlusion_texture_index;
    case Slot::kEmissive:
      return constants.emissive_texture_index;
    case Slot::kBaseColor:
    case Slot::kCount:
      break;
    }
    return constants.base_color_texture_index;
  }

  [[nodiscard]] auto NameOf(const Slot slot) -> std::string_view
  {
    constexpr auto kNames = PerSlot<std::string_view> {
      "base color",
      "normal",
      "metallic",
      "roughness",
      "ambient occlusion",
      "emissive",
    };
    return kNames.at(static_cast<std::size_t>(slot));
  }

  constexpr auto kSlots = PerSlot<Slot> {
    Slot::kBaseColor,
    Slot::kNormal,
    Slot::kMetallic,
    Slot::kRoughness,
    Slot::kAmbientOcclusion,
    Slot::kEmissive,
  };

  //! Why shaders cannot use the values of `material`.
  [[nodiscard]] auto FindFault(const data::MaterialAsset& material)
    -> std::optional<std::string>
  {
    constexpr float kReasonableScaleMax = 10.0F;

    const auto base_color = material.GetBaseColor();
    for (int i = 0; i < 4; ++i) {
      if (!std::isfinite(base_color[i])) {
        return "its base color has a value that is no finite number";
      }
      if (base_color[i] < 0.0F || base_color[i] > kReasonableScaleMax) {
        return "its base color is outside of 0 to 10";
      }
    }

    const auto metalness = material.GetMetalness();
    if (!std::isfinite(metalness) || metalness < 0.0F || metalness > 1.0F) {
      return "its metalness is outside of 0 to 1";
    }

    const auto roughness = material.GetRoughness();
    if (!std::isfinite(roughness) || roughness < 0.0F || roughness > 1.0F) {
      return "its roughness is outside of 0 to 1";
    }

    const auto normal_scale = material.GetNormalScale();
    if (!std::isfinite(normal_scale) || normal_scale < 0.0F) {
      return "its normal scale is negative, or no finite number";
    }

    const auto ambient_occlusion = material.GetAmbientOcclusion();
    if (!std::isfinite(ambient_occlusion) || ambient_occlusion < 0.0F
      || ambient_occlusion > 1.0F) {
      return "its ambient occlusion is outside of 0 to 1";
    }

    if (material.HasProceduralGrid()) {
      const auto grid_spacing = material.GetGridSpacing();
      if (!std::isfinite(std::get<0>(grid_spacing))
        || !std::isfinite(std::get<1>(grid_spacing))
        || std::abs(std::get<0>(grid_spacing)) <= math::Epsilon
        || std::abs(std::get<1>(grid_spacing)) <= math::Epsilon) {
        return "the spacing of its grid is zero, or no finite number";
      }
    }

    return std::nullopt;
  }

  //! The grid that `material` shows, or one that shows nothing.
  [[nodiscard]] auto ReadGrid(const data::MaterialAsset& material)
    -> ProceduralGridMaterialConstants
  {
    auto constants = ProceduralGridMaterialConstants {};

    if (!material.HasProceduralGrid()) {
      return constants;
    }

    const auto grid_spacing = material.GetGridSpacing();
    constants.grid_spacing
      = { std::get<0>(grid_spacing), std::get<1>(grid_spacing) };
    constants.grid_major_every = material.GetGridMajorEvery();
    constants.grid_line_thickness = material.GetGridLineThickness();
    constants.grid_major_thickness = material.GetGridMajorThickness();
    constants.grid_axis_thickness = material.GetGridAxisThickness();
    constants.grid_fade_start = material.GetGridFadeStart();
    constants.grid_fade_end = material.GetGridFadeEnd();

    const auto grid_minor_color = material.GetGridMinorColor();
    constants.grid_minor_color
      = { std::get<0>(grid_minor_color), std::get<1>(grid_minor_color),
          std::get<2>(grid_minor_color), std::get<3>(grid_minor_color) };

    const auto grid_major_color = material.GetGridMajorColor();
    constants.grid_major_color
      = { std::get<0>(grid_major_color), std::get<1>(grid_major_color),
          std::get<2>(grid_major_color), std::get<3>(grid_major_color) };

    const auto grid_axis_color_x = material.GetGridAxisColorX();
    constants.grid_axis_color_x
      = { std::get<0>(grid_axis_color_x), std::get<1>(grid_axis_color_x),
          std::get<2>(grid_axis_color_x), std::get<3>(grid_axis_color_x) };

    const auto grid_axis_color_y = material.GetGridAxisColorY();
    constants.grid_axis_color_y
      = { std::get<0>(grid_axis_color_y), std::get<1>(grid_axis_color_y),
          std::get<2>(grid_axis_color_y), std::get<3>(grid_axis_color_y) };

    const auto grid_origin_color = material.GetGridOriginColor();
    constants.grid_origin_color
      = { std::get<0>(grid_origin_color), std::get<1>(grid_origin_color),
          std::get<2>(grid_origin_color), std::get<3>(grid_origin_color) };

    return constants;
  }

  //! All that shaders read of a material, with the keys of its textures in
  //! place of their indices.
  struct MaterialValues {
    MaterialShadingConstants shading;
    ProceduralGridMaterialConstants grid;
    //! None in a slot that is not sampled: one of data without a texture, and
    //! all of a material that samples nothing, such as the default material.
    PerSlot<std::optional<content::ResourceKey>> textures;

    //! Bit by bit, so that no two materials are ever taken for one.
    auto operator==(const MaterialValues& other) const -> bool
    {
      return Bytes(shading) == Bytes(other.shading)
        && Bytes(grid) == Bytes(other.grid) && textures == other.textures;
    }

    struct Hash {
      auto operator()(const MaterialValues& values) const noexcept
        -> std::size_t
      {
        auto seed = std::size_t { 0U };
        HashCombine(seed, HashOf(Bytes(values.shading)));
        HashCombine(seed, HashOf(Bytes(values.grid)));
        for (const auto& key : values.textures) {
          HashCombine(seed, key.value_or(content::ResourceKey {}));
        }
        return seed;
      }
    };

  private:
    // Neither of the two types has a gap between its values.
    template <typename T>
    static auto Bytes(const T& values) -> std::array<char, sizeof(T)>
    {
      return std::bit_cast<std::array<char, sizeof(T)>>(values);
    }

    template <std::size_t N>
    static auto HashOf(const std::array<char, N>& bytes) -> std::size_t
    {
      return std::hash<std::string_view> {}({ bytes.data(), bytes.size() });
    }
  };

  [[nodiscard]] auto ReadValues(const data::MaterialAsset& material)
    -> MaterialValues
  {
    auto shading = MaterialShadingConstants {};
    const auto base_color = material.GetBaseColor();
    shading.base_color
      = { base_color[0], base_color[1], base_color[2], base_color[3] };
    const auto emissive = material.GetEmissiveFactor();
    shading.emissive_factor
      = { std::get<0>(emissive), std::get<1>(emissive), std::get<2>(emissive) };
    shading.metalness = material.GetMetalness();
    shading.roughness = material.GetRoughness();
    shading.normal_scale = material.GetNormalScale();
    shading.ambient_occlusion = material.GetAmbientOcclusion();
    shading.alpha_cutoff = material.GetAlphaCutoff();
    shading.flags = material.GetFlags();
    if (material.GetMaterialDomain() == data::MaterialDomain::kMasked) {
      shading.flags |= data::pak::render::kMaterialFlag_AlphaTest;
    }

    const auto sampling_of
      = [&](const data::MaterialTextureSlot slot) -> MaterialSlotSampling {
      const auto& sampling = material.GetTextureSampling(slot);
      return MakeMaterialSlotSampling(sampling.uv_set,
        { sampling.uv_scale[0], sampling.uv_scale[1] },
        { sampling.uv_offset[0], sampling.uv_offset[1] },
        sampling.uv_rotation_radians, material.GetTextureSamplerState(slot));
    };
    using TextureSlot = data::MaterialTextureSlot;
    shading.base_color_sampling = sampling_of(TextureSlot::kBaseColor);
    shading.normal_sampling = sampling_of(TextureSlot::kNormal);
    shading.metallic_sampling = sampling_of(TextureSlot::kMetallic);
    shading.roughness_sampling = sampling_of(TextureSlot::kRoughness);
    shading.ambient_occlusion_sampling
      = sampling_of(TextureSlot::kAmbientOcclusion);
    shading.emissive_sampling = sampling_of(TextureSlot::kEmissive);

    auto values = MaterialValues {
      .shading = shading,
      .grid = ReadGrid(material),
      .textures = {},
    };
    if ((material.GetFlags()
          & data::pak::render::kMaterialFlag_NoTextureSampling)
      == 0U) {
      const auto data_key = [](const content::ResourceKey key)
        -> std::optional<content::ResourceKey> {
        return key.IsPlaceholder() ? std::nullopt : std::optional { key };
      };
      values.textures = {
        material.GetBaseColorTextureKey(),
        data_key(material.GetNormalTextureKey()),
        data_key(material.GetMetallicTextureKey()),
        data_key(material.GetRoughnessTextureKey()),
        data_key(material.GetAmbientOcclusionTextureKey()),
        material.GetEmissiveTextureKey(),
      };
    }
    return values;
  }

  //! What shaders read now of a material whose textures are `held`.
  [[nodiscard]] auto ShadingOf(const MaterialValues& values,
    const PerSlot<TextureHold>& held, ITextureResidency& textures)
    -> MaterialShadingConstants
  {
    auto shading = values.shading;
    for (const auto slot : kSlots) {
      const auto& texture = held.at(static_cast<std::size_t>(slot));
      auto& index = IndexOf(shading, slot);
      // It says that the slot is not sampled, and the plain value alone counts.
      index = kInvalidShaderVisibleIndex;
      if (texture == nullptr) {
        continue;
      }
      if (texture->state == ResidentTexture::State::kComing
        && slot != Slot::kBaseColor) {
        // White, which stands in for it, is right for a picture only. Most of
        // an emission is black, so with white all would glow until it is there.
        if (slot == Slot::kEmissive) {
          shading.emissive_factor = {};
        }
        continue;
      }
      index = texture->type == TextureType::kTexture2D
        ? texture->index
        : textures.Hold(content::ResourceKey::kError)->index;
    }
    return shading;
  }

  [[nodiscard]] auto HaveSameTextures(
    MaterialShadingConstants left, MaterialShadingConstants right) -> bool
  {
    return std::ranges::all_of(kSlots, [&](const Slot slot) -> bool {
      return IndexOf(left, slot) == IndexOf(right, slot);
    });
  }

  [[nodiscard]] auto IsSameObject(
    const std::weak_ptr<const data::MaterialAsset>& known,
    const std::shared_ptr<const data::MaterialAsset>& material) noexcept -> bool
  {
    return !known.owner_before(material) && !material.owner_before(known);
  }

} // namespace

//=== MaterialResidency::Impl ===============================================//

class MaterialResidency::Impl {
public:
  Impl(observer_ptr<Graphics> gfx,
    observer_ptr<upload::UploadCoordinator> uploader,
    observer_ptr<upload::StagingProvider> provider,
    observer_ptr<ITextureResidency> textures,
    observer_ptr<content::IAssetLoader> asset_loader, Limits limits);

  ~Impl();

  OXYGEN_MAKE_NON_COPYABLE(Impl)
  OXYGEN_MAKE_NON_MOVABLE(Impl)

  auto OnFrameStart(frame::Slot slot) -> void;
  auto GetOrAllocate(const sceneprep::MaterialRef& material)
    -> sceneprep::MaterialHandle;
  auto EnsureFrameResources() -> void;
  [[nodiscard]] auto Materials() const noexcept -> const ResidentMaterials&
  {
    return materials_;
  }
  [[nodiscard]] auto ShadingSrv() const -> ShaderVisibleIndex
  {
    return SrvOf(*shading_buffer_);
  }
  [[nodiscard]] auto GridSrv() const -> ShaderVisibleIndex
  {
    return SrvOf(*grid_buffer_);
  }

private:
  using IndexPool = nexus::IndexPool<bindless::HeapIndex>;

  struct CallbackGate {
    std::mutex mutex;
    bool alive { true };
  };

  //! An asset that a row is made for. Only a weak pointer: the asset loader
  //! never evicts an asset that somebody holds.
  struct User {
    data::AssetKey key;
    std::weak_ptr<const data::MaterialAsset> object;
  };

  //! What only the residency needs to know of a row.
  struct Row {
    //! None when it is free.
    sceneprep::MaterialHandle handle;
    MaterialValues values;
    PerSlot<TextureHold> textures;
    std::vector<User> users;
    //! Of the first asset, for the log. Its key when it has no name.
    std::string name;
    bool dirty { false };
    bool given_up { false };
  };

  [[nodiscard]] auto RowOf(sceneprep::MaterialHandle handle) -> Row&
  {
    return rows_.at(handle.get());
  }
  auto AddUser(Row& row,
    const std::shared_ptr<const data::MaterialAsset>& material) -> void;
  auto MarkDirty(Row& row) -> void;
  auto ShowTextures() -> void;
  static auto ReportWrongShapes(const Row& row) -> void;

  //! Reads what the loader has given up since the last frame.
  auto TakeNotices() -> void;
  //! Has `row` leave when nobody needs any of its assets.
  auto GiveUp(Row& row) noexcept -> void;
  auto EvictUnneeded() -> void;
  auto Evict(Row& row) -> void;

  [[nodiscard]] auto SrvOf(AtlasBuffer& buffer) const -> ShaderVisibleIndex;
  [[nodiscard]] auto EnsureCapacity(AtlasBuffer& buffer) const -> bool;

  observer_ptr<Graphics> gfx_;
  observer_ptr<upload::UploadCoordinator> uploader_;
  observer_ptr<upload::StagingProvider> staging_;
  observer_ptr<ITextureResidency> textures_;
  observer_ptr<content::IAssetLoader> loader_;
  Limits limits_;

  std::shared_ptr<CallbackGate> callback_gate_;
  std::mutex notices_mutex_;
  std::vector<data::AssetKey> notices_;
  content::IAssetLoader::EvictionSubscription eviction_subscription_;

  IndexPool indices_;
  //! By the index of the handle, as the rows of `materials_`.
  std::vector<Row> rows_;
  std::unordered_map<MaterialValues, sceneprep::MaterialHandle,
    MaterialValues::Hash>
    by_values_;
  ResidentMaterials materials_;
  //! Of the textures, when all rows were compared with them last.
  TextureRevision seen_textures_;
  //! Those with impossible values, so that each is reported once.
  std::unordered_set<data::AssetKey> refused_;

  std::unique_ptr<AtlasBuffer> shading_buffer_;
  std::unique_ptr<AtlasBuffer> grid_buffer_;
  //! The rows that wait to be sent, each once.
  std::vector<std::uint32_t> dirty_;

  //! Those that leave when nobody needs them, each once. It has room for all
  //! rows, so to give one up needs no memory.
  std::vector<sceneprep::MaterialHandle> given_up_;
  std::size_t next_given_up_ { 0U };
};

MaterialResidency::Impl::Impl(const observer_ptr<Graphics> gfx,
  const observer_ptr<upload::UploadCoordinator> uploader,
  const observer_ptr<upload::StagingProvider> provider,
  const observer_ptr<ITextureResidency> textures,
  const observer_ptr<content::IAssetLoader> asset_loader, const Limits limits)
  : gfx_(gfx)
  , uploader_(uploader)
  , staging_(provider)
  , textures_(textures)
  , loader_(asset_loader)
  , limits_(limits)
{
  CHECK_NOTNULL_F(gfx_, "Graphics cannot be null");
  CHECK_NOTNULL_F(uploader_, "UploadCoordinator cannot be null");
  CHECK_NOTNULL_F(staging_, "StagingProvider cannot be null");
  CHECK_NOTNULL_F(textures_, "TextureResidency cannot be null");
  CHECK_NOTNULL_F(loader_, "IAssetLoader cannot be null");
  CHECK_GT_F(limits_.max_eviction_visits_per_frame, 0U);

  shading_buffer_ = std::make_unique<AtlasBuffer>(gfx_,
    std::uint32_t { sizeof(MaterialShadingConstants) }, "MaterialShading",
    bindless::generated::kMaterialsDomain);
  grid_buffer_ = std::make_unique<AtlasBuffer>(gfx_,
    std::uint32_t { sizeof(ProceduralGridMaterialConstants) }, "MaterialGrids",
    bindless::generated::kMaterialsDomain);

  callback_gate_ = std::make_shared<CallbackGate>();
  eviction_subscription_ = loader_->SubscribeResourceEvictions(
    data::MaterialAsset::ClassTypeId(),
    [gate = callback_gate_, this](const content::EvictionEvent& event) -> void {
      const std::scoped_lock lock(gate->mutex);
      if (!gate->alive || !event.asset_key.has_value()) {
        return;
      }
      LOG_F(2, "Eviction of material {} (reason={})",
        data::to_string(*event.asset_key), event.reason);
      const std::scoped_lock notices_lock(notices_mutex_);
      notices_.push_back(*event.asset_key);
    });
}

MaterialResidency::Impl::~Impl()
{
  {
    const std::scoped_lock lock(callback_gate_->mutex);
    callback_gate_->alive = false;
  }
  const auto telemetry = indices_.GetTelemetrySnapshot();
  LOG_SCOPE_F(INFO, "MaterialResidency Statistics");
  LOG_F(INFO, "materials added   : {}", telemetry.allocate_calls);
  LOG_F(INFO, "materials evicted : {}", telemetry.release_calls);
  LOG_F(INFO, "most at a time    : {}", rows_.size());
}

auto MaterialResidency::Impl::OnFrameStart(const frame::Slot slot) -> void
{
  indices_.OnBeginFrame(slot);
  shading_buffer_->OnFrameStart(slot);
  grid_buffer_->OnFrameStart(slot);
  TakeNotices();
  EvictUnneeded();
  ShowTextures();
}

auto MaterialResidency::Impl::GetOrAllocate(
  const sceneprep::MaterialRef& material) -> sceneprep::MaterialHandle
{
  const auto& asset = material.resolved_asset;
  if (asset == nullptr) {
    LOG_F(WARNING, "Somebody asked for material {} that is null",
      data::to_string(material.source_asset_key));
    return sceneprep::kInvalidMaterialHandle;
  }
  if (const auto fault = FindFault(*asset)) {
    if (refused_.insert(asset->GetAssetKey()).second) {
      LOG_F(ERROR, "Material '{}' ({}) cannot be drawn: {}",
        asset->GetAssetName(), data::to_string(asset->GetAssetKey()), *fault);
    }
    return sceneprep::kInvalidMaterialHandle;
  }

  const auto [place, is_new] = by_values_.try_emplace(
    ReadValues(*asset), sceneprep::kInvalidMaterialHandle);
  if (!is_new) {
    AddUser(RowOf(place->second), asset);
    return place->second;
  }

  auto added = false;
  const ScopeGuard forget_values([&] noexcept -> void {
    if (!added) {
      by_values_.erase(place);
    }
  });
  const auto pool_handle = indices_.Allocate();
  const auto handle = sceneprep::MaterialHandle {
    sceneprep::MaterialHandle::Index { pool_handle.index.get() },
    pool_handle.generation,
  };
  const ScopeGuard return_index([&] noexcept -> void {
    if (!added) {
      indices_.ReleaseNow(pool_handle);
    }
  });

  auto row = Row {
    .handle = handle,
    .values = place->first,
    .textures = {},
    .users = {},
    .name = asset->GetAssetName().empty()
      ? data::to_string(asset->GetAssetKey())
      : std::string { asset->GetAssetName() },
  };
  for (const auto slot : kSlots) {
    const auto index = static_cast<std::size_t>(slot);
    if (const auto key = row.values.textures.at(index)) {
      row.textures.at(index) = textures_->Hold(*key);
    }
  }
  if (rows_.size() < indices_.IndexCount()) {
    rows_.resize(indices_.IndexCount());
  }
  given_up_.reserve(rows_.capacity());
  dirty_.reserve(rows_.capacity());
  row.users.reserve(1U);
  materials_.Add(
    handle, ShadingOf(row.values, row.textures, *textures_), row.values.grid);
  auto& kept = RowOf(handle);
  kept = std::move(row);
  place->second = handle;
  added = true;

  AddUser(kept, asset);
  MarkDirty(kept);
  ReportWrongShapes(kept);
  return handle;
}

auto MaterialResidency::Impl::AddUser(
  Row& row, const std::shared_ptr<const data::MaterialAsset>& material) -> void
{
  const auto& key = material->GetAssetKey();
  const auto known = std::ranges::find(row.users, key, &User::key);
  if (known == row.users.end()) {
    row.users.push_back({ .key = key, .object = material });
  } else if (!IsSameObject(known->object, material)) {
    known->object = material;
  } else {
    return;
  }
  if (!loader_->HasMaterialAsset(key)) {
    // It will never say that it gives it up.
    GiveUp(row);
  }
}

auto MaterialResidency::Impl::MarkDirty(Row& row) -> void
{
  if (!row.dirty) {
    dirty_.push_back(row.handle.get());
    row.dirty = true;
  }
}

//! Has all rows show what their textures are now.
auto MaterialResidency::Impl::ShowTextures() -> void
{
  const auto latest = textures_->LatestRevision();
  if (seen_textures_ == latest) {
    return;
  }
  for (auto& row : rows_) {
    if (!row.handle.IsValid()) {
      continue;
    }
    const auto shading = ShadingOf(row.values, row.textures, *textures_);
    const auto& shown = materials_.ShadingConstants()[row.handle.get()];
    if (!HaveSameTextures(shading, shown)) {
      materials_.SetShading(row.handle, shading);
      MarkDirty(row);
      ReportWrongShapes(row);
    }
  }
  seen_textures_ = latest;
}

auto MaterialResidency::Impl::ReportWrongShapes(const Row& row) -> void
{
  for (const auto slot : kSlots) {
    const auto& texture = row.textures.at(static_cast<std::size_t>(slot));
    if (texture != nullptr && texture->type != TextureType::kTexture2D) {
      LOG_F(ERROR,
        "Material '{}' has a {} as its {} texture, which must be a 2D texture: "
        "the error texture is shown",
        row.name, to_string(texture->type), NameOf(slot));
    }
  }
}

//=== Eviction ==============================================================//

auto MaterialResidency::Impl::GiveUp(Row& row) noexcept -> void
{
  if (!row.given_up) {
    given_up_.push_back(row.handle);
    row.given_up = true;
  }
}

auto MaterialResidency::Impl::TakeNotices() -> void
{
  auto notices = std::vector<data::AssetKey> {};
  {
    const std::scoped_lock lock(notices_mutex_);
    notices.swap(notices_);
  }
  if (notices.empty()) {
    return;
  }
  // Sorted, so that each row is compared with all of them in a few steps.
  std::ranges::sort(notices);
  for (auto& row : rows_) {
    if (std::ranges::any_of(row.users, [&](const User& user) -> bool {
          return std::ranges::binary_search(notices, user.key);
        })) {
      GiveUp(row);
    }
  }
}

/*!
 Visits a limited number in each frame, one after the other in a circle.
*/
auto MaterialResidency::Impl::EvictUnneeded() -> void
{
  const auto visits
    = (std::min)(given_up_.size(), limits_.max_eviction_visits_per_frame);
  for (std::size_t visit = 0U; visit < visits; ++visit) {
    if (next_given_up_ >= given_up_.size()) {
      next_given_up_ = 0U;
    }
    auto& row = RowOf(given_up_.at(next_given_up_));
    const auto is_loaded = [&](const User& user) -> bool {
      return loader_->HasMaterialAsset(user.key);
    };
    std::erase_if(row.users, [&](const User& user) -> bool {
      return user.object.expired() && !is_loaded(user);
    });
    if (row.users.empty()) {
      Evict(row);
    } else if (std::ranges::all_of(row.users, is_loaded)) {
      // The loader says when it gives them up.
      row.given_up = false;
    } else {
      ++next_given_up_;
      continue;
    }
    given_up_.at(next_given_up_) = given_up_.back();
    given_up_.pop_back();
  }
}

auto MaterialResidency::Impl::Evict(Row& row) -> void
{
  LOG_F(2, "Evicted material '{}'", row.name);
  if (row.dirty) {
    std::erase(dirty_, row.handle.get());
  }
  by_values_.erase(row.values);
  materials_.Remove(row.handle);
  indices_.Release({
    .index = bindless::HeapIndex { row.handle.get() },
    .generation = row.handle.GenerationValue(),
  });
  row = {};
}

//=== Sending ===============================================================//

auto MaterialResidency::Impl::EnsureCapacity(AtlasBuffer& buffer) const -> bool
{
  // A larger buffer gets a copy of the rows, so what was sent stays.
  constexpr auto kSlack = 0.5F;
  const auto rows = (std::max)(std::size_t { 1U }, rows_.size());
  const auto result = buffer.EnsureCapacity({
    .min_elements = static_cast<std::uint32_t>(rows),
    .growth_slack = kSlack,
  });
  if (!result) {
    LOG_F(ERROR, "The GPU has no room for {} materials: {}", rows,
      result.error().message());
  }
  return result.has_value();
}

auto MaterialResidency::Impl::SrvOf(AtlasBuffer& buffer) const
  -> ShaderVisibleIndex
{
  if (buffer.GetBinding().srv == kInvalidShaderVisibleIndex
    && !EnsureCapacity(buffer)) {
    return kInvalidShaderVisibleIndex;
  }
  return buffer.GetBinding().srv;
}

auto MaterialResidency::Impl::EnsureFrameResources() -> void
{
  if (!EnsureCapacity(*shading_buffer_) || !EnsureCapacity(*grid_buffer_)
    || dirty_.empty()) {
    return;
  }

  auto requests = std::vector<upload::UploadRequest> {};
  requests.reserve(dirty_.size() * 2U);
  const auto add
    = [&](const AtlasBuffer& buffer, const auto& values,
        const std::uint32_t index, const char* const name) -> bool {
    const auto place = buffer.MakeUploadDescForIndex(index);
    if (!place) {
      LOG_F(ERROR, "Material row {} has no place in its buffer: {}", index,
        place.error().message());
      return false;
    }
    requests.push_back(upload::UploadRequest {
      .kind = upload::UploadKind::kBuffer,
      .debug_name = name,
      .desc = *place,
      .subresources = {},
      .data
      = upload::UploadDataView { std::as_bytes(values.subspan(index, 1U)) },
    });
    return true;
  };
  for (const auto index : dirty_) {
    if (!add(*shading_buffer_, materials_.ShadingConstants(), index,
          "MaterialShading")
      || !add(
        *grid_buffer_, materials_.GridConstants(), index, "MaterialGrids")) {
      return;
    }
  }

  const auto tickets = uploader_->SubmitMany(requests, *staging_);
  if (!tickets || tickets->size() != requests.size()) {
    const auto why = tickets ? std::string { "some were left out" }
                             : std::error_code { tickets.error() }.message();
    LOG_F(ERROR, "Materials cannot be sent, and are tried again: {}", why);
    return;
  }
  for (const auto index : dirty_) {
    rows_.at(index).dirty = false;
  }
  dirty_.clear();
}

//=== MaterialResidency =====================================================//

MaterialResidency::MaterialResidency(const observer_ptr<Graphics> gfx,
  const observer_ptr<upload::UploadCoordinator> uploader,
  const observer_ptr<upload::StagingProvider> provider,
  const observer_ptr<ITextureResidency> textures,
  const observer_ptr<content::IAssetLoader> asset_loader)
  : MaterialResidency(
      gfx, uploader, provider, textures, asset_loader, Limits {})
{
}

MaterialResidency::MaterialResidency(const observer_ptr<Graphics> gfx,
  const observer_ptr<upload::UploadCoordinator> uploader,
  const observer_ptr<upload::StagingProvider> provider,
  const observer_ptr<ITextureResidency> textures,
  const observer_ptr<content::IAssetLoader> asset_loader, const Limits limits)
  : impl_(std::make_unique<Impl>(
      gfx, uploader, provider, textures, asset_loader, limits))
{
}

MaterialResidency::~MaterialResidency() = default;

auto MaterialResidency::OnFrameStart(
  const RendererTag /*tag*/, const frame::Slot slot) -> void
{
  impl_->OnFrameStart(slot);
}

auto MaterialResidency::GetOrAllocate(const sceneprep::MaterialRef& material)
  -> sceneprep::MaterialHandle
{
  return impl_->GetOrAllocate(material);
}

auto MaterialResidency::EnsureFrameResources() -> void
{
  impl_->EnsureFrameResources();
}

auto MaterialResidency::Materials() const noexcept -> const ResidentMaterials&
{
  return impl_->Materials();
}

auto MaterialResidency::GetMaterialShadingSrvIndex() const -> ShaderVisibleIndex
{
  return impl_->ShadingSrv();
}

auto MaterialResidency::GetProceduralGridMaterialsSrvIndex() const
  -> ShaderVisibleIndex
{
  return impl_->GridSrv();
}

} // namespace oxygen::vortex::resources
