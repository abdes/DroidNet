//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <memory>
#include <string>
#include <string_view>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Host/Internal/PngEncoder.h>
#include <Oxygen/OxCo/Event.h>

namespace oxygen::host {

//! The mode that takes a view's own image, as it is shown.
inline constexpr std::string_view kShownMode = "shown";

//! A view to take an image of, and how to render it.
struct SnapshotRequest {
  //! The view's name; empty for the main view.
  std::string view;
  //! `kShownMode`, or the name of a view mode the scene is rendered in once
  //! more, through the same camera and in the same frame.
  std::string mode { kShownMode };
};

//! The outcome of a snapshot, valid once `done` is triggered.
struct Snapshot {
  co::Event done;
  //! Why there is no image; empty when there is one.
  std::string failure;
  RgbaImage image;
  //! The name of the view and the frame the image shows.
  std::string view;
  frame::SequenceNumber frame { 0U };
};

//! Takes images of views.
class ISnapshotSource {
public:
  ISnapshotSource() = default;
  virtual ~ISnapshotSource() = default;

  OXYGEN_MAKE_NON_COPYABLE(ISnapshotSource)
  OXYGEN_MAKE_NON_MOVABLE(ISnapshotSource)

  //! Asks for an image. The caller waits for `Snapshot::done`, for which the
  //! source may be gone already.
  [[nodiscard]] virtual auto Take(SnapshotRequest request)
    -> std::shared_ptr<Snapshot> = 0;
};

} // namespace oxygen::host
