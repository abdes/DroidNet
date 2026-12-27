
#include <cstdint>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include <glm/vec3.hpp>

#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Data/MaterialDomain.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>
#include <Oxygen/Vortex/test/Fixtures/SceneDrawsTest.h>

namespace oxygen::vortex::testing {
namespace {

  //! Whatever is done to a scene, in any order, two views have the draws that
  //! they would have if all of them were made anew.
  class SceneDrawsEditsTest : public SceneDrawsTest,
                              public ::testing::WithParamInterface<unsigned> {
  protected:
    auto SetUp() -> void override
    {
      SceneDrawsTest::SetUp();
      using enum data::MaterialDomain;
      for (const auto domain : { kOpaque, kMasked, kAlphaBlended }) {
        for (const auto two_sided : { false, true }) {
          const auto name = "paint" + std::to_string(paints_.size());
          const auto texture = content::ResourceKey {
            static_cast<std::uint32_t>(paints_.size()) + 1U,
          };
          paints_.push_back(MakeMaterial(name, domain, two_sided, texture));
        }
      }
      for (auto lods = 1U; lods <= 4U; ++lods) {
        geometries_.push_back(MakeGeometry("crate" + std::to_string(lods),
          { Any(paints_), Any(paints_), Any(paints_) }, lods));
      }
    }

    template <typename T> auto Any(const std::vector<T>& of) -> const T&
    {
      return of.at(random_() % of.size());
    }
    auto Chance(const unsigned one_in) -> bool
    {
      return random_() % one_in == 0U;
    }
    auto Somewhere() -> glm::vec3
    {
      constexpr auto kSize = 200U;
      return { static_cast<float>(random_() % kSize),
        static_cast<float>(random_() % kSize), 0.0F };
    }

    auto Edit() -> void
    {
      using enum scene::SceneNodeFlags;
      constexpr auto kKinds = 9U;
      if (crates_.empty() || Chance(4U)) {
        crates_.push_back(AddCrate(Any(geometries_), Somewhere()));
        return;
      }
      auto& crate = crates_.at(random_() % crates_.size());
      auto look = crate.GetRenderable();
      const auto surface = SurfaceOf(
        look.GetGeometry(), static_cast<std::uint32_t>(random_() % 3U));
      auto done = true;
      switch (random_() % kKinds) {
      case 0U:
        crate.GetTransform().SetLocalPosition(Somewhere());
        break;
      case 1U:
        crate.GetTransform().SetLocalScale(
          { Chance(2U) ? -1.0F : 1.0F, 1.0F, 1.0F });
        break;
      case 2U: {
        const auto flag = Any(
          std::vector { kVisible, kCastsShadows, kReceivesShadows, kStatic });
        crate.GetFlags().SetLocalValue(flag, Chance(2U));
        break;
      }
      case 3U:
        done = look.SetMaterialOverride(surface, Any(paints_));
        break;
      case 4U:
        done = look.SetVisibilityOverride(surface, Chance(2U));
        break;
      case 5U:
        done = look.SetCastsShadowsOverride(surface, Chance(2U));
        break;
      case 6U:
        look.SetGeometry(Any(geometries_));
        break;
      case 7U:
        Textures().Show(
          content::ResourceKey {
            static_cast<std::uint32_t>(random_() % paints_.size()) + 1U,
          },
          {
            .index = ShaderVisibleIndex { static_cast<std::uint32_t>(random_())
              % 1000U },
          });
        break;
      default:
        std::swap(crate, crates_.back());
        done = Scene().DestroyNode(crates_.back());
        crates_.pop_back();
        break;
      }
      EXPECT_TRUE(done);
    }

    auto Panes() -> std::vector<Pane>
    {
      auto panes = std::vector {
        Pane { .view = ViewId { 1U }, .camera = Somewhere() },
        Pane { .view = ViewId { 2U }, .camera = Somewhere() },
      };
      if (Chance(4U)) {
        panes.pop_back();
      }
      return panes;
    }

    // The same in each run.
    // NOLINTNEXTLINE(bugprone-random-generator-seed)
    std::mt19937 random_ { GetParam() };
    std::vector<Material> paints_;
    std::vector<Geometry> geometries_;
    std::vector<scene::SceneNode> crates_;
  };

  NOLINT_TEST_P(SceneDrawsEditsTest, DrawsAreThoseThatTheSceneHasNow)
  {
    constexpr auto kFrames = 80U;
    constexpr auto kMostEdits = 6U;
    for (auto i = 0U; i < kFrames && !HasFailure(); ++i) {
      SCOPED_TRACE(i);
      StartFrame();
      // Not at all, once, or again after it was edited in the same frame.
      for (auto drawn = random_() % 3U; drawn > 0U; --drawn) {
        for (auto edits = random_() % kMostEdits; edits > 0U; --edits) {
          Edit();
        }
        Gfx().SetFailSubmission(Chance(10U));
        Draw(Panes());
        Gfx().SetFailSubmission(false);
      }
    }
  }

  INSTANTIATE_TEST_SUITE_P(
    Seeds, SceneDrawsEditsTest, ::testing::Range(0U, 16U));

} // namespace
} // namespace oxygen::vortex::testing
