
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/ScenePrep/DrawBins.h>
#include <Oxygen/Vortex/Types/DrawIndex.h>
#include <Oxygen/Vortex/Types/DrawRun.h>
#include <Oxygen/Vortex/Types/PassMask.h>

namespace oxygen::vortex::sceneprep {

namespace {

  // The bits of a bin.
  constexpr auto kMirrored = 1U;
  constexpr auto kTwoSided = 2U;
  constexpr auto kHoles = 4U;
  static_assert(static_cast<unsigned>(DrawBin::kHolesTwoSidedMirrored)
    == (kMirrored | kTwoSided | kHoles));

} // namespace

auto BinOf(const PassMask passes) -> DrawBin
{
  if (passes.IsSet(PassMaskBit::kTransparent)) {
    return DrawBin::kTransparent;
  }
  const auto bin = (passes.IsSet(PassMaskBit::kReverseWinding) ? kMirrored : 0U)
    | (passes.IsSet(PassMaskBit::kDoubleSided) ? kTwoSided : 0U)
    | (passes.IsSet(PassMaskBit::kMasked) ? kHoles : 0U);
  return static_cast<DrawBin>(bin);
}

auto StateOf(const DrawBin bin) -> PassMask
{
  CHECK_F(bin < DrawBin::kTransparent, "the draws of a bin need one pipeline");
  const auto bits = static_cast<unsigned>(bin);
  auto state = PassMask {};
  if ((bits & kMirrored) != 0U) {
    state.Set(PassMaskBit::kReverseWinding);
  }
  if ((bits & kTwoSided) != 0U) {
    state.Set(PassMaskBit::kDoubleSided);
  }
  if ((bits & kHoles) != 0U) {
    state.Set(PassMaskBit::kMasked);
  }
  return state;
}

DrawBins::DrawBins(const observer_ptr<Graphics> gfx)
{
  constexpr auto kNames = std::array<std::string_view, 8U> {
    "Solid",
    "SolidMirrored",
    "SolidTwoSided",
    "SolidTwoSidedMirrored",
    "Holes",
    "HolesMirrored",
    "HolesTwoSided",
    "HolesTwoSidedMirrored",
  };
  static_assert(
    kNames.size() == static_cast<std::size_t>(DrawBin::kTransparent));
  for (auto i = std::size_t { 0U }; i < kNames.size(); ++i) {
    bins_[static_cast<DrawBin>(i)].on_gpu = std::make_unique<DrawListBuffer>(
      gfx, "ScenePrep.DrawBin." + std::string { kNames.at(i) });
  }
}

DrawBins::~DrawBins() = default;

auto DrawBins::Add(const DrawIndex draw, const DrawBin bin) -> void
{
  const auto index = std::size_t { draw.get() };
  if (index >= places_.size()) {
    places_.resize(index + 1U);
  }
  auto& place = places_.at(index);
  CHECK_F(place.slot == PlaceInBin::kNoSlot, "draw {} is in a bin already",
    draw.get());
  auto& [draws, unsent, _] = bins_[bin];
  place = {
    .bin = bin,
    .slot = DrawSlot { static_cast<std::uint32_t>(draws.size()) },
  };
  draws.push_back(draw);
  unsent.push_back(place.slot);
}

auto DrawBins::Remove(const DrawIndex draw) -> void
{
  const auto index = std::size_t { draw.get() };
  if (index >= places_.size()
    || places_.at(index).slot == PlaceInBin::kNoSlot) {
    return;
  }
  const auto place = places_.at(index);
  auto& [draws, unsent, _] = bins_[place.bin];
  const auto last = draws.back();
  draws.at(place.slot.get()) = last;
  places_.at(last.get()).slot = place.slot;
  unsent.push_back(place.slot);
  draws.pop_back();
  places_.at(index) = {};
}

auto DrawBins::Runs() const -> std::vector<DrawRun>
{
  auto runs = std::vector<DrawRun> {};
  for (auto i = 0U; i < static_cast<unsigned>(DrawBin::kTransparent); ++i) {
    const auto bin = static_cast<DrawBin>(i);
    if (const auto draws = Draws(bin); !draws.empty()) {
      runs.push_back({
        .list = OnGpu(bin)->GetSrv(),
        .count = static_cast<std::uint32_t>(draws.size()),
        .state = StateOf(bin),
      });
    }
  }
  return runs;
}

auto DrawBins::AddBatches(
  RowWritePass& row_write_pass, std::vector<RowBatch>& batches) -> bool
{
  for (auto& [draws, unsent, on_gpu] : bins_) {
    std::ranges::sort(unsent);
    const auto repeated = std::ranges::unique(unsent);
    unsent.erase(repeated.begin(), repeated.end());
    std::erase_if(unsent, [&draws](const DrawSlot slot) -> bool {
      return slot.get() >= draws.size();
    });
    if (on_gpu == nullptr || unsent.empty()) {
      continue;
    }
    const auto batch = row_write_pass.MakeBatch(
      *on_gpu, unsent, [&draws](const DrawSlot slot) -> DrawIndex {
        return draws.at(slot.get());
      });
    if (!batch) {
      return false;
    }
    batches.push_back(*batch);
  }
  return true;
}

auto DrawBins::UnsentCount() const -> std::size_t
{
  auto count = std::size_t { 0U };
  for (const auto& bin : bins_) {
    count += bin.on_gpu != nullptr ? bin.unsent.size() : 0U;
  }
  return count;
}

auto DrawBins::GetSize() const -> std::uint64_t
{
  auto size = std::uint64_t { 0U };
  for (const auto& bin : bins_) {
    size += bin.on_gpu != nullptr ? bin.on_gpu->GetSize() : 0U;
  }
  return size;
}

auto DrawBins::OnSent() -> void
{
  for (auto& bin : bins_) {
    bin.unsent.clear();
  }
}

} // namespace oxygen::vortex::sceneprep
