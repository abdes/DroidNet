
#pragma once

#include <cstdint>
#include <optional>

#include <glm/vec3.hpp>

#include <Oxygen/Vortex/Types/PassMask.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::data {
class MaterialAsset;
class MeshView;
} // namespace oxygen::data

namespace oxygen::vortex::resources {

//! What a shape says about the passes of its parts.
struct DrawTraits {
  bool casts_shadows { true };
  bool receives_shadows { true };
  //! Whether its place turns it into its mirror image.
  bool mirrored { false };
  bool is_static { false };
  //! Whether pixels of it are left out, whatever its material says.
  bool dissolves { false };
};

//! The passes that draw a part with this material, and the state that its
//! pipeline needs. Null is an opaque one.
OXGN_VRTX_NDAPI auto PassesOf(
  const data::MaterialAsset* material, const DrawTraits& traits) -> PassMask;

//! The `DrawPrimitiveFlagBits` of a part.
OXGN_VRTX_NDAPI auto PrimitiveFlagsOf(const DrawTraits& traits)
  -> std::uint32_t;

struct DrawBox {
  glm::vec3 center { 0.0F };
  glm::vec3 extent { 0.0F }; //!< Half of its size.
};

//! The box of a part, relative to its shape. None when it has no usable one.
OXGN_VRTX_NDAPI auto FindBox(const data::MeshView& view)
  -> std::optional<DrawBox>;

} // namespace oxygen::vortex::resources
