
#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include <glm/vec3.hpp>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/ScenePrep/DrawBins.h>
#include <Oxygen/Vortex/Types/DrawIndex.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen {
class Graphics;
} // namespace oxygen

namespace oxygen::vortex::sceneprep {

class SceneDraws;
class ShapeRows;
class ShownLods;

//! What only one view can say of the draws of a scene: the order of those that
//! are transparent.
/*!
 Each is mixed with what is behind it, so they go from far to near. All others
 are in the bins of the scene, where the order says nothing.
*/
class ViewDraws {
public:
  OXGN_VRTX_API explicit ViewDraws(observer_ptr<Graphics> gfx);
  OXGN_VRTX_API ~ViewDraws();

  OXYGEN_MAKE_NON_COPYABLE(ViewDraws)
  OXYGEN_MAKE_NON_MOVABLE(ViewDraws)

  //! Puts the transparent draws in order that the view shows with these LODs.
  OXGN_VRTX_API auto Sort(const SceneDraws& scene, const ShapeRows& shapes,
    const ShownLods& lods, const glm::vec3& camera) -> void;

  //! From far to near.
  [[nodiscard]] auto Transparent() const noexcept -> std::span<const DrawIndex>
  {
    return transparent_;
  }
  [[nodiscard]] auto OnGpu() const noexcept -> const DrawListBuffer&
  {
    return on_gpu_;
  }

  //! Adds a batch with the entries that the GPU does not have yet, if any.
  /*!
   \return False when there is no memory for them.
  */
  OXGN_VRTX_NDAPI auto AddBatches(
    RowWritePass& row_write_pass, std::vector<RowBatch>& batches) -> bool;
  //! The GPU has all entries now.
  OXGN_VRTX_API auto OnSent() -> void;

private:
  std::vector<DrawIndex> transparent_;
  //! The GPU has all entries before this one as they are now.
  std::size_t sent_until_ { 0U };
  DrawListBuffer on_gpu_;
};

} // namespace oxygen::vortex::sceneprep
