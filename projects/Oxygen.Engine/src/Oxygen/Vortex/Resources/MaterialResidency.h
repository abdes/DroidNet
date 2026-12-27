//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//
#pragma once

#include <cstddef>
#include <memory>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Vortex/RendererTag.h>
#include <Oxygen/Vortex/Resources/ResidencyStats.h>
#include <Oxygen/Vortex/Resources/ResidentMaterials.h>
#include <Oxygen/Vortex/ScenePrep/Handles.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen {
class Graphics;
} // namespace oxygen

namespace oxygen::vortex::sceneprep {
struct MaterialRef;
} // namespace oxygen::vortex::sceneprep

namespace oxygen::vortex {
class RowWritePass;
} // namespace oxygen::vortex

namespace oxygen::content {
class IAssetLoader;
} // namespace oxygen::content

namespace oxygen::vortex::resources {

class ITextureResidency;

//! Keeps materials on the GPU, once for all views and scenes.
/*!
 It is the only writer of `ResidentMaterials`.

 ### What is one material

 Two assets are one material here when all that shaders read of them is exactly
 the same: each value, and each texture. They then have the same handle, and
 draws of both can go together.

 ### Its textures

 A material holds its textures. While one is on its way, the material shows
 nothing that would be wrong: a picture is white, and a normal, metalness,
 roughness, occlusion and emission are not sampled. A texture that shaders
 cannot read there shows the error texture.

 ### How long it stays

 A material leaves the GPU when nobody needs any asset that uses it. An asset is
 needed as long as the asset loader has it, or somebody holds it. The loader
 never has what a script or a program has made, so there only the second part
 counts.
*/
class MaterialResidency {
public:
  struct Limits {
    std::size_t max_eviction_visits_per_frame { 64U };
  };

  OXGN_VRTX_API MaterialResidency(observer_ptr<Graphics> gfx,
    observer_ptr<RowWritePass> row_write_pass,
    observer_ptr<ITextureResidency> textures,
    observer_ptr<content::IAssetLoader> asset_loader);

  OXGN_VRTX_API MaterialResidency(observer_ptr<Graphics> gfx,
    observer_ptr<RowWritePass> row_write_pass,
    observer_ptr<ITextureResidency> textures,
    observer_ptr<content::IAssetLoader> asset_loader, Limits limits);

  OXYGEN_MAKE_NON_COPYABLE(MaterialResidency)
  OXYGEN_MAKE_NON_MOVABLE(MaterialResidency)

  OXGN_VRTX_API ~MaterialResidency();

  //! Once in each frame, after the textures, and before anybody asks for a
  //! material.
  /*!
   Takes away what nobody needs any more, and has the materials show the
   textures that have arrived.
  */
  OXGN_VRTX_API auto OnFrameStart(RendererTag tag, frame::Slot slot) -> void;

  //! The handle of a material. None for one with impossible values.
  OXGN_VRTX_API auto GetOrAllocate(const sceneprep::MaterialRef& material)
    -> sceneprep::MaterialHandle;

  //! Sends the materials that changed since the last time, and no others.
  /*!
   \return False when they could not be sent. The GPU then has all materials as
   before, and the next call sends the same ones again.
  */
  OXGN_VRTX_NDAPI auto SendChanges() -> bool;

  OXGN_VRTX_NDAPI auto Materials() const noexcept -> const ResidentMaterials&;

  //! Where shaders find the rows of `ResidentMaterials::ShadingConstants`. It
  //! can become another one with `SendChanges`, and is invalid before the
  //! first.
  OXGN_VRTX_NDAPI auto GetMaterialShadingSrvIndex() const noexcept
    -> ShaderVisibleIndex;

  //! The same for the rows of `ResidentMaterials::GridConstants`.
  OXGN_VRTX_NDAPI auto GetProceduralGridMaterialsSrvIndex() const noexcept
    -> ShaderVisibleIndex;

  //! One with impossible values counts as failed from then on.
  OXGN_VRTX_NDAPI auto GetStats() const -> ResidencyStats;

private:
  class Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace oxygen::vortex::resources
