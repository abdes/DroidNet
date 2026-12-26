
#include <cstdint>
#include <memory>
#include <random>
#include <set>
#include <unordered_map>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/ScenePrep/DrawBins.h>
#include <Oxygen/Vortex/Types/DrawIndex.h>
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
