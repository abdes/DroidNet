//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <unordered_map>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Vortex/Types/TextureRevision.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::graphics {
class Texture;
} // namespace oxygen::graphics

namespace oxygen::vortex::resources {

//! What the GPU has of one texture that somebody asked for.
struct ResidentTexture {
  enum class State : std::uint8_t {
    kComing, //!< It is loaded or sent. Shaders see white.
    kReady,
    kFailed, //!< It could not be loaded or sent.
    kGone, //!< It left the GPU, and comes back when somebody asks for it.
  };

  //! What shaders use for it now. Always valid, and of the shape in `type`.
  ShaderVisibleIndex index { kInvalidShaderVisibleIndex };
  TextureRevision revision;
  State state { State::kComing };
  //! 2D until the texture is loaded.
  TextureType type { TextureType::kTexture2D };
  //! Only when it is ready.
  std::shared_ptr<const graphics::Texture> texture;
  //! Illuminance in lux that a float cube delivers on an upward-facing surface
  //! (see `MeasureCubeIlluminance`).
  std::optional<float> cube_illuminance;
};

//! Keeps a texture on the GPU, and shows what it is now.
/*!
 Whoever uses a texture holds it as long. While somebody does, a texture that is
 ready stays the same, under the same index.
*/
using TextureHold = std::shared_ptr<const ResidentTexture>;

//! What the GPU has of all textures.
/*!
 Everybody can read it. `TextureResidency` is the only one that changes it, and
 gives it to others as a constant.
*/
class ResidentTextures {
public:
  //! None when nobody ever asked for `key`.
  OXGN_VRTX_NDAPI auto Find(const content::ResourceKey& key) const noexcept
    -> observer_ptr<const ResidentTexture>;

  //! None when nobody ever asked for `key`.
  [[nodiscard]] auto Hold(const content::ResourceKey& key) const noexcept
    -> TextureHold;

  OXGN_VRTX_NDAPI auto IsHeld(const content::ResourceKey& key) const noexcept
    -> bool;

  //! The highest number so far: another one says that some index has changed.
  [[nodiscard]] auto LatestRevision() const noexcept -> TextureRevision
  {
    return latest_revision_;
  }

  //! Of what is behind `index`. An index that is used again for another texture
  //! never gets a number that it had. None for an index of somebody else.
  OXGN_VRTX_NDAPI auto RevisionOf(ShaderVisibleIndex index) const noexcept
    -> TextureRevision;

  //! Makes a place for `key`, which has none. It stays there.
  auto Add(const content::ResourceKey& key, ResidentTexture texture)
    -> ResidentTexture&;

  //! Says that another texture is behind `index` from now on.
  auto RenewIndex(ShaderVisibleIndex index) -> void;

  //! Lets shaders use `index` for `texture`.
  auto SetIndex(ResidentTexture& texture, ShaderVisibleIndex index) noexcept
    -> void;

private:
  auto NextRevision() noexcept -> TextureRevision;

  std::unordered_map<content::ResourceKey, std::shared_ptr<ResidentTexture>>
    textures_;
  std::unordered_map<ShaderVisibleIndex, TextureRevision> index_revisions_;
  TextureRevision latest_revision_;
};

} // namespace oxygen::vortex::resources
