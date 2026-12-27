//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Vortex/Shadows/Internal/LightReach.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowProjection.h>
#include <Oxygen/Vortex/Shadows/Internal/SharedShadowMap.h>
#include <Oxygen/Vortex/Shadows/Types/Generated.ShadowContracts.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/Types/LocalLight.h>

//! What is kept of the shadow maps of local lights, for a scene and its views.
/*!
 It is data, and decides nothing. The stages in `LocalShadowStages.h` write it.
*/
namespace oxygen::vortex::shadows::internal {

//! The local lights of a scene, as their shadows are made from them.
struct ShadowedLocalLights {
  LocalLightsRevision seen; //!< Of all lights, when this was made.
  std::vector<LocalLight> lights; //!< At the `LocalLightIndex`.
  //! At the `LocalLightIndex`: another number each time that the shadow of the
  //! light is another one, or is read in another way.
  std::vector<std::uint32_t> changes;
  std::vector<LocalLightIndex> casting; //!< Those with a shadow now.
  LightReach reach; //!< Of these.
};

//! A second map of a local light, with only the casters that never moved.
/*!
 Its sides are copied into the map that views read. A side is only drawn when it
 is needed.
*/
struct StillShadowMap {
  ShadowSides outdated { ~ShadowSides {} };
  std::shared_ptr<ShadowMapOwner> drawn; //!< None as long as nobody needed it.
};

//! A shadow map of a local light. All views that want the same one share it.
struct LocalShadowMap {
  std::uint32_t resolution { 0U };
  //! How it is drawn. None when the light is another one since then.
  std::optional<LocalShadowDepth> depth;
  //! Sides that do not show how things are now. The first view that needs the
  //! map then draws them. The bits of sides that a spot does not have mean
  //! nothing.
  ShadowSides outdated { ~ShadowSides {} };
  //! Of these, those that a moving caster changed. It will do so again, so it
  //! is worth to have them in the still map.
  ShadowSides crossed;
  //! What was drawn last. None before the first time.
  std::shared_ptr<ShadowMapOwner> drawn;
  StillShadowMap still;
};

//! What a view keeps of the shadow of a local light.
struct ViewLocalShadow {
  //! None when it has no shadow, or a shadow too small to see. It stays when
  //! the light does not reach into the picture.
  std::shared_ptr<LocalShadowMap> map;
  //! Whether the map has all shapes at the LODs that the view shows, once it is
  //! not outdated.
  bool suits { false };
  //! Since when another resolution or LOD fits better.
  std::optional<frame::SequenceNumber> waiting_since;
  float strength { 0.0F };
  //! As shaders and tools read it, for example `kShadowCoverageComplete`.
  std::uint32_t coverage { kShadowCoverageNoRequest };
};

//! What a view keeps of the shadows of all local lights of its scene.
struct ViewLocalShadows {
  std::vector<ViewLocalShadow> lights; //!< At the `LocalLightIndex`.
  std::vector<std::uint8_t> lods; //!< That it showed last, at the `ShapeIndex`.
};

} // namespace oxygen::vortex::shadows::internal
