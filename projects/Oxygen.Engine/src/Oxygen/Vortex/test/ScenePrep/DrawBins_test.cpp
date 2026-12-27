
#include <algorithm>
#include <cstdint>
#include <memory>
#include <random>
#include <set>
#include <unordered_map>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/ScenePrep/DrawBins.h>
#include <Oxygen/Vortex/Types/DrawIndex.h>
#include <Oxygen/Vortex/Types/DrawRun.h>
#include <Oxygen/Vortex/Types/PassMask.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>

namespace oxygen::vortex::sceneprep::testing {
namespace {

  constexpr auto kBinCount = static_cast<unsigned>(DrawBin::kCount);

  NOLINT_TEST(DrawBinTest, EachPipelineHasABinOfItsOwn)
  {
    using enum PassMaskBit;
    EXPECT_EQ(BinOf(PassMask { kOpaque, kShadowCaster }), DrawBin::kSolid);
    EXPECT_EQ(
      BinOf(PassMask { kOpaque, kReverseWinding }), DrawBin::kSolidMirrored);
    EXPECT_EQ(
      BinOf(PassMask { kOpaque, kDoubleSided }), DrawBin::kSolidTwoSided);
    EXPECT_EQ(BinOf(PassMask { kOpaque, kDoubleSided, kReverseWinding }),
      DrawBin::kSolidTwoSidedMirrored);
    EXPECT_EQ(BinOf(PassMask { kMasked, kShadowCaster }), DrawBin::kHoles);
    EXPECT_EQ(
      BinOf(PassMask { kMasked, kReverseWinding }), DrawBin::kHolesMirrored);
    EXPECT_EQ(
      BinOf(PassMask { kMasked, kDoubleSided }), DrawBin::kHolesTwoSided);
    EXPECT_EQ(BinOf(PassMask { kMasked, kDoubleSided, kReverseWinding }),
      DrawBin::kHolesTwoSidedMirrored);
    EXPECT_EQ(BinOf(PassMask { kTransparent, kDoubleSided, kReverseWinding }),
      DrawBin::kTransparent);
  }

  NOLINT_TEST(DrawBinTest, StateOfABinLeadsBackToIt)
  {
    for (auto i = 0U; i < static_cast<unsigned>(DrawBin::kTransparent); ++i) {
      const auto bin = static_cast<DrawBin>(i);
      EXPECT_EQ(BinOf(StateOf(bin)), bin);
      EXPECT_EQ(PipelineStateOf(StateOf(bin)), StateOf(bin));
    }
  }

  //! A pass sets a pipeline for each run, and holes hide less than the rest.
  NOLINT_TEST(DrawBinsTest, EachPipelineHasOneRunAndHolesComeLast)
  {
    const auto gfx = std::make_shared<vortex::testing::FakeGraphics>();
    auto bins = DrawBins { observer_ptr { gfx.get() } };
    EXPECT_TRUE(bins.Runs().empty());

    // Two draws for each pipeline, as they come.
    auto draw = 0U;
    for (auto round = 0U; round < 2U; ++round) {
      for (auto bin = kBinCount; bin > 0U; --bin) {
        bins.Add(DrawIndex { draw++ }, static_cast<DrawBin>(bin - 1U));
      }
    }
    const auto runs = bins.Runs();
    ASSERT_EQ(runs.size(), 8U);
    auto states = std::set<std::uint32_t> {};
    for (const auto& run : runs) {
      EXPECT_EQ(run.first, 0U);
      EXPECT_EQ(run.count, 2U);
      EXPECT_TRUE(states.insert(run.state.get()).second);
    }
    EXPECT_TRUE(
      std::ranges::is_sorted(runs, {}, [](const DrawRun& run) -> bool {
        return run.state.IsSet(PassMaskBit::kMasked);
      }));
  }

  //! Draws come, go and need another pipeline. Each is in its bin once.
  NOLINT_TEST(DrawBinsTest, BinsHaveNoGapsAfterRandomEdits)
  {
    constexpr auto kSeeds = 16U;
    constexpr auto kEdits = 4000U;
    constexpr auto kDraws = 500U;
    const auto gfx = std::make_shared<vortex::testing::FakeGraphics>();
    for (auto seed = 0U; seed < kSeeds; ++seed) {
      SCOPED_TRACE(seed);
      // The same in each run.
      // NOLINTNEXTLINE(bugprone-random-generator-seed)
      auto random = std::mt19937 { seed };
      auto bins = DrawBins { observer_ptr { gfx.get() } };
      auto expected = std::unordered_map<DrawIndex, DrawBin> {};
      for (auto i = 0U; i < kEdits; ++i) {
        const auto draw
          = DrawIndex { static_cast<std::uint32_t>(random() % kDraws) };
        bins.Remove(draw);
        expected.erase(draw);
        if (random() % 3U != 0U) {
          const auto bin = static_cast<DrawBin>(random() % kBinCount);
          bins.Add(draw, bin);
          expected.emplace(draw, bin);
        }
      }

      auto found = std::set<DrawIndex> {};
      for (auto i = 0U; i < kBinCount; ++i) {
        const auto bin = static_cast<DrawBin>(i);
        for (const auto draw : bins.Draws(bin)) {
          EXPECT_TRUE(found.insert(draw).second);
          EXPECT_EQ(expected.at(draw), bin);
        }
      }
      EXPECT_EQ(found.size(), expected.size());
    }
  }

} // namespace
} // namespace oxygen::vortex::sceneprep::testing
