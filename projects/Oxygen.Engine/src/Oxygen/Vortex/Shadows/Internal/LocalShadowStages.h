//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Vortex/ScenePrep/ShapeRows.h>
#include <Oxygen/Vortex/Shadows/Internal/LightReach.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowMaps.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowProjection.h>
#include <Oxygen/Vortex/Shadows/Types/FrameShadowInputs.h>
#include <Oxygen/Vortex/Shadows/Types/LocalShadowSettings.h>
#include <Oxygen/Vortex/Types/ChangedShapes.h>
#include <Oxygen/Vortex/Types/LocalLight.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::vortex::shadows {
class ShadowSidesPass;
} // namespace oxygen::vortex::shadows

//! The stages that keep the shadow maps of local lights right, in this order.
/*!
 A stage reads what it gets as a constant, writes what it gets to write or
 returns it, and keeps nothing for itself.
*/
namespace oxygen::vortex::shadows::internal {

class ConventionalShadowTargetAllocator;

//! What changed of the shadow of a local light.
struct ShadowChange {
  //! Whether nothing in its maps is right any more: the light itself is another
  //! one, or nobody knows what changed.
  bool everything { false };
  ShadowSides by_still_casters;
  ShadowSides by_moving_casters;
};

//! At the `LocalLightIndex`.
using ShadowChanges = std::vector<ShadowChange>;

//! Brings what is kept of the local lights up to date.
/*!
 \return The change of each light. It is `everything` where maps have other
 depths now, and else nothing.
*/
OXGN_VRTX_NDAPI auto UpdateShadowedLocalLights(
  const LocalLights& lights, ShadowedLocalLights& kept) -> ShadowChanges;

//! Adds the sides on which a changed shape was before, or is now.
/*!
 \param changed None when nobody knows what changed.
*/
OXGN_VRTX_API auto FindTouchedShadows(
  std::optional<std::span<const ChangedShape>> changed,
  const ShadowedLocalLights& shadowed, ShadowChanges& changes) -> void;

//! Makes room for all lights, forgets those without a shadow, and says which
//! sides of the maps are outdated.
OXGN_VRTX_API auto MarkOutdatedLocalShadows(const ShadowChanges& changes,
  const ShadowedLocalLights& shadowed, ViewLocalShadows& view) -> void;

//! Says which maps do not suit the view any more: those of the lights near a
//! shape that it shows at another LOD.
OXGN_VRTX_API auto FollowLods(std::span<const std::uint8_t> lods,
  std::span<const sceneprep::ShapeOnCpu> shapes, const LightReach& reach,
  ViewLocalShadows& view) -> void;

//! A view that is prepared now, and what it keeps.
struct ChoosingView {
  observer_ptr<const ResolvedView> camera;
  observer_ptr<ViewLocalShadows> kept;
};

//! What `ChooseMaps` reads.
struct MapChoice {
  observer_ptr<const ShadowedLocalLights> shadowed;
  std::span<const sceneprep::ShapeOnCpu> shapes;
  //! All views of the scene, also those that are not prepared now.
  std::span<const observer_ptr<const ViewLocalShadows>> all_views;
  frame::SequenceNumber frame;
  LocalShadowSettings settings;
};

//! Chooses the map that each view reads of each local light.
/*!
 A view shares the map of another one when both want the same resolution, and
 show the shapes near the light at the same LODs. A map in which each shadow is
 at its place, and only finer or coarser than it should be, can wait for its
 turn.

 \param sides_left How many sides may still be drawn in this frame only for
 another resolution or LOD.
*/
OXGN_VRTX_API auto ChooseMaps(const MapChoice& choice,
  std::span<const ChoosingView> views, std::uint32_t& sides_left) -> void;

//! What was drawn for one view.
struct DrawnLocalShadows {
  std::uint32_t point_maps { 0U };
  std::uint32_t spot_maps { 0U };
  std::uint32_t caster_count { 0U };
  //! Sides of maps that the view reads.
  std::uint32_t side_count { 0U };
  //! Of these, those that were copied, and got only the moving casters.
  std::uint32_t copied_side_count { 0U };
  //! Sides of still maps.
  std::uint32_t still_side_count { 0U };
};

//! Draws the outdated sides of the maps that the view reads, all in one job.
/*!
 \throws std::runtime_error if the job was not submitted. Then they are all
 still outdated.
*/
OXGN_VRTX_NDAPI auto DrawOutdatedMaps(const PreparedViewShadowInput& input,
  const ShadowedLocalLights& shadowed, ViewLocalShadows& view,
  ConventionalShadowTargetAllocator& allocator, ShadowSidesPass& sides_pass,
  bool has_still_maps) -> DrawnLocalShadows;

} // namespace oxygen::vortex::shadows::internal
