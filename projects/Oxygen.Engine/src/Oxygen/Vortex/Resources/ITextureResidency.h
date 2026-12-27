//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Vortex/Resources/ResidentTextures.h>
#include <Oxygen/Vortex/Types/TextureRevision.h>

namespace oxygen::vortex::resources {

//! What a user of textures needs of `TextureResidency`.
class ITextureResidency {
public:
  ITextureResidency() = default;
  virtual ~ITextureResidency() = default;

  OXYGEN_DEFAULT_COPYABLE(ITextureResidency)
  OXYGEN_DEFAULT_MOVABLE(ITextureResidency)

  //! Holds the texture of `key`, and brings it to the GPU when it is not there.
  /*!
   @return Never empty. What it shows can change until the texture is ready:
   read it again when `LatestRevision()` is another one.

   `ResourceKey::kPlaceholder` is white, and `ResourceKey::kError` is the error
   texture. Both are always there.
  */
  [[nodiscard]] virtual auto Hold(const content::ResourceKey& key)
    -> TextureHold = 0;

  //! Another one says that shaders use another index for some texture.
  [[nodiscard]] virtual auto LatestRevision() const noexcept -> TextureRevision
    = 0;
};

} // namespace oxygen::vortex::resources
