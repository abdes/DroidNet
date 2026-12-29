//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <glm/vec4.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/PakFormat_geometry.h>
#include <Oxygen/Data/ProceduralMeshes.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Internal/Highlights.h>
#include <Oxygen/Vortex/Types/ViewOutline.h>

namespace oxygen::vortex::testing {
namespace {

  using internal::CollectHighlights;
  using internal::HighlightedNode;
  using internal::Highlights;
  using ::testing::IsEmpty;
  using ::testing::SizeIs;

  constexpr auto kRed = Vec3 { 1.0F, 0.0F, 0.0F };
  constexpr auto kGreen = Vec3 { 0.0F, 1.0F, 0.0F };

  class HighlightsTest : public ::testing::Test {
  protected:
    HighlightsTest()
    {
      auto lods = std::vector<std::shared_ptr<data::Mesh>> {
        data::GenerateMesh("Cube/part", {}),
      };
      auto desc = data::pak::geometry::GeometryAssetDesc {};
      desc.lod_count = 1U;
      geometry_ = std::make_shared<const data::GeometryAsset>(
        data::AssetKey {}, desc, std::move(lods));
    }

    auto AddPart(const std::string& name) -> scene::SceneNode
    {
      auto node = scene_->CreateNode(name);
      node.GetRenderable().SetGeometry(geometry_);
      return node;
    }
    auto AddPartBelow(scene::SceneNode& parent, const std::string& name)
      -> scene::SceneNode
    {
      auto node = scene_->CreateChildNode(parent, name);
      if (!node) {
        ADD_FAILURE() << "there is no node " << name;
        return {};
      }
      node->GetRenderable().SetGeometry(geometry_);
      return *node;
    }

    [[nodiscard]] auto Collect(
      const observer_ptr<const ViewOutline> of_view = {}) const -> Highlights
    {
      return CollectHighlights(*scene_, of_view);
    }

    //! The color of a node in one of the lists. None when it is not there.
    static auto ColorIn(const Highlights& highlights,
      const std::vector<HighlightedNode>& list, const scene::SceneNode& node)
      -> std::optional<glm::vec4>
    {
      auto found = std::optional<glm::vec4> {};
      for (const auto& each : list) {
        if (each.node == node.GetHandle()) {
          EXPECT_FALSE(found.has_value()) << "it is in the list twice";
          found = highlights.styles.at(each.style).color;
        }
      }
      return found;
    }

    // NOLINTNEXTLINE(*-non-private-member-variables-in-classes)
    std::shared_ptr<scene::Scene> scene_
      = std::make_shared<scene::Scene>("Lighthouse");

  private:
    std::shared_ptr<const data::GeometryAsset> geometry_;
  };

  //! One line goes around a tower with all below it. Its flag has a color of
  //! its own, and what is on the flag belongs to the flag.
  NOLINT_TEST_F(HighlightsTest, ANodeBelongsToTheNearestAboveIt)
  {
    auto tower = AddPart("tower");
    auto roof = AddPartBelow(tower, "roof");
    auto flag = AddPartBelow(roof, "flag");
    const auto sign = AddPartBelow(flag, "sign");
    const auto other = AddPart("other");
    ASSERT_TRUE(tower.GetHighlight().SetOutline(kGreen));
    ASSERT_TRUE(flag.GetHighlight().SetOutline(kRed));
    // A silhouette of the flag is no outline of it.
    ASSERT_TRUE(roof.GetHighlight().SetSilhouette(kRed));

    const auto found = Collect();
    const auto green = glm::vec4 { kGreen, 1.0F };
    const auto red = glm::vec4 { kRed, 1.0F };
    EXPECT_EQ(ColorIn(found, found.outlined, tower), green);
    EXPECT_EQ(ColorIn(found, found.outlined, roof), green);
    EXPECT_EQ(ColorIn(found, found.outlined, flag), red);
    EXPECT_EQ(ColorIn(found, found.outlined, sign), red);
    EXPECT_EQ(ColorIn(found, found.outlined, other), std::nullopt);
    EXPECT_THAT(found.silhouetted, SizeIs(3U));
    EXPECT_EQ(ColorIn(found, found.silhouetted, tower), std::nullopt);
  }

  //! Two towers with the same color get one line around both when they touch.
  NOLINT_TEST_F(HighlightsTest, SameLooksAreOneStyle)
  {
    for (const auto* const name : { "one", "two", "three" }) {
      auto tower = AddPart(name);
      ASSERT_TRUE(tower.GetHighlight().SetOutline(kGreen));
    }
    const auto found = Collect();
    EXPECT_THAT(found.outlined, SizeIs(3U));
    EXPECT_THAT(found.styles, SizeIs(1U));
  }

  //! A person marks a tower with a tool, while the game has it outlined too.
  NOLINT_TEST_F(HighlightsTest, TheToolWins)
  {
    auto tower = AddPart("tower");
    const auto roof = AddPartBelow(tower, "roof");
    const auto bot = AddPart("bot");
    ASSERT_TRUE(tower.GetHighlight().SetOutline(kGreen));
    ASSERT_TRUE(tower.GetHighlight().SetSilhouette(kRed));
    const auto of_tool = ViewOutline {
      .nodes = { tower.GetHandle(), bot.GetHandle() },
      .active_nodes = { bot.GetHandle() },
      .color = { 0.0F, 0.0F, 1.0F, 1.0F },
      .active_color = { 1.0F, 1.0F, 1.0F, 1.0F },
    };

    const auto found = Collect(observer_ptr { &of_tool });
    EXPECT_EQ(ColorIn(found, found.outlined, tower),
      (glm::vec4 { 0.0F, 0.0F, 1.0F, 1.0F }));
    EXPECT_EQ(ColorIn(found, found.outlined, bot), glm::vec4 { 1.0F });
    EXPECT_EQ(ColorIn(found, found.outlined, roof), (glm::vec4 { kGreen, 1 }));
    EXPECT_THAT(found.silhouetted, SizeIs(2U)) << "this is no line";
  }

  NOLINT_TEST_F(HighlightsTest, OnlySoManyStylesFitInAPicture)
  {
    constexpr auto kNodes = std::size_t { 300U };
    for (auto i = std::size_t { 0U }; i < kNodes; ++i) {
      auto node = AddPart("bot");
      const auto shade = static_cast<float>(i) / static_cast<float>(kNodes);
      ASSERT_TRUE(node.GetHighlight().SetOutline(Vec3 { shade, 0.0F, 0.0F }));
    }
    const auto found = Collect();
    EXPECT_THAT(found.styles, SizeIs(Highlights::kMaxStyles));
    EXPECT_THAT(found.outlined, SizeIs(Highlights::kMaxStyles));
    EXPECT_EQ(found.left_out, kNodes - Highlights::kMaxStyles);
  }

  NOLINT_TEST_F(HighlightsTest, AnOrdinarySceneHasNone)
  {
    AddPart("tower");
    const auto found = Collect();
    EXPECT_TRUE(found.IsEmpty());
    EXPECT_THAT(found.styles, IsEmpty());
  }

} // namespace
} // namespace oxygen::vortex::testing
