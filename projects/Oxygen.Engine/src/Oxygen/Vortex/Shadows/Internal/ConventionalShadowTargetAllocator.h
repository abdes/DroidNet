//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

#include <glm/vec2.hpp>

#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/ByteUnits.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Graphics/Common/Detail/DeferredReclaimer.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Scene/Light/LightCommon.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowProjection.h>
#include <Oxygen/Vortex/Shadows/Internal/SharedShadowMap.h>
#include <Oxygen/Vortex/Shadows/Types/ShadowSharingDiagnostics.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::vortex {

class Renderer;

namespace shadows::internal {

  class ConventionalShadowTargetAllocator {
  public:
    struct DirectionalAllocation {
      std::shared_ptr<graphics::Texture> surface;
      ShaderVisibleIndex surface_srv { kInvalidShaderVisibleIndex };
      glm::uvec2 resolution { 0U, 0U };
      std::uint32_t cascade_count { 0U };
    };

    //! Lets go of maps that nobody draws with now. False when there are none.
    using MakeRoom = std::function<bool()>;

    //! \param make_room Is asked when the memory for shadows is used up.
    OXGN_VRTX_API explicit ConventionalShadowTargetAllocator(
      Renderer& renderer, MakeRoom make_room = {});
    OXGN_VRTX_API ~ConventionalShadowTargetAllocator();

    ConventionalShadowTargetAllocator(const ConventionalShadowTargetAllocator&)
      = delete;
    auto operator=(const ConventionalShadowTargetAllocator&)
      -> ConventionalShadowTargetAllocator& = delete;
    ConventionalShadowTargetAllocator(ConventionalShadowTargetAllocator&&)
      = delete;
    auto operator=(ConventionalShadowTargetAllocator&&)
      -> ConventionalShadowTargetAllocator& = delete;

    OXGN_VRTX_API auto OnFrameStart(
      frame::SequenceNumber sequence, frame::Slot slot) -> void;

    //! The place of a new map, which nobody has drawn yet.
    /*!
     When it comes in the place of another one and is given up, the other one
     can be read again.
    */
    class LocalAcquisition {
    public:
      LocalAcquisition(const LocalAcquisition&) = delete;
      auto operator=(const LocalAcquisition&) -> LocalAcquisition& = delete;
      LocalAcquisition(LocalAcquisition&&) noexcept = default;
      auto operator=(LocalAcquisition&&) -> LocalAcquisition& = delete;
      OXGN_VRTX_API ~LocalAcquisition();

      [[nodiscard]] auto Version() const
        -> const std::shared_ptr<ShadowMapVersion>&
      {
        return owner_->version;
      }
      //! Whether it has the place of the last one, with all that was drawn
      //! there.
      [[nodiscard]] auto IsInPlace() const noexcept -> bool
      {
        return replaced_ != nullptr;
      }
      //! It was drawn, and takes the place of the other one for good.
      OXGN_VRTX_NDAPI auto Commit() noexcept -> std::shared_ptr<ShadowMapOwner>;

    private:
      friend class ConventionalShadowTargetAllocator;
      LocalAcquisition() = default;

      std::shared_ptr<ShadowMapOwner> owner_;
      //! The one in the same place. None when it has a place of its own.
      std::shared_ptr<ShadowMapOwner> replaced_;
    };

    //! Finds a place for a map of a local light.
    /*!
     \param last The map that nobody needs any more when this one is drawn. It
     gives its place, if no command list on its way still reads it. Can be null.
     \throws graphics::AllocationBudgetExceeded if there is no memory.
    */
    [[nodiscard]] OXGN_VRTX_API auto AcquireLocalMap(
      const LocalShadowDepth& depth, std::shared_ptr<ShadowMapOwner> last)
      -> LocalAcquisition;

    //! The same for a still map, which is not worth the memory of others.
    /*!
     \return None when it would leave too little memory for the maps that views
     read.
    */
    OXGN_VRTX_NDAPI auto TryAcquireStillMap(const LocalShadowDepth& depth,
      std::shared_ptr<ShadowMapOwner> last) -> std::optional<LocalAcquisition>;

    //! Whether enough memory is left for the maps that views read, after
    //! something of this size was made.
    OXGN_VRTX_NDAPI auto HasRoomForStillMaps(
      SizeBytes size = SizeBytes { 0U }) const -> bool;

    OXGN_VRTX_API auto RetainDirectionalSurfaces(
      std::span<const LightSelectionIndex> selections) -> void;
    [[nodiscard]] OXGN_VRTX_API auto AcquireDirectionalSurface(ViewId view_id,
      LightSelectionIndex selection_index, std::uint32_t cascade_count,
      scene::ShadowResolutionHint resolution_hint) -> DirectionalAllocation;
    [[nodiscard]] OXGN_VRTX_API static auto LocalChunkCapacity(
      std::uint32_t resolution, bool cube) -> std::uint32_t;
    [[nodiscard]] OXGN_VRTX_API auto InspectLocalSharing() const
      -> ShadowSharingDiagnostics;

  private:
    struct SurfaceAllocation {
      std::shared_ptr<graphics::Texture> surface;
      ShaderVisibleIndex srv { kInvalidShaderVisibleIndex };
      glm::uvec2 resolution { 0U };
      std::uint32_t layers { 0U };
      frame::SequenceNumber last_used { 0U };
    };
    struct ViewAllocations {
      std::unordered_map<LightSelectionIndex, SurfaceAllocation> directional;
      frame::SequenceNumber last_used { 0U };
    };
    auto AcquireSurface(SurfaceAllocation& current, std::uint32_t layers,
      std::uint32_t resolution, bool cube, const char* name,
      std::uint32_t capacity_layers = 0U) -> bool;
    auto Retire(SurfaceAllocation& allocation) -> void;
    auto Retire(ViewAllocations& allocations) -> void;
    auto Touch(ViewId view_id) -> ViewAllocations&;
    Renderer& renderer_;
    MakeRoom make_room_;
    frame::SequenceNumber current_sequence_ { 0U };
    std::unordered_map<ViewId, ViewAllocations> views_;
    //! With as many layers as there is memory for, and `least_layers` at least.
    //! Others let go of their maps for it.
    auto CreateTexture(graphics::TextureDesc desc, std::uint32_t least_layers)
      -> std::shared_ptr<graphics::Texture>;
    //! \throws graphics::AllocationBudgetExceeded if it is not worth its
    //! memory.
    auto CreateStillTexture(const graphics::TextureDesc& desc)
      -> std::shared_ptr<graphics::Texture>;
    auto CreateLocalBacking(const LocalShadowDepth& depth, MapPurpose purpose)
      -> std::shared_ptr<SharedShadowBacking>;
    auto AcquirePhysicalSlot(const LocalShadowDepth& depth, MapPurpose purpose)
      -> std::shared_ptr<ShadowSlotCore>;
    //! A new version in `slot`, or at another place when there is none.
    auto Acquire(const LocalShadowDepth& depth, MapPurpose purpose,
      std::shared_ptr<ShadowSlotCore> slot,
      std::shared_ptr<ShadowMapOwner> last) -> LocalAcquisition;
    auto EnsureSlotView(const ShadowSlotCore& slot) -> void;
    auto PruneLocalChunks() -> void;
    std::shared_ptr<ShadowSlotPool> local_pool_ {
      std::make_shared<ShadowSlotPool>(),
    };
    std::vector<std::shared_ptr<SharedShadowBacking>> local_chunks_;
    struct ObservedBacking {
      std::weak_ptr<SharedShadowBacking> backing;
      std::weak_ptr<graphics::Texture> texture;
    };
    // Weak observation never delays resource or version retirement. Pruned at
    // frame maintenance, so storage follows live/retiring objects, not history.
    std::vector<ObservedBacking> observed_backings_;
    std::vector<std::weak_ptr<ShadowMapVersion>> observed_versions_;
    ShadowSharingDiagnostics decisions_;
    //! In which frame there was no room for a still map. Nobody asks again in
    //! it.
    std::optional<frame::SequenceNumber> still_refused_;
  };

} // namespace shadows::internal
} // namespace oxygen::vortex
