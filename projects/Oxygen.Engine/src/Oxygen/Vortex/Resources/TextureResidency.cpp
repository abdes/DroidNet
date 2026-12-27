//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <list>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ScopeGuard.h>
#ifdef OXYGEN_WITH_TRACY
#  include <Oxygen/Profiling/CpuProfileScope.h>
#  include <Oxygen/Profiling/ProfileScope.h>
#endif
#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Types/Geometry.h>
#include <Oxygen/Content/EvictionEvents.h>
#include <Oxygen/Content/IAssetLoader.h>
#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Core/Bindless/Generated.BindlessAbi.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Detail/FormatUtils.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Data/PakFormat_render.h>
#include <Oxygen/Data/TextureResource.h>
#include <Oxygen/Graphics/Common/CommandRecorder.h>
#include <Oxygen/Graphics/Common/CommandRecording.h>
#include <Oxygen/Graphics/Common/DescriptorAllocator.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Graphics/Common/ManagedResource.h>
#include <Oxygen/Graphics/Common/ResourceRegistry.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Graphics/Common/Types/DescriptorVisibility.h>
#include <Oxygen/Graphics/Common/Types/QueueRole.h>
#include <Oxygen/Graphics/Common/Types/ResourceStates.h>
#include <Oxygen/Graphics/Common/Types/ResourceViewType.h>
#include <Oxygen/Nexus/IndexPool.h>
#include <Oxygen/Vortex/Resources/CubeIlluminance.h>
#include <Oxygen/Vortex/Resources/ResidencyStats.h>
#include <Oxygen/Vortex/Resources/ResidentTextures.h>
#include <Oxygen/Vortex/Resources/TextureResidency.h>
#include <Oxygen/Vortex/Types/TextureRevision.h>
#include <Oxygen/Vortex/Upload/Errors.h>
#include <Oxygen/Vortex/Upload/ImmutableTextureUpload.h>
#include <Oxygen/Vortex/Upload/StagingProvider.h>
#include <Oxygen/Vortex/Upload/Types.h>
#include <Oxygen/Vortex/Upload/UploadCoordinator.h>
#include <Oxygen/Vortex/Upload/UploadTicket.h>

namespace oxygen::vortex::resources {

namespace {

  struct UploadLayout {
    std::vector<vortex::upload::UploadSubresource> dst_subresources;
    vortex::upload::UploadTextureSourceView src_view;
    std::size_t trailing_bytes { 0U };
  };

  [[nodiscard]] constexpr auto IsBc7Format(const Format format) noexcept -> bool
  {
    return format == Format::kBC7UNorm || format == Format::kBC7UNormSRGB;
  }

  [[nodiscard]] auto IsSupportedTextureFormat(const Format format,
    const graphics::detail::FormatInfo& info) noexcept -> bool
  {
    // The texture reader refuses a format without blocks. The engine only
    // supports uncompressed formats and BC7.
    if (info.block_size > 1U) {
      return IsBc7Format(format);
    }
    return true;
  }

  //! Build upload layout for 2D textures, 2D arrays, and cubemaps.
  /*!
    Uses the cooked payload's subresource layout table as the authoritative
    source of offsets and pitches; the texture reader has checked that each
    layout holds the rows of its mip within the data.

    Subresource ordering MUST be layer-major (layer outer, mip inner) to match
    both the cooker and D3D12 subresource indexing.

    The produced UploadSubresource entries always represent full-subresource
    uploads (width/height == 0), which is required for BC formats where small
    mips are not multiples of the block size.
  */
  [[nodiscard]] auto BuildTexture2DUploadLayout(
    const data::TextureResource& tex_res) -> UploadLayout
  {
    const auto data_bytes = std::as_bytes(tex_res.GetData());
    const auto layouts = tex_res.GetSubresourceLayouts();
    const std::uint32_t mip_count = tex_res.GetMipCount();

    UploadLayout layout;
    layout.dst_subresources.reserve(layouts.size());
    layout.src_view.subresources.reserve(layouts.size());

    std::size_t max_end = 0U;
    for (std::uint32_t layer = 0; layer < tex_res.GetArrayLayers(); ++layer) {
      for (std::uint32_t mip = 0; mip < mip_count; ++mip) {
        const std::size_t idx
          = (static_cast<std::size_t>(layer) * mip_count) + mip;
        const auto& sr_layout = layouts.subspan(idx, 1U).front();
        const auto offset = static_cast<std::size_t>(sr_layout.offset_bytes);
        const auto size_bytes = static_cast<std::size_t>(sr_layout.size_bytes);

        layout.dst_subresources.push_back(vortex::upload::UploadSubresource {
          .mip = mip,
          .array_slice = layer,
          .x = 0U,
          .y = 0U,
          .z = 0U,
          .width = 0U,
          .height = 0U,
          .depth = 1U,
        });

        layout.src_view.subresources.push_back(
          vortex::upload::UploadTextureSourceSubresource {
            .bytes = data_bytes.subspan(offset, size_bytes),
            .row_pitch = sr_layout.row_pitch_bytes,
            .slice_pitch = sr_layout.size_bytes,
          });

        max_end = (std::max)(max_end, offset + size_bytes);
      }
    }

    layout.trailing_bytes = data_bytes.size() - max_end;
    return layout;
  }

  struct PreparedTexture2DUpload {
    graphics::TextureDesc desc;
    std::shared_ptr<graphics::Texture> new_texture;
    UploadLayout layout;
  };

  struct PrepareTexture2DUploadFailure {
    enum class Reason : uint8_t {
      kUnsupportedTextureType,
      kUnsupportedFormat,
      kUnsupportedDepth,
      kCreateTextureException,
      kCreateTextureReturnedNull,
    };

    Reason reason { Reason::kCreateTextureReturnedNull };
  };

  [[nodiscard]] auto PrepareTexture2DUpload(const Graphics& gfx,
    const data::TextureResource& tex_res, const content::ResourceKey key)
    -> std::variant<PreparedTexture2DUpload, PrepareTexture2DUploadFailure>
  {

    // Build GPU texture description.
    graphics::TextureDesc desc;
    desc.texture_type = tex_res.GetTextureType();
    switch (desc.texture_type) {
    case TextureType::kTexture2D:
    case TextureType::kTexture2DArray:
    case TextureType::kTextureCube:
      break;
    default:
      return PrepareTexture2DUploadFailure {
        .reason
        = PrepareTexture2DUploadFailure::Reason::kUnsupportedTextureType,
      };
    }
    desc.format = tex_res.GetFormat();
    desc.width = tex_res.GetWidth();
    desc.height = tex_res.GetHeight();
    desc.depth = tex_res.GetDepth();
    desc.mip_levels = tex_res.GetMipCount();
    desc.array_size = tex_res.GetArrayLayers();
    desc.is_shader_resource = true;
    // UploadCoordinator hands completed texture uploads back in Common.
    // Declare the same creation state so a consumer on another queue can
    // establish tracking before its first shader-resource transition.
    desc.initial_state = graphics::ResourceStates::kCommon;
    desc.debug_name = std::string("Texture(") + content::to_string(key) + ")";

    const auto& format_info = graphics::detail::GetFormatInfo(desc.format);
    if (!IsSupportedTextureFormat(desc.format, format_info)) {
      return PrepareTexture2DUploadFailure {
        .reason = PrepareTexture2DUploadFailure::Reason::kUnsupportedFormat,
      };
    }

    if (desc.depth != 1U) {
      return PrepareTexture2DUploadFailure {
        .reason = PrepareTexture2DUploadFailure::Reason::kUnsupportedDepth,
      };
    }

    if (desc.texture_type == TextureType::kTextureCube
      && desc.array_size != kCubeFaceCount) {
      return PrepareTexture2DUploadFailure {
        .reason
        = PrepareTexture2DUploadFailure::Reason::kUnsupportedTextureType,
      };
    }

    std::shared_ptr<graphics::Texture> new_texture;
    try {
      new_texture = gfx.CreateTexture(desc);
    } catch (const std::exception& e) {
      LOG_F(ERROR, "CreateTexture threw during async load for {}: {}", key,
        e.what());
      return PrepareTexture2DUploadFailure {
        .reason
        = PrepareTexture2DUploadFailure::Reason::kCreateTextureException,
      };
    }

    if (!new_texture) {
      LOG_F(ERROR, "CreateTexture returned null during async load for {}", key);
      return PrepareTexture2DUploadFailure {
        .reason
        = PrepareTexture2DUploadFailure::Reason::kCreateTextureReturnedNull,
      };
    }

    return PreparedTexture2DUpload {
      .desc = desc,
      .new_texture = std::move(new_texture),
      .layout = BuildTexture2DUploadLayout(tex_res),
    };
  }

  struct MipRange {
    std::uint32_t base_mip_level { 0U };
    std::uint32_t num_mip_levels { 1U };
  };

  struct ArrayRange {
    std::uint32_t base_array_slice { 0U };
    std::uint32_t num_array_slices { 1U };
  };

  [[nodiscard]] auto MakeTextureSrvViewDesc(
    const Format format, const MipRange mips, const ArrayRange slices)
    -> graphics::TextureViewDescription
  {
    graphics::TextureViewDescription view_desc;
    view_desc.view_type = graphics::ResourceViewType::kTexture_SRV;
    view_desc.visibility = graphics::DescriptorVisibility::kShaderVisible;
    view_desc.format = format;
    view_desc.sub_resources = {
      .base_mip_level = mips.base_mip_level,
      .num_mip_levels = mips.num_mip_levels,
      .base_array_slice = slices.base_array_slice,
      .num_array_slices = slices.num_array_slices,
    };
    return view_desc;
  }

  //! Generate a magenta/black checkerboard pattern for an error texture.
  auto GenerateErrorTextureData(const Extent<uint32_t> extent,
    const std::uint32_t tile_size_px) -> std::vector<std::uint32_t>
  {
    CHECK_F(extent.width > 0 && extent.height > 0,
      "Invalid error texture dimensions");
    CHECK_F(tile_size_px > 0, "Invalid error texture tile size");

    const auto width = extent.width;
    const auto height = extent.height;

    std::vector<std::uint32_t> pixels;
    pixels.resize(
      static_cast<std::size_t>(width) * static_cast<std::size_t>(height));

    // Packed RGBA8 in little-endian memory is 0xAABBGGRR. This value produces
    // R=255, G=0, B=255, A=255.

    for (std::uint32_t y = 0; y < height; ++y) {
      for (std::uint32_t x = 0; x < width; ++x) {
        constexpr std::uint32_t kBlack = 0xFF000000U;
        constexpr std::uint32_t kMagenta = 0xFFFF00FFU;
        const bool is_magenta
          = ((x / tile_size_px) + (y / tile_size_px)) % 2 == 0;
        pixels.at((static_cast<std::size_t>(y) * width) + x)
          = is_magenta ? kMagenta : kBlack;
      }
    }

    return pixels;
  }

  //! What an entry without a resident version publishes.
  enum class FallbackKind : std::uint8_t {
    kPlaceholder,
    kError,
  };

  //! Fallback dimension; a shader must read a view of the type it declares.
  enum class FallbackShape : std::uint8_t {
    k2D,
    kCube,
    k2DArray,
  };

  constexpr std::array kFallbackShapes {
    FallbackShape::k2D,
    FallbackShape::kCube,
    FallbackShape::k2DArray,
  };

  [[nodiscard]] constexpr auto ShapeOf(const TextureType type) noexcept
    -> FallbackShape
  {
    if (type == TextureType::kTextureCube) {
      return FallbackShape::kCube;
    }
    if (type == TextureType::kTexture2DArray) {
      return FallbackShape::k2DArray;
    }
    return FallbackShape::k2D;
  }

  [[nodiscard]] auto MakeFallbackDesc(
    const FallbackKind kind, const FallbackShape shape) -> graphics::TextureDesc
  {
    constexpr std::uint32_t kErrorExtentPx = 64U;

    graphics::TextureDesc desc;
    desc.format = Format::kRGBA8UNorm;
    desc.width = kind == FallbackKind::kError ? kErrorExtentPx : 1U;
    desc.height = desc.width;
    desc.depth = 1U;
    desc.mip_levels = 1U;
    desc.array_size = 1U;
    desc.is_shader_resource = true;
    desc.initial_state = graphics::ResourceStates::kCommon;
    std::string name = kind == FallbackKind::kError
      ? "TextureResidency.Error"
      : "TextureResidency.Placeholder";
    switch (shape) {
    case FallbackShape::k2D:
      desc.texture_type = TextureType::kTexture2D;
      name += "2D";
      break;
    case FallbackShape::kCube:
      desc.texture_type = TextureType::kTextureCube;
      desc.array_size = kCubeFaceCount;
      name += "Cube";
      break;
    case FallbackShape::k2DArray:
      desc.texture_type = TextureType::kTexture2DArray;
      name += "Array";
      break;
    }
    desc.debug_name = std::move(name);
    return desc;
  }

} // namespace

//=== TextureResidency ======================================================//

class TextureResidency::Impl {
public:
  Impl(observer_ptr<Graphics> gfx, observer_ptr<ProviderT> staging_provider,
    observer_ptr<CoordinatorT> uploader,
    observer_ptr<content::IAssetLoader> texture_loader, UploadLimits limits);

  ~Impl();

  OXYGEN_MAKE_NON_COPYABLE(Impl)
  OXYGEN_MAKE_NON_MOVABLE(Impl)

  auto OnFrameStart() -> void;
  auto Hold(const content::ResourceKey& key) -> TextureHold;
  [[nodiscard]] auto GetStats() const -> ResidencyStats;
  [[nodiscard]] auto Textures() const noexcept -> const ResidentTextures&
  {
    return textures_;
  }
  [[nodiscard]] auto GetPendingUploadCount() const noexcept -> std::size_t;
  [[nodiscard]] auto GetPendingUploadBytes() const noexcept -> std::size_t;
  [[nodiscard]] auto GetDeferredRetryCount() const noexcept -> std::size_t;
  [[nodiscard]] auto GetPendingUploadByteBudget() const noexcept -> std::size_t;

private:
  using State = ResidentTexture::State;

  //! One stay of a texture, from the load to the eviction. Asynchronous work
  //! captures it, so what comes late for an earlier stay is dropped.
  using EntryPool = nexus::IndexPool<std::uint32_t>;
  using EntryHandle = EntryPool::Handle;

  struct FallbackBinding {
    std::shared_ptr<graphics::Texture> texture;
    ShaderVisibleIndex srv { kInvalidShaderVisibleIndex };
    //! Owns the managed registration and its staging until retirement.
    std::shared_ptr<vortex::upload::ImmutableTextureUpload> owner;
  };

  //! The work on one texture. What others see of it is in `shown`.
  struct TextureEntry {
    observer_ptr<ResidentTexture> shown;
    //! None while the texture is gone.
    EntryHandle handle;
    //! The loader does not keep it, or will not say when it stops.
    bool given_up { false };
    std::optional<vortex::upload::UploadTicket> pending_ticket;
    //! Destination of the upload on its way; shown only when it is complete.
    std::shared_ptr<graphics::Texture> pending_texture;
    //! The one that is shown, which its retirement needs.
    std::shared_ptr<graphics::Texture> texture;
    //! Of `texture`, or of `pending_texture`.
    std::uint64_t bytes { 0U };
  };

  struct CallbackGate {
    std::mutex mutex;
    bool alive { true };
  };

  struct PendingUpload {
    content::ResourceKey key;
    std::shared_ptr<data::TextureResource> resource;
    EntryHandle handle;
  };

  struct PendingCompletion {
    content::ResourceKey key;
    EntryHandle handle;
    vortex::upload::TicketId ticket_id { 0 };
  };

  struct DeferredRetry {
    content::ResourceKey key;
    EntryHandle handle;
  };

  //! A texture that leaves the GPU when nobody holds it.
  struct GivenUp {
    content::ResourceKey key;
    content::EvictionReason reason { content::EvictionReason::kRefCountZero };
  };

  [[nodiscard]] auto Fallback(FallbackKind kind, FallbackShape shape) const
    -> const FallbackBinding&;
  [[nodiscard]] auto FallbackIndex(
    FallbackKind kind, const TextureEntry& entry) const -> ShaderVisibleIndex;
  //! Registers a fallback and packs its upload; RecordFallbackUploads()
  //! records it on the graphics queue.
  auto PrepareFallback(FallbackKind kind, FallbackShape shape)
    -> FallbackBinding;
  auto RecordFallbackUploads() -> void;
  auto RetireFallback(FallbackBinding& binding) -> void;
  //! Registers a shader-visible view of `texture` in a new descriptor.
  //! Throws on failure, leaving nothing registered.
  auto RegisterVersion(graphics::Texture& texture) -> ShaderVisibleIndex;
  auto RetireEntryHandle(TextureEntry& entry) noexcept -> void;
  [[nodiscard]] auto IsCurrent(
    const TextureEntry& entry, EntryHandle handle) const noexcept -> bool;

  auto InitiateAsyncLoad(content::ResourceKey resource_key,
    const TextureEntry& entry, const char* reason) -> void;

  auto OnTextureResourceLoaded(content::ResourceKey resource_key,
    EntryHandle handle, std::shared_ptr<data::TextureResource> tex_res) -> void;

  auto SubmitQueuedTextureUploads(std::size_t max_bytes) -> void;
  auto ReissueDeferredLoads(std::size_t max_retries) -> void;

  auto HandleFailure(content::ResourceKey resource_key, TextureEntry& entry)
    -> void;

  //! Lets `entry` leave when nobody holds it.
  auto GiveUp(content::ResourceKey resource_key, TextureEntry& entry) -> void;
  //! Reads what the loader has given up since the last frame.
  auto TakeNotices() -> void;
  auto EvictGivenUp() -> void;
  auto Evict(TextureEntry& entry) -> void;
  auto PublishCompletedUploads() -> void;

  auto FindEntryOrLog(content::ResourceKey resource_key) -> TextureEntry*;

  auto SubmitTextureUpload(content::ResourceKey resource_key,
    TextureEntry& entry, const graphics::TextureDesc& desc,
    std::shared_ptr<graphics::Texture>&& new_texture,
    std::vector<vortex::upload::UploadSubresource>&& dst_subresources,
    vortex::upload::UploadTextureSourceView&& src_view,
    std::size_t trailing_bytes) -> void;

  observer_ptr<Graphics> gfx_;
  observer_ptr<vortex::upload::UploadCoordinator> uploader_;
  observer_ptr<vortex::upload::StagingProvider> staging_provider_;
  observer_ptr<content::IAssetLoader> texture_loader_;
  UploadLimits limits_;
  std::list<PendingCompletion> pending_completions_;

  std::shared_ptr<CallbackGate> callback_gate_;

  std::unordered_map<content::ResourceKey, TextureEntry> texture_map_;
  // Entry identities are CPU-only: no GPU work reads them, so their indices are
  // released for use at once.
  EntryPool entry_indices_;

  ResidentTextures textures_;

  mutable std::mutex pending_uploads_mutex_;
  std::deque<PendingUpload> pending_uploads_;
  std::size_t pending_upload_bytes_ { 0U };

  mutable std::mutex deferred_retries_mutex_;
  std::deque<DeferredRetry> deferred_retries_;
  std::unordered_set<content::ResourceKey> deferred_retry_keys_;

  std::mutex notices_mutex_;
  std::list<GivenUp> notices_;
  //! Each texture once.
  std::list<GivenUp> given_up_;

  content::IAssetLoader::EvictionSubscription eviction_subscription_;

  // Shared placeholder and error bindings, one per fallback shape.
  std::array<FallbackBinding, kFallbackShapes.size()> placeholders_;
  std::array<FallbackBinding, kFallbackShapes.size()> errors_;

  // Telemetry stats
  std::uint64_t total_upload_submissions_ { 0U };
  std::uint64_t sent_bytes_ { 0U };
  std::uint64_t load_failures_ { 0U };
  std::uint64_t lifecycle_entry_retirements_ { 0U };
  std::uint64_t lifecycle_stale_discard_count_ { 0U };
  std::uint64_t lifecycle_async_enqueued_ { 0U };
  std::uint64_t lifecycle_async_backlog_deferrals_ { 0U };
  std::uint64_t lifecycle_async_retries_ { 0U };
};

TextureResidency::TextureResidency(observer_ptr<Graphics> gfx,
  observer_ptr<ProviderT> staging_provider, observer_ptr<CoordinatorT> uploader,
  observer_ptr<content::IAssetLoader> texture_loader, UploadLimits limits)
  : impl_(std::make_unique<Impl>(
      gfx, staging_provider, uploader, texture_loader, limits))
{
}

TextureResidency::TextureResidency(observer_ptr<Graphics> gfx,
  observer_ptr<ProviderT> staging_provider, observer_ptr<CoordinatorT> uploader,
  observer_ptr<content::IAssetLoader> texture_loader)
  : TextureResidency(gfx, staging_provider, uploader, texture_loader,
      TextureResidency::UploadLimits {})
{
}

TextureResidency::~TextureResidency() = default;

auto TextureResidency::OnFrameStart() -> void { impl_->OnFrameStart(); }
auto TextureResidency::Hold(const content::ResourceKey& key) -> TextureHold
{
  return impl_->Hold(key);
}

auto TextureResidency::Textures() const noexcept -> const ResidentTextures&
{
  return impl_->Textures();
}

auto TextureResidency::LatestRevision() const noexcept -> TextureRevision
{
  return impl_->Textures().LatestRevision();
}

auto TextureResidency::GetStats() const -> ResidencyStats
{
  return impl_->GetStats();
}

auto TextureResidency::GetPendingUploadCount() const noexcept -> std::size_t
{
  return impl_->GetPendingUploadCount();
}

auto TextureResidency::GetPendingUploadBytes() const noexcept -> std::size_t
{
  return impl_->GetPendingUploadBytes();
}

auto TextureResidency::GetDeferredRetryCount() const noexcept -> std::size_t
{
  return impl_->GetDeferredRetryCount();
}

auto TextureResidency::GetPendingUploadByteBudget() const noexcept
  -> std::size_t
{
  return impl_->GetPendingUploadByteBudget();
}

auto TextureResidency::Impl::Hold(const content::ResourceKey& key)
  -> TextureHold
{
  if (auto known = textures_.Hold(key)) {
    if (known->state == State::kGone) {
      auto& entry = texture_map_.at(key);
      entry.handle = entry_indices_.Allocate();
      entry.shown->state = State::kComing;
      InitiateAsyncLoad(key, entry, "used again");
    }
    return known;
  }

  // The place is there before the load starts, which can end at once.
  auto& entry = texture_map_[key];
  entry.shown = observer_ptr { &textures_.Add(key,
    {
      .index = Fallback(FallbackKind::kPlaceholder, FallbackShape::k2D).srv,
    }) };
  entry.handle = entry_indices_.Allocate();
  InitiateAsyncLoad(key, entry, "first use");
  return textures_.Hold(key);
}

//=== TextureResidency::Impl ================================================//

TextureResidency::Impl::Impl(const observer_ptr<Graphics> gfx,
  const observer_ptr<ProviderT> staging_provider,
  const observer_ptr<CoordinatorT> uploader,
  const observer_ptr<content::IAssetLoader> texture_loader, UploadLimits limits)
  : gfx_(gfx)
  , uploader_(uploader)
  , staging_provider_(staging_provider)
  , texture_loader_(texture_loader)
  , limits_(limits)
{
  CHECK_NOTNULL_F(gfx_, "Graphics cannot be null");
  DCHECK_NOTNULL_F(uploader_, "UploadCoordinator cannot be null");
  CHECK_NOTNULL_F(texture_loader_, "IAssetLoader cannot be null");

  CHECK_GT_F(limits_.max_completion_visits_per_frame, 0U);
  CHECK_GT_F(limits_.max_upload_visits_per_frame, 0U);
  CHECK_GT_F(limits_.max_eviction_visits_per_frame, 0U);
  if (limits_.max_upload_bytes_per_frame == 0U) {
    limits_.max_upload_bytes_per_frame = 1U;
  }
  if (limits_.max_pending_upload_bytes == 0U) {
    limits_.max_pending_upload_bytes = limits_.max_upload_bytes_per_frame;
  }
  if (limits_.deferred_retry_low_watermark_bytes == 0U
    || limits_.deferred_retry_low_watermark_bytes
      > limits_.max_pending_upload_bytes) {
    limits_.deferred_retry_low_watermark_bytes
      = (std::max)(std::size_t { 1U }, limits_.max_pending_upload_bytes / 2U);
  }
  if (limits_.max_deferred_retries_per_frame == 0U) {
    limits_.max_deferred_retries_per_frame = 1U;
  }

  for (const auto shape : kFallbackShapes) {
    const auto slot = static_cast<std::size_t>(shape);
    placeholders_.at(slot) = PrepareFallback(FallbackKind::kPlaceholder, shape);
    errors_.at(slot) = PrepareFallback(FallbackKind::kError, shape);
  }
  RecordFallbackUploads();
  // Neither has work, so neither can be given up.
  const auto& white = Fallback(FallbackKind::kPlaceholder, FallbackShape::k2D);
  textures_.Add(content::ResourceKey::kPlaceholder,
    {
      .index = white.srv,
      .state = State::kReady,
      .texture = white.texture,
    });
  textures_.Add(content::ResourceKey::kError,
    {
      .index = Fallback(FallbackKind::kError, FallbackShape::k2D).srv,
      .state = State::kFailed,
    });

  callback_gate_ = std::make_shared<CallbackGate>();
  eviction_subscription_ = texture_loader_->SubscribeResourceEvictions(
    data::TextureResource::ClassTypeId(),
    [gate = callback_gate_, this](const content::EvictionEvent& event) -> void {
      std::scoped_lock lock(gate->mutex);
      if (!gate->alive) {
        return;
      }

      LOG_F(2, "Eviction for {} (reason={})", event.key, event.reason);

      const std::scoped_lock notices_lock(notices_mutex_);
      notices_.push_back({ .key = event.key, .reason = event.reason });
    });

  LOG_F(INFO, "TextureResidency initialized: placeholder SRV {}, error SRV {}",
    Fallback(FallbackKind::kPlaceholder, FallbackShape::k2D).srv,
    Fallback(FallbackKind::kError, FallbackShape::k2D).srv);
}

TextureResidency::Impl::~Impl()
{
  {
    std::scoped_lock lock(callback_gate_->mutex);
    callback_gate_->alive = false;
  }

  LOG_F(INFO, "Textures: {}", to_string(GetStats()));
  for (auto& [key, entry] : texture_map_) {
    gfx_->RetireResource(entry.texture);
    gfx_->RetireResource(entry.pending_texture);
  }
  for (auto& binding : placeholders_) {
    RetireFallback(binding);
  }
  for (auto& binding : errors_) {
    RetireFallback(binding);
  }

  LOG_SCOPE_F(INFO, "TextureResidency Statistics");
  LOG_F(
    INFO, "lifecycle.stale_discards   : {}", lifecycle_stale_discard_count_);
  LOG_F(INFO, "lifecycle.async_enqueued   : {}", lifecycle_async_enqueued_);
  LOG_F(INFO, "lifecycle.async_deferrals  : {}",
    lifecycle_async_backlog_deferrals_);
  LOG_F(INFO, "lifecycle.async_retries    : {}", lifecycle_async_retries_);
  LOG_F(INFO, "upload submissions   : {}", total_upload_submissions_);
  LOG_F(INFO, "load failures  : {}", load_failures_);
}

auto TextureResidency::Impl::OnFrameStart() -> void
{
  TakeNotices();
  EvictGivenUp();
  PublishCompletedUploads();
  SubmitQueuedTextureUploads(limits_.max_upload_bytes_per_frame);
  ReissueDeferredLoads(limits_.max_deferred_retries_per_frame);
}

auto TextureResidency::Impl::Fallback(const FallbackKind kind,
  const FallbackShape shape) const -> const FallbackBinding&
{
  const auto slot = static_cast<std::size_t>(shape);
  return kind == FallbackKind::kError ? errors_.at(slot)
                                      : placeholders_.at(slot);
}

auto TextureResidency::Impl::FallbackIndex(const FallbackKind kind,
  const TextureEntry& entry) const -> ShaderVisibleIndex
{
  return Fallback(kind, ShapeOf(entry.shown->type)).srv;
}

auto TextureResidency::Impl::PrepareFallback(
  const FallbackKind kind, const FallbackShape shape) -> FallbackBinding
{
  constexpr std::uint32_t kErrorTileSizePx = 8U;
  constexpr std::uint32_t kWhitePixel = 0xFFFFFFFFU;

  const auto desc = MakeFallbackDesc(kind, shape);
  auto view = MakeTextureSrvViewDesc(desc.format, {},
    ArrayRange { .base_array_slice = 0U, .num_array_slices = desc.array_size });
  view.dimension = desc.texture_type;
  const auto views = std::array {
    graphics::TextureViewRequest {
      .description = view,
      .domain = oxygen::bindless::generated::kTexturesDomain,
    },
  };
  auto managed = gfx_->GetResourceRegistry().RegisterManagedTexture(
    gfx_->CreateTexture(desc), views);
  if (!managed) {
    throw std::runtime_error("Failed to register " + desc.debug_name);
  }

  const auto pixels = kind == FallbackKind::kError
    ? GenerateErrorTextureData(
        Extent(desc.width, desc.height), kErrorTileSizePx)
    : std::vector<std::uint32_t> { kWhitePixel };
  const auto row_pitch
    = static_cast<std::uint32_t>(desc.width * sizeof(std::uint32_t));
  vortex::upload::UploadTextureSourceView source;
  std::vector<vortex::upload::UploadSubresource> subresources;
  for (std::uint32_t layer = 0U; layer < desc.array_size; ++layer) {
    subresources.push_back({ .mip = 0U, .array_slice = layer });
    source.subresources.push_back({
      .bytes = std::as_bytes(std::span { pixels }),
      .row_pitch = row_pitch,
      .slice_pitch = row_pitch * desc.height,
    });
  }
  auto prepared = uploader_->PrepareImmutableTexture2D(
    std::move(*managed), source, subresources);
  if (!prepared) {
    throw std::runtime_error("Failed to prepare the upload of "
      + desc.debug_name + ": "
      + vortex::upload::make_error_code(prepared.error()).message());
  }

  auto owner = std::make_shared<vortex::upload::ImmutableTextureUpload>(
    std::move(*prepared));
  const auto& destination = owner->Destination();
  const auto srv = destination.views.front().shader_visible_index;
  textures_.RenewIndex(srv);
  return FallbackBinding {
    .texture = destination.resource,
    .srv = srv,
    .owner = std::move(owner),
  };
}

auto TextureResidency::Impl::RecordFallbackUploads() -> void
{
  // Recorded on the graphics queue, so every later pass that samples a
  // fallback runs after its copy.
  auto recording = gfx_->AcquireCommandRecorder(
    gfx_->QueueKeyFor(graphics::QueueRole::kGraphics),
    "TextureResidency.Fallbacks", graphics::SubmissionPolicy::kExplicit);
  if (!recording) {
    throw std::runtime_error("Failed to record the texture fallbacks");
  }
  for (auto* bindings : { &placeholders_, &errors_ }) {
    for (const auto& binding : *bindings) {
      if (!binding.owner->Record(*recording)) {
        throw std::runtime_error("Failed to record the texture fallbacks");
      }
    }
  }
  const auto submission = recording.SubmitWithReceipt();
  if (submission.outcome != graphics::SubmissionOutcome::kSubmitted) {
    throw std::runtime_error("Failed to submit the texture fallbacks");
  }
}

auto TextureResidency::Impl::RetireFallback(FallbackBinding& binding) -> void
{
  if (!binding.owner) {
    return;
  }
  // The registration retires once its owner and GPU uses are gone; keep the
  // owner until the frames that may sample the fallback complete.
  auto& reclaimer = gfx_->GetDeferredReclaimer();
  auto action = reclaimer.PrepareDeferredAction(
    [owner = binding.owner] mutable -> void { owner.reset(); });
  reclaimer.CommitDeferredAction(std::move(action));
  binding.owner.reset();
  binding.texture.reset();
}

auto TextureResidency::Impl::RegisterVersion(graphics::Texture& texture)
  -> ShaderVisibleIndex
{
  const auto& desc = texture.GetDescriptor();
  const auto view_desc = MakeTextureSrvViewDesc(desc.format,
    MipRange { .base_mip_level = 0U, .num_mip_levels = desc.mip_levels },
    ArrayRange { .base_array_slice = 0U, .num_array_slices = desc.array_size });

  auto& allocator = gfx_->GetDescriptorAllocator();
  auto handle
    = allocator.AllocateBindless(oxygen::bindless::generated::kTexturesDomain,
      graphics::ResourceViewType::kTexture_SRV);
  if (!handle.IsValid()) {
    throw std::runtime_error(
      "Failed to allocate a texture descriptor for " + desc.debug_name);
  }
  const auto srv
    = ShaderVisibleIndex(allocator.GetShaderVisibleIndex(handle).get());
  // Registration is the last step that can fail, so a failed call leaves
  // nothing registered.
  textures_.RenewIndex(srv);
  gfx_->GetResourceRegistry().RegisterView(
    texture, std::move(handle), view_desc);
  return srv;
}

auto TextureResidency::Impl::RetireEntryHandle(TextureEntry& entry) noexcept
  -> void
{
  if (entry_indices_.ReleaseNow(entry.handle)) {
    ++lifecycle_entry_retirements_;
  }
  entry.handle = {};
}

auto TextureResidency::Impl::IsCurrent(
  const TextureEntry& entry, const EntryHandle handle) const noexcept -> bool
{
  return handle.generation.get() != 0U && entry.handle == handle;
}

auto TextureResidency::Impl::PublishCompletedUploads() -> void
{
#ifdef OXYGEN_WITH_TRACY
  static const profiling::CpuProfileScopeDesc kScope { .label
    = "Vortex.Texture.PublishCompletedUploads",
    .category = profiling::ProfileCategory::kUpload };
  const profiling::CpuProfileScope profile(kScope);
#endif
  // Completed uploads are published on the render thread, after the
  // UploadCoordinator reports their completion. Each version is published
  // through a new descriptor; nothing an in-flight frame reads is rewritten.
  if (!uploader_) {
    return;
  }

  const auto visits = std::min(
    pending_completions_.size(), limits_.max_completion_visits_per_frame);
  for (std::size_t visit = 0; visit < visits; ++visit) {
    const auto work = pending_completions_.begin();
    bool handled = false;
    const ScopeGuard remove_completed([&] noexcept -> void {
      if (handled) {
        pending_completions_.erase(work);
      }
    });
    const auto resource_key = work->key;
    const auto found = texture_map_.find(resource_key);
    if (found == texture_map_.end()) {
      handled = true;
      continue;
    }
    auto& entry = found->second;
    if (!entry.pending_ticket || entry.pending_ticket->Id() != work->ticket_id
      || !IsCurrent(entry, work->handle)) {
      ++lifecycle_stale_discard_count_;
      handled = true;
      continue;
    }
    const auto maybe_result = entry.pending_ticket->TryGetResult();
    if (!maybe_result.has_value()) {
      pending_completions_.splice(
        pending_completions_.end(), pending_completions_, work);
      continue;
    }
    DLOG_F(2, "Upload ticket {} completed for resource key {} (success={})",
      work->ticket_id, resource_key, maybe_result->success);
    if (!maybe_result->success) {
      LOG_F(WARNING, "Texture upload failed for {} (ticket={})", resource_key,
        work->ticket_id);
      handled = true;
      HandleFailure(resource_key, entry);
      continue;
    }
    // A pending upload exists only while no version is resident.
    DCHECK_F(!entry.texture);
    // Throws without side effects; the completion stays queued and publishes
    // on a later frame.
    const auto srv = RegisterVersion(*entry.pending_texture);
    handled = true;
    entry.pending_ticket.reset();
    entry.texture = std::move(entry.pending_texture);
    entry.shown->texture = entry.texture;
    entry.shown->state = State::kReady;
    textures_.SetIndex(*entry.shown, srv);
  }
}

//=== Private Implementation =================================================//

/*!
 Initiates asynchronous loading of a texture resource. The entry keeps
 publishing its fallback until the upload completes.

 @param resource_key Opaque ResourceKey identifying the resource to load
 @param entry Entry whose current identity the completion must match
*/
auto TextureResidency::Impl::InitiateAsyncLoad(
  content::ResourceKey resource_key, const TextureEntry& entry,
  const char* reason) -> void
{
  LOG_F(INFO,
    "Initiating async load for resource key: {} (reason={}, entry={})",
    resource_key, reason, entry.handle.index);

  texture_loader_->StartLoadTexture(resource_key,
    [gate = callback_gate_, this, resource_key, handle = entry.handle](
      // NOLINTNEXTLINE(*-unnecessary-value-param)
      std::shared_ptr<data::TextureResource> tex_res) -> void {
      {
        std::scoped_lock lock(gate->mutex);
        if (!gate->alive) {
          return;
        }
      }

      this->OnTextureResourceLoaded(resource_key, handle, std::move(tex_res));
    });
}

/*!
 Handle completion of an async texture load request.

 This callback may run off the render thread. It only queues the decoded
 payload; `SubmitQueuedTextureUploads()` validates the entry identity and
 submits the upload on the render thread.

 @param resource_key Opaque key for the entry being updated.
 @param handle Entry identity captured when the load request was issued.
 @param tex_res Loaded texture resource, or `nullptr` on load failure.
*/
auto TextureResidency::Impl::OnTextureResourceLoaded(
  const content::ResourceKey resource_key, const EntryHandle handle,
  // NOLINTNEXTLINE(*-unnecessary-value-param) - moved from a lambda capture
  std::shared_ptr<data::TextureResource> tex_res) -> void
{
  bool deferred = false;
  if (tex_res) {
    const auto data_bytes = tex_res->GetDataSize();
    std::scoped_lock lock(pending_uploads_mutex_);
    const bool would_exceed_backlog_cap = pending_upload_bytes_ != 0U
      && pending_upload_bytes_ + data_bytes > limits_.max_pending_upload_bytes;
    if (!would_exceed_backlog_cap) {
      pending_upload_bytes_ += data_bytes;
      pending_uploads_.push_back(PendingUpload {
        .key = resource_key,
        .resource = std::move(tex_res),
        .handle = handle,
      });
    } else {
      deferred = true;
    }
  } else {
    std::scoped_lock lock(pending_uploads_mutex_);
    pending_uploads_.push_back(PendingUpload {
      .key = resource_key,
      .resource = nullptr,
      .handle = handle,
    });
  }

  if (deferred) {
    std::scoped_lock lock(deferred_retries_mutex_);
    if (deferred_retry_keys_.insert(resource_key).second) {
      deferred_retries_.push_back(DeferredRetry {
        .key = resource_key,
        .handle = handle,
      });
    }
    ++lifecycle_async_backlog_deferrals_;
    LOG_F(WARNING,
      "Deferring decoded texture {} because pending upload backlog would "
      "exceed {} bytes",
      resource_key, limits_.max_pending_upload_bytes);
  } else {
    ++lifecycle_async_enqueued_;
  }
}

auto TextureResidency::Impl::FindEntryOrLog(
  const content::ResourceKey resource_key) -> TextureEntry*
{
  auto it = texture_map_.find(resource_key);
  if (it == texture_map_.end()) {
    LOG_F(
      WARNING, "Async load completed but entry missing for {}", resource_key);
    return nullptr;
  }
  return &it->second;
}

auto TextureResidency::Impl::SubmitQueuedTextureUploads(
  const std::size_t max_bytes) -> void
{
  DCHECK_NOTNULL_F(uploader_, "UploadCoordinator cannot be null");
  DCHECK_NOTNULL_F(staging_provider_, "StagingProvider cannot be null");

  std::size_t submitted_bytes = 0U;

  for (std::size_t visit = 0; visit < limits_.max_upload_visits_per_frame;
    ++visit) {
    if (submitted_bytes >= max_bytes) {
      return;
    }

    PendingUpload pending;
    {
      std::scoped_lock lock(pending_uploads_mutex_);
      if (pending_uploads_.empty()) {
        return;
      }
      const auto& next = pending_uploads_.front();
      if (next.resource && submitted_bytes != 0U
        && next.resource->GetDataSize() > max_bytes - submitted_bytes) {
        return;
      }
      pending = std::move(pending_uploads_.front());
      pending_uploads_.pop_front();
      if (pending.resource) {
        pending_upload_bytes_
          -= (std::min)(pending_upload_bytes_, pending.resource->GetDataSize());
      }
    }

    TextureEntry* entry_ptr = this->FindEntryOrLog(pending.key);
    if (entry_ptr == nullptr) {
      continue;
    }
    auto& entry = *entry_ptr;

    if (!IsCurrent(entry, pending.handle)) {
      ++lifecycle_stale_discard_count_;
      DLOG_F(4, "Discarding pending upload for {} due to eviction or reload",
        pending.key);
      continue;
    }

    if (!pending.resource) {
      LOG_F(WARNING, "Async texture load returned null for resource {}",
        pending.key);
      HandleFailure(pending.key, entry);
      continue;
    }

    if (texture_loader_->PeekTexture(pending.key) == nullptr) {
      // It found no room in the cache, or has left it already.
      GiveUp(pending.key, entry);
    }
    entry.shown->type = pending.resource->GetTextureType();
    if (!entry.texture) {
      textures_.SetIndex(
        *entry.shown, FallbackIndex(FallbackKind::kPlaceholder, entry));
    }
    const auto data_bytes = pending.resource->GetDataSize();
    if (data_bytes > max_bytes && submitted_bytes == 0U) {
      LOG_F(WARNING,
        "Texture {} requires {} bytes; exceeds per-frame budget {}. Submitting "
        "anyway.",
        pending.key, data_bytes, max_bytes);
    }

    DLOG_F(2, "format: {}", pending.resource->GetFormat());
    DLOG_F(2, "size: {}x{}x{}", pending.resource->GetWidth(),
      pending.resource->GetHeight(), pending.resource->GetDepth());
    DLOG_F(2, "mips: {}", pending.resource->GetMipCount());
    DLOG_F(2, "layers: {}", pending.resource->GetArrayLayers());
    DLOG_F(2, "data_alignment: {}", pending.resource->GetDataAlignment());
    DLOG_F(2, "data_bytes: {}", pending.resource->GetData().size());

    const auto prepared_result
      = PrepareTexture2DUpload(*gfx_, *pending.resource, pending.key);
    // The CPU payload is released after upload; measure while it is here.
    entry.shown->cube_illuminance = MeasureCubeIlluminance(*pending.resource);
    if (std::holds_alternative<PrepareTexture2DUploadFailure>(
          prepared_result)) {
      const auto& failure
        = std::get<PrepareTexture2DUploadFailure>(prepared_result);
      switch (failure.reason) {
      case PrepareTexture2DUploadFailure::Reason::kUnsupportedTextureType:
        LOG_F(ERROR,
          "Texture async upload only supports 2D textures, 2D arrays, and "
          "cubemaps");
        break;
      case PrepareTexture2DUploadFailure::Reason::kUnsupportedFormat:
        LOG_F(
          ERROR, "Texture upload only supports uncompressed and BC7 formats");
        break;
      case PrepareTexture2DUploadFailure::Reason::kUnsupportedDepth:
        LOG_F(ERROR, "Texture async upload only supports 2D textures");
        break;
      case PrepareTexture2DUploadFailure::Reason::kCreateTextureException:
        LOG_F(ERROR, "CreateTexture threw during async load");
        break;
      case PrepareTexture2DUploadFailure::Reason::kCreateTextureReturnedNull:
        LOG_F(ERROR, "CreateTexture returned null during async load");
        break;
      }

      HandleFailure(pending.key, entry);
      continue;
    }

    auto prepared = std::get<PreparedTexture2DUpload>(prepared_result);
    this->SubmitTextureUpload(pending.key, entry, prepared.desc,
      std::move(prepared.new_texture),
      std::move(prepared.layout.dst_subresources),
      std::move(prepared.layout.src_view), prepared.layout.trailing_bytes);

    submitted_bytes += data_bytes;
  }
}

auto TextureResidency::Impl::ReissueDeferredLoads(const std::size_t max_retries)
  -> void
{
  for (std::size_t attempts = 0; attempts < max_retries; ++attempts) {
    {
      std::scoped_lock lock(pending_uploads_mutex_);
      if (pending_upload_bytes_ >= limits_.deferred_retry_low_watermark_bytes) {
        return;
      }
    }

    DeferredRetry retry {};
    {
      std::scoped_lock lock(deferred_retries_mutex_);
      if (deferred_retries_.empty()) {
        return;
      }
      retry = deferred_retries_.front();
      deferred_retries_.pop_front();
      deferred_retry_keys_.erase(retry.key);
    }

    auto* entry_ptr = FindEntryOrLog(retry.key);
    if (entry_ptr == nullptr) {
      continue;
    }
    auto& entry = *entry_ptr;
    if (!IsCurrent(entry, retry.handle) || entry.pending_ticket.has_value()) {
      continue;
    }

    ++lifecycle_async_retries_;
    InitiateAsyncLoad(retry.key, entry, "deferred_backlog_retry");
  }
}

//=== Eviction ==============================================================//

auto TextureResidency::Impl::GiveUp(
  const content::ResourceKey resource_key, TextureEntry& entry) -> void
{
  if (!entry.given_up) {
    given_up_.push_back({ .key = resource_key });
    entry.given_up = true;
  }
}

/*!
 The notices move into the list of what is given up without an allocation, so
 none is lost when memory is short.
*/
auto TextureResidency::Impl::TakeNotices() -> void
{
  auto notices = std::list<GivenUp> {};
  {
    const std::scoped_lock lock(notices_mutex_);
    notices.swap(notices_);
  }
  while (!notices.empty()) {
    const auto notice = notices.begin();
    const auto found = texture_map_.find(notice->key);
    if (found == texture_map_.end() || found->second.given_up
      || found->second.shown->state == State::kGone) {
      notices.erase(notice);
      continue;
    }
    found->second.given_up = true;
    given_up_.splice(given_up_.end(), notices, notice);
  }
}

/*!
 Visits a limited number in each frame. Those that are held go to the end of the
 line.
*/
auto TextureResidency::Impl::EvictGivenUp() -> void
{
#ifdef OXYGEN_WITH_TRACY
  static const profiling::CpuProfileScopeDesc kScope { .label
    = "Vortex.Texture.EvictGivenUp",
    .category = profiling::ProfileCategory::kUpload };
  const profiling::CpuProfileScope profile(kScope);
#endif
  const auto visits
    = std::min(given_up_.size(), limits_.max_eviction_visits_per_frame);
  for (std::size_t visit = 0; visit < visits; ++visit) {
    const auto next = given_up_.begin();
    if (textures_.IsHeld(next->key)) {
      given_up_.splice(given_up_.end(), given_up_, next);
      continue;
    }
    Evict(texture_map_.at(next->key));
    LOG_F(2, "Evicted {} (reason={})", next->key, next->reason);
    given_up_.erase(next);
  }
}

/*!
 Its textures retire with their descriptors, once the frames that may read them
 are complete. When this fails, `entry` is as it was, and can be evicted later.
*/
auto TextureResidency::Impl::Evict(TextureEntry& entry) -> void
{
  gfx_->RetireResource(entry.pending_texture);
  gfx_->RetireResource(entry.texture);
  entry.bytes = 0U;
  entry.shown->texture.reset();
  RetireEntryHandle(entry);
  entry.pending_ticket.reset();
  entry.given_up = false;
  entry.shown->state = State::kGone;
  textures_.SetIndex(
    *entry.shown, FallbackIndex(FallbackKind::kPlaceholder, entry));
}

auto TextureResidency::Impl::SubmitTextureUpload(
  const content::ResourceKey resource_key, TextureEntry& entry,
  const graphics::TextureDesc& desc,
  std::shared_ptr<graphics::Texture>&& new_texture,
  std::vector<vortex::upload::UploadSubresource>&& dst_subresources,
  vortex::upload::UploadTextureSourceView&& src_view,
  const std::size_t trailing_bytes) -> void
{
  DCHECK_NOTNULL_F(uploader_, "UploadCoordinator cannot be null");
  DCHECK_NOTNULL_F(staging_provider_, "StagingProvider cannot be null");

  DLOG_SCOPE_F(3, "TextureResidency SubmitTextureUpload");
  DLOG_F(3, "resource: {}", resource_key);
  DLOG_F(3, "debug_name: {}", desc.debug_name);
  DLOG_F(3, "format: {}", desc.format);
  DLOG_F(3, "size: {}x{}x{}", desc.width, desc.height, desc.depth);
  DLOG_F(3, "mips: {}", desc.mip_levels);
  DLOG_F(3, "layers: {}", desc.array_size);
  DLOG_F(3, "subresources: {}", dst_subresources.size());
  DLOG_F(3, "trailing_bytes: {}", trailing_bytes);

  if (trailing_bytes != 0U) {
    LOG_F(INFO, "TextureResource had {} trailing bytes after planned upload",
      trailing_bytes);
  }

  auto bytes = std::uint64_t { 0U };
  for (const auto& subresource : src_view.subresources) {
    bytes += subresource.bytes.size();
  }

  vortex::upload::UploadRequest req {
    .kind = vortex::upload::UploadKind::kTexture2D,
    .debug_name = desc.debug_name,
    .desc = vortex::upload::UploadTextureDesc {
      .dst = new_texture,
      .width = desc.width,
      .height = desc.height,
      .depth = desc.depth,
      .format = desc.format,
    },
    .subresources = std::move(dst_subresources),
    .data = std::move(src_view),
  };

  const auto work = pending_completions_.emplace(pending_completions_.end(),
    PendingCompletion {
      .key = resource_key,
      .handle = entry.handle,
      .ticket_id = vortex::upload::TicketId { 0 },
    });
  bool tracked = false;
  const ScopeGuard rollback([&] noexcept -> void {
    if (!tracked) {
      pending_completions_.erase(work);
    }
  });
  const auto upload_result = uploader_->Submit(req, *staging_provider_);
  if (!upload_result) {
    const auto error_code
      = oxygen::vortex::upload::make_error_code(upload_result.error());
    LOG_F(ERROR, "Texture upload failed ({}): {}", desc.debug_name,
      error_code.message());

    gfx_->RetireResource(new_texture);
    HandleFailure(resource_key, entry);
    return;
  }

  ++total_upload_submissions_;
  sent_bytes_ += bytes;
  entry.bytes = bytes;

  DLOG_F(3, "ticket: {}", upload_result->Id());

  // Registered now so that retirement releases it on every path; its view is
  // registered when the upload completes.
  gfx_->GetResourceRegistry().Register(new_texture);

  work->ticket_id = upload_result->Id();
  entry.pending_ticket = *upload_result;
  entry.pending_texture = std::move(new_texture);
  tracked = true;
  DLOG_F(3, "submitted upload ticket {} for resource {}",
    entry.pending_ticket->Id(), resource_key);
}

/*!
 A texture that could not be loaded shows the error texture of its shape. One
 that could only not be sent stays white. Both are tried again when somebody
 asks for them after all who hold them now have let go.
*/
auto TextureResidency::Impl::HandleFailure(
  const content::ResourceKey resource_key, TextureEntry& entry) -> void
{
  // The loader does not say when it gives up what it does not have.
  GiveUp(resource_key, entry);
  ++load_failures_;
  entry.shown->state = State::kFailed;
  entry.pending_ticket.reset();
  gfx_->RetireResource(entry.pending_texture);
  entry.bytes = 0U;
  textures_.SetIndex(*entry.shown, FallbackIndex(FallbackKind::kError, entry));
  LOG_F(INFO, "Published the error texture for resource {}", resource_key);
}

auto TextureResidency::Impl::GetStats() const -> ResidencyStats
{
  auto stats = ResidencyStats {
    .most = entry_indices_.IndexCount(),
    .added = entry_indices_.GetTelemetrySnapshot().allocate_calls,
    .evicted = lifecycle_entry_retirements_,
    .sent_bytes = sent_bytes_,
  };
  for (const auto& [key, entry] : texture_map_) {
    stats.bytes += entry.bytes;
    switch (entry.shown->state) {
    case State::kComing:
      ++stats.coming;
      break;
    case State::kReady:
      ++stats.ready;
      break;
    case State::kFailed:
      ++stats.failed;
      break;
    case State::kGone:
      break;
    }
  }
  return stats;
}

auto TextureResidency::Impl::GetPendingUploadCount() const noexcept
  -> std::size_t
{
  std::scoped_lock lock(pending_uploads_mutex_);
  return pending_uploads_.size();
}

auto TextureResidency::Impl::GetPendingUploadBytes() const noexcept
  -> std::size_t
{
  std::scoped_lock lock(pending_uploads_mutex_);
  return pending_upload_bytes_;
}

auto TextureResidency::Impl::GetDeferredRetryCount() const noexcept
  -> std::size_t
{
  std::scoped_lock lock(deferred_retries_mutex_);
  return deferred_retries_.size();
}

auto TextureResidency::Impl::GetPendingUploadByteBudget() const noexcept
  -> std::size_t
{
  return limits_.max_pending_upload_bytes;
}

} // namespace oxygen::vortex::resources
