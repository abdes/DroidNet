
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/ScenePrep/DrawBins.h>
#include <Oxygen/Vortex/Types/DrawIndex.h>
#include <Oxygen/Vortex/Types/DrawRun.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen {
class Graphics;
} // namespace oxygen

namespace oxygen::vortex::sceneprep {

class DrawRows;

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

  //! \param transparent From far to near.
  OXGN_VRTX_API auto Put(std::vector<DrawIndex> transparent) -> void;

  //! From far to near.
  [[nodiscard]] auto Transparent() const noexcept -> std::span<const DrawIndex>
  {
    return transparent_;
  }
  [[nodiscard]] auto OnGpu() const noexcept -> const DrawListBuffer&
  {
    return on_gpu_;
  }

  //! The transparent draws, cut wherever the next one needs another pipeline,
  //! as the GPU has them now.
  OXGN_VRTX_NDAPI auto Runs(const DrawRows& rows) const -> std::vector<DrawRun>;
  //! Of all transparent draws.
  OXGN_VRTX_NDAPI auto TriangleCount(const DrawRows& rows) const
    -> std::uint64_t;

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
