//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <utility>

#include <Oxygen/Config/RendererConfig.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/ByteUnits.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Graphics/Common/AllocationBudget.h>
#include <Oxygen/Graphics/Common/DescriptorAllocator.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Graphics/Common/ManagedResource.h>
#include <Oxygen/Graphics/Common/ResourceRegistry.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Graphics/Common/Types/DescriptorVisibility.h>
#include <Oxygen/Graphics/Common/Types/ResourceStates.h>
#include <Oxygen/Graphics/Common/Types/ResourceViewType.h>
#include <Oxygen/Scene/Light/LightCommon.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/Shadows/Internal/ConventionalShadowTargetAllocator.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowProjection.h>
#include <Oxygen/Vortex/Shadows/Internal/SharedShadowMap.h>
#include <Oxygen/Vortex/Shadows/Types/Generated.ShadowContracts.h>
#include <Oxygen/Vortex/Types/FrameLightSelection.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>

namespace oxygen::vortex::shadows::internal {

namespace {

  //! A depth view of `count` layers of a local map texture, to draw into.
  auto LayersDsvDesc(const std::uint32_t first, const std::uint32_t count)
    -> graphics::TextureViewDescription
  {
    return {
      .view_type = graphics::ResourceViewType::kTexture_DSV,
      .visibility = graphics::DescriptorVisibility::kCpuOnly,
      .format = Format::kDepth32,
      .dimension = TextureType::kTexture2DArray,
      .sub_resources = {
        .base_mip_level = 0U,
        .num_mip_levels = 1U,
        .base_array_slice = first,
        .num_array_slices = count,
      },
    };
  }

  constexpr std::uint32_t kLowDirectionalResolution = 1024U;
  constexpr std::uint32_t kMediumDirectionalResolution = 2048U;
  constexpr std::uint32_t kHighDirectionalResolution = 3072U;
  constexpr std::uint32_t kUltraDirectionalResolution = 4096U;

  constexpr auto kDirectionalRequestedResolutions = std::array {
    kLowDirectionalResolution,
    kMediumDirectionalResolution,
    kHighDirectionalResolution,
    kUltraDirectionalResolution,
  };

  auto ResolveDirectionalResolutionRequest(
    const scene::ShadowResolutionHint hint) -> std::uint32_t
  {
    const auto index = static_cast<std::size_t>(hint);
    return index < kDirectionalRequestedResolutions.size()
      ? kDirectionalRequestedResolutions.at(index)
      : kDirectionalRequestedResolutions.front();
  }

  auto ResolveDirectionalResolutionBudget(const ShadowQualityTier quality_tier)
    -> std::uint32_t
  {
    switch (quality_tier) {
    case ShadowQualityTier::kLow:
      return kLowDirectionalResolution;
    case ShadowQualityTier::kMedium:
      return kMediumDirectionalResolution;
    case ShadowQualityTier::kHigh:
      return kHighDirectionalResolution;
    case ShadowQualityTier::kUltra:
      return kUltraDirectionalResolution;
    default:
      return kMediumDirectionalResolution;
    }
  }

  auto ResolveDirectionalResolution(
    const scene::ShadowResolutionHint resolution_hint,
    const ShadowQualityTier quality_tier) -> std::uint32_t
  {
    return (std::min)(ResolveDirectionalResolutionRequest(resolution_hint),
      ResolveDirectionalResolutionBudget(quality_tier));
  }

  auto ResolveDepthSrvFormat(const Format format) -> Format
  {
    return format == Format::kDepth32 ? Format::kR32Float : format;
  }

  //! Whether a map with these depths fits into the place of `last`.
  auto HasSameShape(const LocalShadowDepth& depth,
    const std::shared_ptr<ShadowMapOwner>& last) -> bool
  {
    return last != nullptr
      && last->version->depth.resolution == depth.resolution
      && last->version->depth.is_cube == depth.is_cube;
  }

} // namespace

ConventionalShadowTargetAllocator::ConventionalShadowTargetAllocator(
  Renderer& renderer, MakeRoom make_room)
  : renderer_(renderer)
  , make_room_(std::move(make_room))
{
}

ConventionalShadowTargetAllocator::~ConventionalShadowTargetAllocator()
{
  for (auto& [id, allocations] : views_) {
    Retire(allocations);
  }
  {
    std::scoped_lock lock(local_pool_->mutex);
    local_pool_->closed = true;
    local_pool_->reuse.Close();
  }
  local_chunks_.clear();
}

auto ConventionalShadowTargetAllocator::Retire(SurfaceAllocation& allocation)
  -> void
{
  if (!allocation.surface) {
    return;
  }
  auto gfx = renderer_.GetGraphics();
  if (!gfx) {
    allocation = {};
    return;
  }
  gfx->RetireResource(allocation.surface);
  allocation = {};
}

auto ConventionalShadowTargetAllocator::Retire(ViewAllocations& allocations)
  -> void
{
  for (auto& [id, surface] : allocations.directional) {
    Retire(surface);
  }
}

auto ConventionalShadowTargetAllocator::OnFrameStart(
  frame::SequenceNumber sequence, frame::Slot slot) -> void
{
  if (sequence == current_sequence_) {
    return;
  }
  (void)slot;
  for (auto it = views_.begin(); it != views_.end();) {
    if (it->second.last_used != current_sequence_) {
      Retire(it->second);
      it = views_.erase(it);
    } else {
      ++it;
    }
  }
  PruneLocalChunks();
  std::erase_if(observed_backings_,
    [](const auto& item) -> auto { return item.texture.expired(); });
  std::erase_if(observed_versions_,
    [](const auto& item) -> auto { return item.expired(); });
  current_sequence_ = sequence;
}

auto ConventionalShadowTargetAllocator::Touch(ViewId view_id)
  -> ViewAllocations&
{
  auto& view = views_[view_id];
  view.last_used = current_sequence_;
  return view;
}

auto ConventionalShadowTargetAllocator::RetainDirectionalSurfaces(
  const std::span<const LightSelectionIndex> selections) -> void
{
  const auto active = std::unordered_set<LightSelectionIndex>(
    selections.begin(), selections.end());
  for (auto& [view_id, view] : views_) {
    for (auto it = view.directional.begin(); it != view.directional.end();) {
      if (!active.contains(it->first)) {
        Retire(it->second);
        it = view.directional.erase(it);
      } else {
        ++it;
      }
    }
  }
}

auto ConventionalShadowTargetAllocator::AcquireSurface(
  SurfaceAllocation& current, std::uint32_t layers, std::uint32_t resolution,
  bool cube, const char* name, std::uint32_t capacity_layers) -> bool
{
  if (layers == 0U || resolution == 0U) {
    return false;
  }
  if (current.surface && current.srv.IsValid() && current.layers >= layers
    && current.resolution == glm::uvec2 { resolution, resolution }) {
    current.last_used = current_sequence_;
    return true;
  }
  auto gfx = renderer_.GetGraphics();
  if (!gfx) {
    return false;
  }
  graphics::TextureDesc desc {};
  desc.width = desc.height = resolution;
  desc.array_size = (std::max)(layers, capacity_layers);
  desc.format = Format::kDepth32;
  desc.texture_type
    = cube ? TextureType::kTextureCubeArray : TextureType::kTexture2DArray;
  desc.debug_name = name;
  desc.is_shader_resource = desc.is_render_target = desc.is_typeless = true;
  desc.use_clear_value = true;
  desc.clear_value = graphics::Color { 0.0F, 0.0F, 0.0F, 0.0F };
  desc.initial_state = graphics::ResourceStates::kDepthWrite;
  desc.allocation_budget = { .owner = renderer_.GetLightingAllocationBudget() };
  auto surface = CreateTexture(desc, layers);
  if (!surface) {
    return false;
  }
  auto& registry = gfx->GetResourceRegistry();
  registry.Register(surface);
  const auto view_desc = graphics::TextureViewDescription {
    .view_type = graphics::ResourceViewType::kTexture_SRV,
    .visibility = graphics::DescriptorVisibility::kShaderVisible,
    .format = ResolveDepthSrvFormat(desc.format),
    .dimension = desc.texture_type,
    .sub_resources = graphics::TextureSubResourceSet::EntireTexture(),
  };
  auto& descriptors = gfx->GetDescriptorAllocator();
  auto handle
    = descriptors.AllocateRaw(view_desc.view_type, view_desc.visibility);
  if (!handle.IsValid()) {
    registry.UnRegisterResource(*surface);
    return false;
  }
  const auto srv = descriptors.GetShaderVisibleIndex(handle);
  try {
    const auto view
      = registry.RegisterView(*surface, std::move(handle), view_desc);
    if (!view->IsValid()) {
      registry.UnRegisterResource(*surface);
      return false;
    }
  } catch (...) {
    registry.UnRegisterResource(*surface);
    throw;
  }
  // Commit only after the replacement and descriptor are complete. The old
  // backing remains charged until deferred retirement and all leases release.
  Retire(current);
  const auto surface_layers = surface->GetDescriptor().array_size;
  current = {
    .surface = std::move(surface),
    .srv = srv,
    .resolution = { resolution, resolution },
    .layers = surface_layers,
    .last_used = current_sequence_,
  };
  return true;
}

auto ConventionalShadowTargetAllocator::AcquireDirectionalSurface(
  ViewId view_id, LightSelectionIndex selection_index,
  std::uint32_t cascade_count, scene::ShadowResolutionHint hint)
  -> DirectionalAllocation
{
  if (cascade_count == 0U
    || cascade_count > kFrameDirectionalLightMaxCascades) {
    return {};
  }
  auto& surface = Touch(view_id).directional[selection_index];
  if (!AcquireSurface(surface, cascade_count,
        ResolveDirectionalResolution(hint, renderer_.GetShadowQualityTier()),
        false, "Vortex.DirectionalShadowSurface")) {
    return {};
  }
  return {
    .surface = surface.surface,
    .surface_srv = surface.srv,
    .resolution = surface.resolution,
    .cascade_count = cascade_count,
  };
}

ConventionalShadowTargetAllocator::LocalAcquisition::~LocalAcquisition()
{
  if (!owner_ || !replaced_) {
    return;
  }
  auto& backing = *owner_->version->slot->backing;
  std::scoped_lock lock(backing.mutex);
  if (!backing.quarantined
    && owner_->version->state != ShadowMapVersion::State::kSubmitted) {
    replaced_->version->accepting = true;
  }
}

auto ConventionalShadowTargetAllocator::LocalAcquisition::Commit() noexcept
  -> std::shared_ptr<ShadowMapOwner>
{
  replaced_.reset();
  return std::move(owner_);
}

auto ConventionalShadowTargetAllocator::CreateTexture(
  graphics::TextureDesc desc, const std::uint32_t least_layers)
  -> std::shared_ptr<graphics::Texture>
{
  auto& gfx = *renderer_.GetGraphics();
  try {
    return gfx.CreateTexture(desc);
  } catch (const graphics::AllocationBudgetExceeded&) {
    const auto has_more_room = make_room_ && make_room_();
    if (has_more_room) {
      PruneLocalChunks();
      gfx.PollCompletedUses();
    } else if (desc.array_size == least_layers) {
      throw;
    }
  }
  // Room for further maps is not worth a map that is missing.
  desc.array_size = least_layers;
  return gfx.CreateTexture(desc);
}

auto ConventionalShadowTargetAllocator::HasRoomForStillMaps(
  const SizeBytes size) const -> bool
{
  constexpr auto kPartForOthers = 8U; // an eighth
  const auto memory = renderer_.GetLightingAllocationBudget()->Snapshot();
  const auto limit = memory.limits.total.get();
  return memory.allocated.get() + size.get()
    <= limit - (limit / kPartForOthers);
}

auto ConventionalShadowTargetAllocator::CreateStillTexture(
  const graphics::TextureDesc& desc) -> std::shared_ptr<graphics::Texture>
{
  const auto size = SizeBytes {
    std::uint64_t { desc.width } * desc.height * desc.array_size
      * sizeof(float),
  };
  if (!HasRoomForStillMaps(size)) {
    throw graphics::AllocationBudgetExceeded { size, SizeBytes { 0U } };
  }
  return renderer_.GetGraphics()->CreateTexture(desc);
}

auto ConventionalShadowTargetAllocator::CreateLocalBacking(
  const LocalShadowDepth& depth, const MapPurpose purpose)
  -> std::shared_ptr<SharedShadowBacking>
{
  const auto resolution = depth.resolution;
  const auto cube = depth.is_cube;
  auto gfx = renderer_.GetGraphics();
  if (!gfx) {
    throw std::logic_error("Graphics backend is unavailable");
  }
  auto backing = std::make_shared<SharedShadowBacking>();
  const auto faces = cube ? 6U : 1U;
  graphics::TextureDesc desc;
  desc.width = desc.height = resolution;
  desc.array_size = LocalChunkCapacity(resolution, cube) * faces;
  desc.format = Format::kDepth32;
  desc.texture_type
    = cube ? TextureType::kTextureCubeArray : TextureType::kTexture2DArray;
  desc.is_shader_resource = desc.is_render_target = desc.is_typeless = true;
  desc.use_clear_value = true;
  desc.clear_value = graphics::Color { 0, 0, 0, 0 };
  desc.initial_state = graphics::ResourceStates::kDepthWrite;
  const auto is_still = purpose == MapPurpose::kStill;
  desc.debug_name = std::string { "Vortex." } + (is_still ? "Still" : "Shared")
    + (cube ? "PointShadows" : "SpotShadows");
  desc.allocation_budget = { .owner = renderer_.GetLightingAllocationBudget() };
  backing->texture
    = is_still ? CreateStillTexture(desc) : CreateTexture(desc, faces);
  if (!backing->texture) {
    throw std::runtime_error("Local shadow backing allocation failed");
  }
  const auto layer_count = backing->texture->GetDescriptor().array_size;
  const auto views = std::array {
    graphics::TextureViewRequest {
      .description = {
        .view_type = graphics::ResourceViewType::kTexture_SRV,
        .visibility = graphics::DescriptorVisibility::kShaderVisible,
        .format = Format::kR32Float,
        .dimension = desc.texture_type,
      },
      .domain = {},
    },
    graphics::TextureViewRequest {
      .description = LayersDsvDesc(0U, layer_count),
      .domain = {},
    },
  };
  auto managed = gfx->GetResourceRegistry().RegisterManagedTexture(
    backing->texture, views);
  if (!managed) {
    throw std::runtime_error("Local shadow registration/view creation failed");
  }
  backing->srv = managed->views.front().shader_visible_index;
  backing->all_layers_dsv = managed->views.back().view;
  backing->registration = std::move(managed->registration);
  backing->resolution = resolution;
  backing->cube = cube;
  backing->purpose = purpose;
  backing->map_capacity = layer_count / faces;
  backing->map_dsvs.resize(backing->map_capacity);
  backing->layer_dsvs.resize(layer_count);
  backing->queues.reserve(4);
  observed_backings_.push_back(
    { .backing = backing, .texture = backing->texture });
  return backing;
}
auto ConventionalShadowTargetAllocator::EnsureSlotView(
  const ShadowSlotCore& slot) -> void
{
  auto& backing = *slot.backing;
  // It is made last: when it is there, all are.
  auto& map_dsv = backing.map_dsvs.at(slot.offset);
  if (map_dsv->IsValid()) {
    return;
  }
  auto& registry = renderer_.GetGraphics()->GetResourceRegistry();
  auto lease = registry.AcquireManaged(backing.registration.Identity());
  if (!lease) {
    throw std::logic_error("Local shadow backing is retired");
  }
  const auto view_of = [&](const std::uint32_t first,
                         const std::uint32_t count) -> graphics::NativeView {
    const auto view = registry.AcquireManagedView<graphics::Texture>(
      *lease, LayersDsvDesc(first, count));
    if (!view) {
      throw std::runtime_error("Local shadow DSV creation failed");
    }
    return view->view;
  };
  const auto side_count = backing.cube ? kCubeLocalShadowFaceCount : 1U;
  const auto first_layer = slot.offset * side_count;
  for (auto layer = first_layer; layer < first_layer + side_count; ++layer) {
    backing.layer_dsvs.at(layer) = view_of(layer, 1U);
  }
  map_dsv = view_of(first_layer, side_count);
}
auto ConventionalShadowTargetAllocator::AcquirePhysicalSlot(
  const LocalShadowDepth& depth, const MapPurpose purpose)
  -> std::shared_ptr<ShadowSlotCore>
{
  std::shared_ptr<SharedShadowBacking> backing;
  uint32_t offset = 0;
  for (const auto& candidate : local_chunks_) {
    const auto suits = candidate->resolution == depth.resolution
      && candidate->cube == depth.is_cube && candidate->purpose == purpose;
    if (!suits || !CanWriteBacking(*candidate)) {
      continue;
    }
    std::array<bool, 64> occupied {};
    for (const auto& weak : local_pool_->slots) {
      if (const auto slot = weak.lock(); slot && slot->backing == candidate) {
        std::scoped_lock lock(slot->mutex);
        if (!slot->retirement.IsResolved()) {
          occupied.at(slot->offset) = true;
        }
      }
    }
    for (offset = 0; offset < candidate->map_capacity && occupied.at(offset);
      ++offset) { }
    if (offset < candidate->map_capacity) {
      backing = candidate;
      break;
    }
  }
  const bool new_chunk = !backing;
  if (new_chunk) {
    if (local_chunks_.size() == local_chunks_.capacity()) {
      local_chunks_.reserve(
        (std::max)(size_t { 4 }, local_chunks_.capacity() * 2));
    }
    backing = CreateLocalBacking(depth, purpose);
    offset = 0;
  }
  auto slot = std::make_shared<ShadowSlotCore>();
  slot->backing = std::move(backing);
  slot->offset = offset;
  ShadowSlotIndex index;
  {
    std::scoped_lock lock(local_pool_->mutex);
    if (local_pool_->closed) {
      throw std::logic_error("Shadow slot pool is closed");
    }
    if (local_pool_->free_count != 0) {
      index = local_pool_->free.at(--local_pool_->free_count);
    } else {
      index
        = ShadowSlotIndex { static_cast<uint32_t>(local_pool_->slots.size()) };
      // Allocate every return entry before its slot becomes live. Retirement
      // writes existing storage and cannot grow a vector in a noexcept
      // callback.
      local_pool_->free.resize(local_pool_->slots.size() + 1);
      local_pool_->slots.emplace_back();
    }
  }
  try {
    slot->handle = local_pool_->reuse.ActivateSlot(index);
  } catch (...) {
    std::scoped_lock lock(local_pool_->mutex);
    local_pool_->free.at(local_pool_->free_count++) = index;
    throw;
  }
  slot->pool = local_pool_;
  [[maybe_unused]] const auto activated = slot->retirement.Activate();
  assert(activated);
  local_pool_->slots.at(index.get()) = slot;
  EnsureSlotView(*slot);
  if (new_chunk) {
    local_chunks_.push_back(slot->backing);
  }
  return slot;
}
auto ConventionalShadowTargetAllocator::PruneLocalChunks() -> void
{
  std::erase_if(local_chunks_, [&](const auto& backing) -> auto {
    return std::ranges::none_of(
      local_pool_->slots, [&](const auto& weak) -> bool {
        const auto slot = weak.lock();
        if (!slot || slot->backing != backing) {
          return false;
        }
        std::scoped_lock lock(slot->mutex);
        return !slot->retirement.IsResolved();
      });
  });
}

auto ConventionalShadowTargetAllocator::AcquireLocalMap(
  const LocalShadowDepth& depth, std::shared_ptr<ShadowMapOwner> last)
  -> LocalAcquisition
{
  if (!HasSameShape(depth, last)) {
    ++decisions_.first_allocations;
    return Acquire(depth, MapPurpose::kForViews, nullptr, nullptr);
  }
  if (!CanReplaceVersion(*last->version)) {
    ++decisions_.copy_on_write_reader;
    return Acquire(depth, MapPurpose::kForViews, nullptr, nullptr);
  }
  ++decisions_.in_place_updates;
  auto slot = last->version->slot;
  return Acquire(
    depth, MapPurpose::kForViews, std::move(slot), std::move(last));
}

auto ConventionalShadowTargetAllocator::TryAcquireStillMap(
  const LocalShadowDepth& depth, std::shared_ptr<ShadowMapOwner> last)
  -> std::optional<LocalAcquisition>
{
  if (HasSameShape(depth, last) && CanReplaceVersion(*last->version)) {
    auto slot = last->version->slot;
    return Acquire(depth, MapPurpose::kStill, std::move(slot), std::move(last));
  }
  if (still_refused_ == current_sequence_) {
    return std::nullopt;
  }
  try {
    return Acquire(depth, MapPurpose::kStill, nullptr, nullptr);
  } catch (const graphics::AllocationBudgetExceeded&) {
    still_refused_ = current_sequence_;
    return std::nullopt;
  }
}

auto ConventionalShadowTargetAllocator::Acquire(const LocalShadowDepth& depth,
  const MapPurpose purpose, std::shared_ptr<ShadowSlotCore> slot,
  std::shared_ptr<ShadowMapOwner> last) -> LocalAcquisition
{
  if (depth.resolution == 0U) {
    throw std::invalid_argument("A shadow map without a resolution");
  }
  try {
    auto acquired = LocalAcquisition {};
    if (slot == nullptr) {
      slot = AcquirePhysicalSlot(depth, purpose);
    }
    acquired.owner_ = std::make_shared<ShadowMapOwner>(
      std::make_shared<ShadowMapVersion>(std::move(slot), depth));
    observed_versions_.push_back(acquired.owner_->version);
    if (last != nullptr) {
      std::scoped_lock lock(last->version->slot->backing->mutex);
      last->version->accepting = false;
      acquired.replaced_ = std::move(last);
    }
    return acquired;
  } catch (...) {
    PruneLocalChunks();
    if (auto gfx = renderer_.GetGraphics()) {
      gfx->PollCompletedUses();
    }
    throw;
  }
}

auto ConventionalShadowTargetAllocator::InspectLocalSharing() const
  -> ShadowSharingDiagnostics
{
  auto result = decisions_;
  result.live_versions
    = static_cast<std::uint64_t>(std::ranges::count_if(observed_versions_,
      [](const std::weak_ptr<ShadowMapVersion>& version) -> bool {
        return !version.expired();
      }));
  for (const auto& item : observed_backings_) {
    auto texture = item.texture.lock();
    if (!texture) {
      continue;
    }
    auto backing = item.backing.lock();
    std::uint64_t spare = 0;
    bool closing = true;
    if (backing) {
      std::uint64_t occupied = 0;
      for (const auto& weak : local_pool_->slots) {
        if (const auto slot = weak.lock(); slot && slot->backing == backing) {
          std::scoped_lock lock(slot->mutex);
          occupied += slot->retirement.IsResolved() ? 0U : 1U;
          closing = closing && slot->retirement.OwnerCount() == 0;
        }
      }
      spare = (backing->map_capacity - occupied) * backing->resolution
        * backing->resolution * sizeof(float)
        * (backing->cube ? kCubeLocalShadowFaceCount : 1U);
    }
    result.backings.push_back({
      .texture = std::move(texture),
      .spare_texel_bytes = spare,
      .closing = closing,
    });
  }
  return result;
}

auto ConventionalShadowTargetAllocator::LocalChunkCapacity(
  const std::uint32_t resolution, const bool cube) -> std::uint32_t
{
  // Append bounded chunks instead of replacing a multi-gigabyte array when
  // one more light becomes relevant. Existing chunks keep their allocations.
  constexpr std::uint64_t kTargetChunkBytes = 64ULL * 1024ULL * 1024ULL;
  const auto bytes_per_light = static_cast<std::uint64_t>(resolution)
    * resolution * sizeof(float) * (cube ? kCubeLocalShadowFaceCount : 1U);
  if (bytes_per_light == 0U) {
    return 0U;
  }
  return static_cast<std::uint32_t>(
    std::clamp<std::uint64_t>(kTargetChunkBytes / bytes_per_light, 1U, 64U));
}

} // namespace oxygen::vortex::shadows::internal
