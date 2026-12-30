
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <ranges>
#include <unordered_map>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Scene/Types/SurfaceEffect.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/ScenePrep/DrawRows.h>
#include <Oxygen/Vortex/Types/DrawIndex.h>
#include <Oxygen/Vortex/Types/EffectIndex.h>
#include <Oxygen/Vortex/Types/Generated.DrawContracts.h>
#include <Oxygen/Vortex/Upload/PersistentStructuredBuffer.h>

namespace oxygen::vortex::sceneprep {

namespace {

  //! Adds a batch with these rows, if there are any. False without memory.
  template <typename Row, typename Index>
  auto AddBatch(const std::unordered_map<Index, Row>& unsent,
    upload::PersistentStructuredBuffer<Row, Index>& target,
    RowWritePass& row_write_pass, std::vector<RowBatch>& batches) -> bool
  {
    if (unsent.empty()) {
      return true;
    }
    auto indices
      = unsent | std::views::keys | std::ranges::to<std::vector<Index>>();
    std::ranges::sort(indices);
    const auto batch = row_write_pass.MakeBatch(target, indices,
      [&unsent](const Index index) -> Row { return unsent.at(index); });
    if (!batch) {
      return false;
    }
    batches.push_back(*batch);
    return true;
  }

} // namespace

/*!
 A texel is left when the opacity is above its threshold. The thresholds are in
 the middle of the steps.
*/
auto ShadowStepOf(const float opacity) -> std::uint32_t
{
  const auto steps = std::ceil((opacity * kShadowSteps) - 0.5F);
  return static_cast<std::uint32_t>(
    std::clamp(steps, 0.0F, static_cast<float>(kShadowSteps)));
}

DrawRows::DrawRows(const observer_ptr<Graphics> gfx)
  : on_gpu_(gfx, "ScenePrep.DrawRows")
  , effects_on_gpu_(gfx, "ScenePrep.EffectRows")
{
}

DrawRows::~DrawRows() = default;

auto DrawRows::OnFrameStart(const frame::Slot slot) -> void
{
  indices_.OnBeginFrame(slot);
  effect_indices_.OnBeginFrame(slot);
}

auto DrawRows::Add(const DrawPart& part, const DrawRow& row,
  const scene::SurfaceEffect& effect) -> DrawHandle
{
  const auto handle = indices_.Allocate();
  if (on_cpu_.size() < indices_.IndexCount()) {
    on_cpu_.resize(indices_.IndexCount());
  }
  on_cpu_.at(handle.index.get()).part = part;
  Write(handle.index, row, effect);
  return handle;
}

auto DrawRows::Write(const DrawIndex draw, const DrawRow& row,
  const scene::SurfaceEffect& effect) -> void
{
  auto& on_cpu = on_cpu_.at(draw.get());
  on_cpu.passes = row.passes;
  on_cpu.vertex_count
    = row.index_count != 0U ? row.index_count : row.vertex_count;
  auto with_effect = row;
  with_effect.effect_index = PutEffect(on_cpu, effect);
  unsent_.insert_or_assign(draw, with_effect);
}

auto DrawRows::ChangeEffect(
  const DrawIndex draw, const scene::SurfaceEffect& effect) -> bool
{
  auto& on_cpu = on_cpu_.at(draw.get());
  if (effect.IsNeutral() || !on_cpu.effect_row
    || effect.Dissolves() != on_cpu.effect.Dissolves()) {
    return effect == on_cpu.effect;
  }
  PutEffect(on_cpu, effect);
  return true;
}

auto DrawRows::PutEffect(DrawOnCpu& draw, const scene::SurfaceEffect& effect)
  -> EffectIndex
{
  const auto is_same = effect == draw.effect;
  draw.effect = effect;
  if (effect.IsNeutral()) {
    ReleaseEffect(draw);
    return kNoEffect;
  }
  if (!draw.effect_row) {
    draw.effect_row = effect_indices_.Allocate();
  } else if (is_same) {
    return draw.effect_row->index;
  }
  unsent_effects_.insert_or_assign(draw.effect_row->index,
    EffectRow {
      .tint = effect.tint,
      .opacity = effect.opacity,
      .glow = effect.glow,
    });
  return draw.effect_row->index;
}

auto DrawRows::ReleaseEffect(DrawOnCpu& draw) -> void
{
  if (!draw.effect_row) {
    return;
  }
  const auto released = effect_indices_.Release(*draw.effect_row);
  CHECK_F(released, "the effect at row {} is gone already",
    draw.effect_row->index.get());
  unsent_effects_.erase(draw.effect_row->index);
  draw.effect_row.reset();
}

auto DrawRows::Release(const DrawHandle draw) -> void
{
  const auto released = indices_.Release(draw);
  CHECK_F(released, "the draw at row {} is gone already", draw.index.get());
  ReleaseEffect(on_cpu_.at(draw.index.get()));
  on_cpu_.at(draw.index.get()) = {};
  unsent_.erase(draw.index);
}

auto DrawRows::AddBatches(
  RowWritePass& row_write_pass, std::vector<RowBatch>& batches) -> bool
{
  return AddBatch(unsent_, on_gpu_, row_write_pass, batches)
    && AddBatch(unsent_effects_, effects_on_gpu_, row_write_pass, batches);
}

auto DrawRows::OnSent() -> void
{
  unsent_.clear();
  unsent_effects_.clear();
}

auto DrawRows::AddedCount() const noexcept -> std::uint64_t
{
  return indices_.GetTelemetrySnapshot().allocate_calls;
}

auto DrawRows::ReleasedCount() const noexcept -> std::uint64_t
{
  return indices_.GetTelemetrySnapshot().release_calls;
}

} // namespace oxygen::vortex::sceneprep
