
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Nexus/IndexPool.h>
#include <Oxygen/Scene/Types/SurfaceEffect.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/Types/DrawIndex.h>
#include <Oxygen/Vortex/Types/EffectIndex.h>
#include <Oxygen/Vortex/Types/Generated.DrawContracts.h>
#include <Oxygen/Vortex/Types/PassMask.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>
#include <Oxygen/Vortex/Upload/PersistentStructuredBuffer.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen {
class Graphics;
} // namespace oxygen

namespace oxygen::vortex::sceneprep {

using DrawHandle = nexus::IndexPool<DrawIndex>::Handle;
using EffectHandle = nexus::IndexPool<EffectIndex>::Handle;

//! What a draw draws.
struct DrawPart {
  ShapeIndex shape { kInvalidShapeIndex };
  data::LodIndex lod;
  data::SubmeshIndex submesh;
  data::MeshViewIndex view;

  auto operator==(const DrawPart&) const -> bool = default;
};

//! In how many steps the shadow of something that dissolves gets lighter: one
//! for each texel of the pattern in a shadow map.
inline constexpr auto kShadowSteps = 9U;

//! How many texels of the pattern are left at this opacity. The shadow only
//! changes when this does.
OXGN_VRTX_NDAPI auto ShadowStepOf(float opacity) -> std::uint32_t;

//! The little of a `DrawRow` that somebody reads on the CPU.
struct DrawOnCpu {
  DrawPart part;
  PassMask passes;
  std::uint32_t vertex_count { 0U }; //!< With indices, how many of them.
  scene::SurfaceEffect effect;
  std::optional<EffectHandle>
    effect_row; //!< Only when the effect does something.
};

//! The rows of the draws of one scene, for all views.
/*!
 A row is on the CPU only until the GPU has it.

 A draw with an effect also has an `EffectRow`. It is apart, so that an effect
 can change in each frame and nothing else is written.
*/
class DrawRows {
public:
  using Buffer = upload::PersistentStructuredBuffer<DrawRow, DrawIndex>;
  using EffectBuffer
    = upload::PersistentStructuredBuffer<EffectRow, EffectIndex>;

  OXGN_VRTX_API explicit DrawRows(observer_ptr<Graphics> gfx);
  OXGN_VRTX_API ~DrawRows();

  OXYGEN_MAKE_NON_COPYABLE(DrawRows)
  OXYGEN_MAKE_NON_MOVABLE(DrawRows)

  //! Once in each frame, when the GPU is done with the last one of this slot.
  OXGN_VRTX_API auto OnFrameStart(frame::Slot slot) -> void;

  //! Gives a draw a row, which it keeps until `Release`.
  /*!
   \param row Without its `effect_index`, which is set here.
  */
  OXGN_VRTX_NDAPI auto Add(const DrawPart& part, const DrawRow& row,
    const scene::SurfaceEffect& effect = {}) -> DrawHandle;
  //! The draw looks different from now on.
  OXGN_VRTX_API auto Write(DrawIndex draw, const DrawRow& row,
    const scene::SurfaceEffect& effect = {}) -> void;
  //! Gives a draw another effect, without writing its row.
  /*!
   \return False when this cannot be done, since its row has to change too: one
   of the two effects does nothing, or only one of them dissolves.
  */
  OXGN_VRTX_NDAPI auto ChangeEffect(
    DrawIndex draw, const scene::SurfaceEffect& effect) -> bool;
  //! Another draw can have the index when no frame uses it any more.
  OXGN_VRTX_API auto Release(DrawHandle draw) -> void;

  [[nodiscard]] auto At(const DrawIndex draw) const -> const DrawOnCpu&
  {
    return on_cpu_.at(draw.get());
  }

  [[nodiscard]] auto OnGpu() const noexcept -> const Buffer& { return on_gpu_; }
  //! Has no SRV as long as no draw ever had an effect.
  [[nodiscard]] auto EffectsOnGpu() const noexcept -> const EffectBuffer&
  {
    return effects_on_gpu_;
  }

  //! Adds batches with the rows that the GPU does not have yet, if any.
  /*!
   \return False when there is no memory for them.
  */
  OXGN_VRTX_NDAPI auto AddBatches(
    RowWritePass& row_write_pass, std::vector<RowBatch>& batches) -> bool;
  //! The GPU has all rows now.
  OXGN_VRTX_API auto OnSent() -> void;

  [[nodiscard]] auto UnsentCount() const noexcept -> std::size_t
  {
    return unsent_.size();
  }
  //! What `AddBatches` sends.
  [[nodiscard]] auto UnsentBytes() const noexcept -> std::uint64_t
  {
    return (unsent_.size() * sizeof(DrawRow))
      + (unsent_effects_.size() * sizeof(EffectRow));
  }
  //! Draws that got a row, and those that gave it back, from the start.
  OXGN_VRTX_NDAPI auto AddedCount() const noexcept -> std::uint64_t;
  OXGN_VRTX_NDAPI auto ReleasedCount() const noexcept -> std::uint64_t;
  //! Rows that there are, whether in use or not.
  [[nodiscard]] auto RowCount() const noexcept -> std::size_t
  {
    return on_cpu_.size();
  }

private:
  //! Gives the draw a row for its effect, or takes it, and fills it.
  auto PutEffect(DrawOnCpu& draw, const scene::SurfaceEffect& effect)
    -> EffectIndex;
  auto ReleaseEffect(DrawOnCpu& draw) -> void;

  nexus::IndexPool<DrawIndex> indices_;
  nexus::IndexPool<EffectIndex> effect_indices_;
  std::vector<DrawOnCpu> on_cpu_; //!< At the `DrawIndex`.
  std::unordered_map<DrawIndex, DrawRow> unsent_;
  std::unordered_map<EffectIndex, EffectRow> unsent_effects_;
  Buffer on_gpu_;
  EffectBuffer effects_on_gpu_;
};

} // namespace oxygen::vortex::sceneprep
