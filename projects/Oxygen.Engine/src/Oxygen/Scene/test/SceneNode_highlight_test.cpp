//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <limits>
#include <optional>

#include "./SceneNode_test.h"
#include "./SceneTest.h"

#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/HighlightComponent.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Testing/GTest.h>

using oxygen::Vec3;
using oxygen::scene::EditError;
using oxygen::scene::HighlightComponent;
using oxygen::scene::HighlightSettings;
using oxygen::scene::SceneNode;
using oxygen::scene::testing::Present;
using oxygen::scene::testing::SceneNodeTestBase;

namespace {

constexpr auto kRed = Vec3 { 1.0F, 0.0F, 0.0F };
constexpr auto kGreen = Vec3 { 0.0F, 1.0F, 0.0F };

class SceneNodeHighlightTest : public SceneNodeTestBase {
protected:
  static auto HasOne(const SceneNode& node) -> bool
  {
    return Present(node.GetImpl()).get().HasComponent<HighlightComponent>();
  }
};

//! A tower is pointed at, and a giant walks behind it. The two do not disturb
//! each other, and a node that has neither carries nothing.
NOLINT_TEST_F(SceneNodeHighlightTest, OutlineAndSilhouetteComeAndGo)
{
  auto node = scene_->CreateNode("Tower");
  auto highlight = node.GetHighlight();
  EXPECT_FALSE(highlight.GetSettings().has_value());

  EXPECT_TRUE(highlight.SetOutline(kGreen));
  EXPECT_TRUE(highlight.SetSilhouette(kRed));
  EXPECT_EQ(highlight.GetSettings(),
    (HighlightSettings { .outline = kGreen, .silhouette = kRed }));

  EXPECT_TRUE(highlight.SetOutline(std::nullopt));
  EXPECT_EQ(
    highlight.GetSettings(), (HighlightSettings { .silhouette = kRed }));

  EXPECT_TRUE(highlight.SetSilhouette(std::nullopt));
  EXPECT_FALSE(HasOne(node));
  EXPECT_TRUE(highlight.SetSilhouette(std::nullopt)) << "it has none already";
}

NOLINT_TEST_F(SceneNodeHighlightTest, AColorOutOfItsRangeIsRefused)
{
  auto node = scene_->CreateNode("Tower");
  auto highlight = node.GetHighlight();
  ASSERT_TRUE(highlight.SetOutline(kGreen));

  auto why = EditError {};
  EXPECT_FALSE(highlight.SetOutline(Vec3 { 2.0F, 0.0F, 0.0F }, &why));
  EXPECT_EQ(why.field, "outline");
  EXPECT_FALSE(highlight.SetSilhouette(
    Vec3 { std::numeric_limits<float>::quiet_NaN() }, &why));
  EXPECT_EQ(why.field, "silhouette");
  EXPECT_EQ(highlight.GetSettings(), (HighlightSettings { .outline = kGreen }));
}

NOLINT_TEST_F(SceneNodeHighlightTest, ANodeThatIsGoneHasNone)
{
  auto node = scene_->CreateNode("Tower");
  auto stale = node;
  ASSERT_TRUE(scene_->DestroyNode(node));

  EXPECT_FALSE(stale.GetHighlight().SetOutline(kGreen));
  EXPECT_FALSE(stale.GetHighlight().SetOutline(std::nullopt));
}

} // namespace
