//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <memory>
#include <optional>
#include <vector>

#include <Oxygen/Config/RendererConfig.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Graphics/Common/Types/QueueRole.h>
#include <Oxygen/Host/test/PublisherTest.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Renderer.h>

namespace oxygen::host::testing {
namespace {

  constexpr auto kHarbour = ViewId { 7U };
  constexpr auto kMap = ViewId { 8U };

  //! Publishes views to a renderer that draws none of them.
  class ViewPublisherTest : public PublisherTest {
  protected:
    void SetUp() override
    {
      auto config = RendererConfig {};
      config.upload_queue_key
        = GraphicsBackend()->QueueKeyFor(graphics::QueueRole::kGraphics).get();
      ASSERT_TRUE(Engine().RegisterModule(
        std::make_unique<vortex::Renderer>(GraphicsBackend(), config)));
    }
  };

  NOLINT_TEST_F(ViewPublisherTest, AViewHasAnImageOfItsSize)
  {
    Publisher().Publish(
      Frame(), { .views = { MakeView(kHarbour, 320.0F, 200.0F) } });

    const auto image = Publisher().GetViewImage(kHarbour);
    ASSERT_NE(image, nullptr);
    EXPECT_EQ(image->GetDescriptor().width, 320U);
    EXPECT_EQ(image->GetDescriptor().height, 200U);
  }

  //! A view keeps its textures from frame to frame, until it has another size.
  NOLINT_TEST_F(ViewPublisherTest, TheImageStaysWhileTheSizeDoes)
  {
    Publisher().Publish(Frame(), { .views = { MakeView(kHarbour) } });
    const auto first = Publisher().GetViewImage(kHarbour);

    Publisher().Publish(Frame(), { .views = { MakeView(kHarbour) } });
    EXPECT_EQ(Publisher().GetViewImage(kHarbour), first);

    Publisher().Publish(
      Frame(), { .views = { MakeView(kHarbour, 640.0F, 400.0F) } });
    const auto larger = Publisher().GetViewImage(kHarbour);
    ASSERT_NE(larger, nullptr);
    EXPECT_EQ(larger->GetDescriptor().width, 640U);
  }

  //! A view that is no longer given is given up, whoever has chosen its id.
  NOLINT_TEST_F(ViewPublisherTest, AViewThatIsMissingIsGivenUp)
  {
    const auto named = Publisher().GetOrCreateViewId("Mirror");
    Publisher().Publish(
      Frame(), { .views = { MakeView(kHarbour), MakeView(named) } });
    ASSERT_NE(Publisher().GetViewImage(kHarbour), nullptr);
    ASSERT_NE(Publisher().GetViewImage(named), nullptr);

    Publisher().Publish(Frame(), {});

    EXPECT_EQ(Publisher().GetViewImage(kHarbour), nullptr);
    EXPECT_EQ(Publisher().GetViewImage(named), nullptr);
  }

  //! A view that only pauses is as it was when it comes back.
  NOLINT_TEST_F(ViewPublisherTest, AViewCanBeKept)
  {
    Publisher().SetRetainInactiveViewPredicate(
      [](const ViewId id) -> bool { return id == kHarbour; });
    Publisher().Publish(
      Frame(), { .views = { MakeView(kHarbour), MakeView(kMap) } });
    const auto image = Publisher().GetViewImage(kHarbour);
    ASSERT_NE(image, nullptr);

    Publisher().Publish(Frame(), {});
    EXPECT_EQ(Publisher().GetViewImage(kMap), nullptr);
    Publisher().Publish(Frame(), { .views = { MakeView(kHarbour) } });

    EXPECT_EQ(Publisher().GetViewImage(kHarbour), image);
  }

  //! The main view is found by its identity, wherever it is in the list.
  NOLINT_TEST_F(ViewPublisherTest, TheMainViewIsTheOneThatIsNamed)
  {
    auto main_views = std::vector<ViewId> {};
    Publisher().SetMainViewReadyHandler(
      [&](const ViewId id, const scene::SceneNode& /*camera*/,
        const ViewPort& /*viewport*/) -> void { main_views.push_back(id); });

    Publisher().Publish(Frame(),
      { .views = { MakeView(kMap), MakeView(kHarbour) }, .main = kHarbour });
    EXPECT_EQ(main_views, std::vector { kHarbour });

    Publisher().Publish(Frame(), { .views = { MakeView(kMap) } });
    EXPECT_EQ(main_views, std::vector { kHarbour });
  }

  //! Who has a place in the window can tell where it is in the picture.
  NOLINT_TEST_F(ViewPublisherTest, TheFrameKnowsWhereTheMainPictureIs)
  {
    auto harbour = MakeView(kHarbour);
    harbour.view.viewport.top_left_x = 40.0F;
    Publisher().Publish(
      Frame(), { .views = { MakeView(kMap), harbour }, .main = kHarbour });
    const auto& picture = Frame().GetMainPicture();
    ASSERT_TRUE(picture.has_value());
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
    EXPECT_EQ(picture->place, harbour.view.viewport);

    Publisher().Publish(Frame(), { .views = { MakeView(kMap) } });
    EXPECT_FALSE(Frame().GetMainPicture().has_value());
  }

  //! A view that is not shown is drawn like the others.
  NOLINT_TEST_F(ViewPublisherTest, AnOffscreenViewHasAnImage)
  {
    Publisher().Publish(Frame(), { .offscreen = { MakeView(kMap) } });

    EXPECT_NE(Publisher().GetViewImage(kMap), nullptr);
  }

  NOLINT_TEST_F(ViewPublisherTest, ANameHasOneId)
  {
    const auto main = Publisher().GetOrCreateViewId("Main");

    EXPECT_EQ(Publisher().GetOrCreateViewId("Main"), main);
    EXPECT_NE(Publisher().GetOrCreateViewId("Map"), main);
  }

} // namespace
} // namespace oxygen::host::testing
