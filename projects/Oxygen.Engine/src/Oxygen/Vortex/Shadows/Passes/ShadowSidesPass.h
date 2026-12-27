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
#include <Oxygen/Vortex/Shadows/Types/FrameShadowInputs.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::vortex {

class Renderer;

namespace shadows {
  namespace internal {
    struct ShadowMapVersion;
  } // namespace internal

  //! Draws the shadow maps of local lights: all their sides, in one job.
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
      std::uint32_t side_count { 0U };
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

    //! Draws all sides of `maps` with all casters of the view's scene, in one
    //! command list that it submits.
    /*!
     \param view The scene, and the published draws that the casters are in.
     \param maps Versions that nobody has written yet, each once.
     \return What was submitted; empty when it was not, and then none of the
     maps can be read.
     \throws internal::ShadowUseUnavailable if a map cannot be written now.
    */
    [[nodiscard]] OXGN_VRTX_API auto Record(const PreparedViewShadowInput& view,
      std::span<const std::shared_ptr<internal::ShadowMapVersion>> maps)
      -> std::optional<Result>;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
  };

} // namespace shadows
} // namespace oxygen::vortex
