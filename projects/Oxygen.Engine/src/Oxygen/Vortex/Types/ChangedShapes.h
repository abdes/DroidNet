//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include <glm/vec4.hpp>

#include <Oxygen/Base/NamedType.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>

namespace oxygen::vortex {

//! What casts the shadow of a shape.
struct ShadowCaster {
  glm::vec4 sphere { 0.0F }; //!< Around all of it, in the world.
  //! Whether it has ever moved. If not, it is a still caster.
  bool has_moved { false };

  auto operator==(const ShadowCaster&) const -> bool = default;
};

//! A shape that is new, different or gone.
struct ChangedShape {
  ShapeIndex index {};
  //! None when it cast no shadow before, or was not there.
  std::optional<ShadowCaster> caster_before;
  //! None when it casts no shadow any more, or is gone.
  std::optional<ShadowCaster> caster_now;
};

//! How many changes there were from the start.
using ChangeCount = NamedType<std::uint64_t, struct ChangeCountTag, Comparable,
  Printable, DefaultInitialized>;

//! What changed of the shapes of one scene, in one frame.
/*!
 Whoever reads it remembers `Count`, and asks with `Since` for what came after
 that. So nobody has to know when others read it.
*/
class ChangedShapes {
public:
  auto Add(const ChangedShape& shape) -> void { shapes_.push_back(shape); }

  //! Begins the list of another frame.
  /*!
   \return The list of the last one.
  */
  auto StartAnew() -> std::vector<ChangedShape>
  {
    before_ = Count();
    return std::exchange(shapes_, {});
  }

  [[nodiscard]] auto All() const noexcept -> std::span<const ChangedShape>
  {
    return shapes_;
  }

  //! Who has read all of them remembers this.
  [[nodiscard]] auto Count() const noexcept -> ChangeCount
  {
    return ChangeCount { before_.get() + shapes_.size() };
  }

  //! Those that came after `seen`. None when some of them were in the list of
  //! another frame, which is gone.
  [[nodiscard]] auto Since(const ChangeCount seen) const noexcept
    -> std::optional<std::span<const ChangedShape>>
  {
    if (seen < before_) {
      return std::nullopt;
    }
    return All().subspan(static_cast<std::size_t>(seen.get() - before_.get()));
  }

private:
  ChangeCount before_; //!< Of the frames before this one.
  std::vector<ChangedShape> shapes_;
};

} // namespace oxygen::vortex
