//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowProjection.h>
#include <Oxygen/Vortex/Shadows/Internal/SharedShadowMap.h>
#include <Oxygen/Vortex/Shadows/Types/FrameShadowInputs.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::vortex {

class Renderer;

namespace shadows {
  //! How one map that views read is brought up to date.
  struct ShadowMapWork {
    //! A version that nobody has written yet. What the last version had on its
    //! other sides is still in the place of the map.
    std::shared_ptr<internal::ShadowMapVersion> map;
    internal::ShadowSides outdated; //!< All others stay as they are.
    //! The map with only the still casters. None when nothing is copied.
    std::shared_ptr<internal::ShadowMapVersion> still_map;
    //! Of the outdated sides, those that are copied from there and then get the
    //! moving casters. The others are cleared, and get all casters.
    internal::ShadowSides copied;
    //! Of the copied sides, those that have to be drawn there first. When there
    //! is one, nobody has written that version yet either.
    internal::ShadowSides still_outdated;
  };

  //! Draws the shadow maps of local lights: all outdated sides, in one job.
  /*!
   The CPU gives the same few commands for each texture and pipeline, however
   many local lights there are. The GPU finds which caster can be seen on which
   side, and draws each such pair into the layer of its side.
  */
  class ShadowSidesPass {
  public:
    //! Pairs that one round has room for. More are done in several rounds.
    static constexpr std::uint32_t kDefaultRoundPairs = 1U << 20U;

    struct Result {
      //! Draws in which the GPU looks for casters.
      std::uint32_t caster_count { 0U };
      //! How often the GPU finds pairs and draws them.
      std::uint32_t round_count { 0U };
    };

    OXGN_VRTX_API explicit ShadowSidesPass(
      Renderer& renderer, std::uint32_t round_pairs = kDefaultRoundPairs);
    OXGN_VRTX_API ~ShadowSidesPass();

    OXYGEN_MAKE_NON_COPYABLE(ShadowSidesPass)
    OXYGEN_MAKE_NON_MOVABLE(ShadowSidesPass)

    OXGN_VRTX_API auto OnFrameStart(
      frame::SequenceNumber sequence, frame::Slot slot) -> void;

    //! Does all of `work` with the casters of the view's scene, in one command
    //! list that it submits.
    /*!
     \param view The scene, and the published draws that the casters are in.
     \param work Each map once.
     \return What was submitted; empty when it was not, and then none of the
     new versions can be read.
     \throws internal::ShadowUseUnavailable if a map cannot be written now.
    */
    [[nodiscard]] OXGN_VRTX_API auto Record(const PreparedViewShadowInput& view,
      std::span<const ShadowMapWork> work) -> std::optional<Result>;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
  };

} // namespace shadows
} // namespace oxygen::vortex
