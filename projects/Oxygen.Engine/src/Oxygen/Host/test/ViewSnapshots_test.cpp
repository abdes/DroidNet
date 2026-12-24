//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <optional>

#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Host/ViewSnapshots.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/CompositionView.h>
#include <Oxygen/Vortex/Diagnostics/ViewModeCatalog.h>
#include <Oxygen/Vortex/Types/ViewRenderStatus.h>

namespace {

using oxygen::kInvalidViewId;
using oxygen::View;
using oxygen::ViewId;
using oxygen::host::MakeSnapshotView;
using oxygen::vortex::CompositionView;

constexpr auto kSourceId = ViewId { 7U };
constexpr auto kSnapshotId = ViewId { 8U };

auto MakeSource() -> CompositionView
{
  auto view = CompositionView::ForScene(kSourceId, View {}, {});
  view.view_state_handle = CompositionView::ViewStateHandle { 3U };
  view.with_atmosphere = true;
  view.produced_aux_outputs.emplace_back();
  return view;
}

//! The copy renders in the mode asked for, and looks at the same scene.
NOLINT_TEST(SnapshotView, RendersTheSourceInTheMode)
{
  const auto* const mode = oxygen::vortex::FindViewModeInfo("world-normals");
  ASSERT_NE(mode, nullptr);

  const auto view = MakeSnapshotView(MakeSource(), kSnapshotId, *mode);

  EXPECT_EQ(view.id, kSnapshotId);
  EXPECT_EQ(view.render_settings.shader_debug_mode, mode->shader_debug_mode);
  EXPECT_EQ(view.render_settings.render_mode, mode->render_mode);
  EXPECT_TRUE(view.with_atmosphere);
}

//! The copy leaves the source alone: it has a state of its own, borrows the
//! source's exposure and produces none of its outputs.
NOLINT_TEST(SnapshotView, LeavesTheSourceAlone)
{
  const auto* const mode = oxygen::vortex::FindViewModeInfo("unlit");
  ASSERT_NE(mode, nullptr);

  const auto view = MakeSnapshotView(MakeSource(), kSnapshotId, *mode);

  EXPECT_NE(view.view_state_handle, CompositionView::kInvalidViewStateHandle);
  EXPECT_NE(view.view_state_handle, MakeSource().view_state_handle);
  EXPECT_EQ(view.exposure_source_view_id, kSourceId);
  EXPECT_TRUE(view.produced_aux_outputs.empty());
}

//! A source without history has no exposure to borrow.
NOLINT_TEST(SnapshotView, BorrowsNoExposureFromAStatelessView)
{
  const auto* const mode = oxygen::vortex::FindViewModeInfo("unlit");
  ASSERT_NE(mode, nullptr);
  auto source = MakeSource();
  source.view_state_handle = CompositionView::kInvalidViewStateHandle;

  const auto view = MakeSnapshotView(source, kSnapshotId, *mode);

  EXPECT_EQ(view.view_state_handle, CompositionView::kInvalidViewStateHandle);
  EXPECT_EQ(view.exposure_source_view_id, kInvalidViewId);
}

//! Only an image that was drawn in the frame asked for counts as its image.
NOLINT_TEST(SnapshotImage, BelongsToItsFrameOnly)
{
  using oxygen::frame::SequenceNumber;
  using oxygen::host::ShowsFrame;
  using oxygen::vortex::ViewRenderState;
  constexpr auto kFrame = SequenceNumber { 5U };
  const auto drawn_in = [](const SequenceNumber frame) -> auto {
    return oxygen::vortex::ViewRenderStatus {
      .frame_sequence = frame,
      .state = ViewRenderState::kSubmitted,
    };
  };
  auto failed = drawn_in(kFrame);
  failed.state = ViewRenderState::kFailed;

  EXPECT_TRUE(ShowsFrame(drawn_in(kFrame), kFrame));
  EXPECT_FALSE(ShowsFrame(drawn_in(SequenceNumber { 4U }), kFrame));
  EXPECT_FALSE(ShowsFrame(failed, kFrame));
  EXPECT_FALSE(ShowsFrame(std::nullopt, kFrame));
}

} // namespace
