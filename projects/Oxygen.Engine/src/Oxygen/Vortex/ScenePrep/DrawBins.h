
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include <Oxygen/Base/EnumIndexedArray.h>
#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/NamedType.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/Types/DrawIndex.h>
#include <Oxygen/Vortex/Types/DrawRun.h>
#include <Oxygen/Vortex/Types/PassMask.h>
#include <Oxygen/Vortex/Upload/PersistentStructuredBuffer.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen {
class Graphics;
} // namespace oxygen

namespace oxygen::vortex::sceneprep {

//! Draws that need the same pipeline.
enum class DrawBin : std::uint8_t {
  kFirst = 0,

  // Those without holes come first, so that they hide what is behind them.
  kSolid = kFirst,
  kSolidMirrored = 1,
  kSolidTwoSided = 2,
  kSolidTwoSidedMirrored = 3,
  kHoles = 4,
  kHolesMirrored = 5,
  kHolesTwoSided = 6,
  kHolesTwoSidedMirrored = 7,
  //! Their order counts, and is another one for each view: see `ViewDraws`.
  kTransparent = 8,

  kCount = 9,
};

OXGN_VRTX_NDAPI auto BinOf(PassMask passes) -> DrawBin;

//! What the pipeline of a bin needs, as from `PipelineStateOf`.
/*!
 \pre Not `kTransparent`, whose draws need different ones.
*/
OXGN_VRTX_NDAPI auto StateOf(DrawBin bin) -> PassMask;

//! A place in a list of draws.
using DrawSlot = NamedType<std::uint32_t, struct DrawSlotTag, Comparable>;

//! A list of draws on the GPU.
using DrawListBuffer = upload::PersistentStructuredBuffer<DrawIndex, DrawSlot>;

//! All draws of a scene that can be seen, by the pipeline that they need.
/*!
 To put a draw in or to take it out writes one or two entries, however many
 there are. A bin has no gaps, and its order says nothing.
*/
class DrawBins {
public:
  OXGN_VRTX_API explicit DrawBins(observer_ptr<Graphics> gfx);
  OXGN_VRTX_API ~DrawBins();

  OXYGEN_MAKE_NON_COPYABLE(DrawBins)
  OXYGEN_MAKE_NON_MOVABLE(DrawBins)

  //! \pre The draw is in no bin.
  OXGN_VRTX_API auto Add(DrawIndex draw, DrawBin bin) -> void;
  //! Does nothing when the draw is in no bin.
  OXGN_VRTX_API auto Remove(DrawIndex draw) -> void;

  [[nodiscard]] auto Draws(const DrawBin bin) const
    -> std::span<const DrawIndex>
  {
    return bins_[bin].draws;
  }

  //! None for `kTransparent`, which only the views have on the GPU.
  [[nodiscard]] auto OnGpu(const DrawBin bin) const
    -> observer_ptr<const DrawListBuffer>
  {
    return observer_ptr<const DrawListBuffer> { bins_[bin].on_gpu.get() };
  }

  //! The bins that have draws, those without holes first, as the GPU has them
  //! now. Without `kTransparent`.
  OXGN_VRTX_NDAPI auto Runs() const -> std::vector<DrawRun>;

  //! Adds a batch for each bin with entries that the GPU does not have yet.
  /*!
   \return False when there is no memory for them.
  */
  OXGN_VRTX_NDAPI auto AddBatches(
    RowWritePass& row_write_pass, std::vector<RowBatch>& batches) -> bool;
  //! The GPU has all entries now.
  OXGN_VRTX_API auto OnSent() -> void;

  //! Entries of the last `AddBatches`.
  OXGN_VRTX_NDAPI auto UnsentCount() const -> std::size_t;
  //! The video memory of all bins, in bytes.
  OXGN_VRTX_NDAPI auto GetSize() const -> std::uint64_t;

private:
  struct Bin {
    std::vector<DrawIndex> draws;
    //! Some more than once, and some behind the end.
    std::vector<DrawSlot> unsent;
    std::unique_ptr<DrawListBuffer> on_gpu;
  };

  //! In no bin when there is no slot.
  struct PlaceInBin {
    static constexpr auto kNoSlot = DrawSlot { ~0U };

    DrawBin bin { DrawBin::kFirst };
    DrawSlot slot { kNoSlot };
  };

  EnumIndexedArray<DrawBin, Bin> bins_;
  std::vector<PlaceInBin> places_; //!< At the index of the draw.
};

} // namespace oxygen::vortex::sceneprep
