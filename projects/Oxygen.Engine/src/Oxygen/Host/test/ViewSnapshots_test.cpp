//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Host/HostViews.h>
#include <Oxygen/Host/Internal/ISnapshotSource.h>
#include <Oxygen/Host/Internal/ViewSnapshots.h>
#include <Oxygen/Host/test/PublisherTest.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/CompositionView.h>
#include <Oxygen/Vortex/ShaderDebugMode.h>

namespace oxygen::host::testing {
namespace {

  using vortex::CompositionView;

  constexpr auto kHarbour = ViewId { 7U };
  constexpr auto kMap = ViewId { 8U };
  constexpr auto kFrame = frame::SequenceNumber { 571U };

  //! Asks for images of two views, of which the harbour is the main one.
  class ViewSnapshotsTest : public PublisherTest {
  protected:
    ViewSnapshotsTest()
    {
      auto harbour = MakeView(kHarbour);
      harbour.name = "Harbour";
      harbour.view_state_handle = CompositionView::ViewStateHandle { 3U };
      harbour.with_atmosphere = true;
      harbour.produced_aux_outputs.emplace_back();
      auto map = MakeView(kMap);
      map.name = "Map";
      views_ = { .views = { map, harbour }, .main = kHarbour };
    }

    auto Snapshots() -> ViewSnapshots& { return snapshots_; }
    auto Views() -> HostViews& { return views_; }

  private:
    ViewSnapshots snapshots_ {
      observer_ptr { &Publisher() },
      GraphicsBackend(),
    };
    HostViews views_;
  };

  //! Another mode is drawn as one more view of the same scene, and not shown.
  NOLINT_TEST_F(ViewSnapshotsTest, AModeIsOneMoreOffscreenView)
  {
    const auto snapshot = Snapshots().Take({ .mode = "roughness" });

    Snapshots().AddViews(Views(), kFrame);

    ASSERT_EQ(Views().views.size(), 2U);
    ASSERT_EQ(Views().offscreen.size(), 1U);
    const auto& copy = Views().offscreen.front();
    EXPECT_EQ(copy.render_settings.shader_debug_mode,
      vortex::ShaderDebugMode::kRoughness);
    EXPECT_TRUE(copy.with_atmosphere);
    EXPECT_EQ(snapshot->view, "Harbour");
    EXPECT_EQ(snapshot->frame, kFrame);
    EXPECT_FALSE(snapshot->done.Triggered());
  }

  //! The copy is exposed as the view is, and touches nothing of it: it has an
  //! identity and a history of its own, and gives none of its outputs.
  NOLINT_TEST_F(ViewSnapshotsTest, TheCopyLeavesTheViewAlone)
  {
    const auto snapshot = Snapshots().Take({ .mode = "unlit" });

    Snapshots().AddViews(Views(), kFrame);

    ASSERT_EQ(Views().offscreen.size(), 1U);
    const auto& copy = Views().offscreen.front();
    EXPECT_NE(copy.id, kHarbour);
    EXPECT_NE(copy.view_state_handle, CompositionView::kInvalidViewStateHandle);
    EXPECT_NE(copy.view_state_handle, CompositionView::ViewStateHandle { 3U });
    EXPECT_EQ(copy.exposure_source_view_id, kHarbour);
    EXPECT_TRUE(copy.produced_aux_outputs.empty());
  }

  //! A view without a history has no exposure to give.
  NOLINT_TEST_F(ViewSnapshotsTest, AViewWithoutHistoryGivesNoExposure)
  {
    const auto snapshot = Snapshots().Take({ .view = "Map", .mode = "unlit" });

    Snapshots().AddViews(Views(), kFrame);

    ASSERT_EQ(Views().offscreen.size(), 1U);
    EXPECT_EQ(
      Views().offscreen.front().exposure_source_view_id, kInvalidViewId);
    EXPECT_EQ(snapshot->view, "Map");
  }

  //! What is shown is drawn already.
  NOLINT_TEST_F(ViewSnapshotsTest, TheShownImageNeedsNoOtherView)
  {
    const auto snapshot = Snapshots().Take({});

    Snapshots().AddViews(Views(), kFrame);

    EXPECT_TRUE(Views().offscreen.empty());
    EXPECT_EQ(snapshot->view, "Harbour");
  }

  //! A frame draws one more view at most; the other images come from the frames
  //! that follow.
  NOLINT_TEST_F(ViewSnapshotsTest, AFrameDrawsOneMoreViewAtMost)
  {
    const auto first = Snapshots().Take({ .mode = "unlit" });
    const auto second = Snapshots().Take({ .mode = "roughness" });
    auto next_views = Views();

    Snapshots().AddViews(Views(), kFrame);
    EXPECT_EQ(Views().offscreen.size(), 1U);

    const auto next_frame = kFrame + frame::Count { 1U };
    Snapshots().AddViews(next_views, next_frame);
    EXPECT_EQ(next_views.offscreen.size(), 1U);
    EXPECT_EQ(first->frame, kFrame);
    EXPECT_EQ(second->frame, next_frame);
  }

  //! Without an image, the answer says why, and nobody waits for ever.
  NOLINT_TEST_F(ViewSnapshotsTest, WhatCannotBeDoneFails)
  {
    const auto no_such_view = Snapshots().Take({ .view = "Mirror" });
    Snapshots().AddViews(Views(), kFrame);
    EXPECT_TRUE(no_such_view->done.Triggered());
    EXPECT_FALSE(no_such_view->failure.empty());

    const auto no_scene = Snapshots().Take({});
    auto nothing = HostViews {};
    Snapshots().AddViews(nothing, kFrame);
    EXPECT_TRUE(no_scene->done.Triggered());
    EXPECT_FALSE(no_scene->failure.empty());

    const auto not_drawn = Snapshots().Take({});
    Snapshots().AddViews(Views(), kFrame);
    Snapshots().Collect();
    EXPECT_TRUE(not_drawn->done.Triggered());
    EXPECT_FALSE(not_drawn->failure.empty());

    const auto too_late = Snapshots().Take({});
    Snapshots().Shutdown();
    EXPECT_TRUE(too_late->done.Triggered());
    EXPECT_FALSE(too_late->failure.empty());
  }

} // namespace
} // namespace oxygen::host::testing
