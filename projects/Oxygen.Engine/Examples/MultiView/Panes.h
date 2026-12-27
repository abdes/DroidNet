//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <string_view>

#include <glm/ext/vector_float2.hpp>

#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Platform/Window.h>

namespace oxygen::examples::multiview {

using ImageSize = platform::window::ExtentT;

//! All of an image or a window of this size.
[[nodiscard]] auto AreaOf(const ImageSize& size) -> ViewPort;

//! A view that fills this part of the window.
[[nodiscard]] auto MakeView(const ViewPort& viewport) -> View;

//! Panes of the same size in an area, row by row.
/*!
 There is a gap between them, and room for a title over each.
*/
class PaneGrid {
public:
  struct Shape {
    std::size_t columns { 1U };
    std::size_t rows { 1U };
  };

  PaneGrid(const ViewPort& area, const Shape& shape);

  [[nodiscard]] auto At(std::size_t pane) const -> ViewPort;

private:
  ViewPort area_;
  std::size_t columns_;
  glm::vec2 size_;
};

//! Draws a frame around a view, with its title in a bar on top.
auto DrawFrame(const ViewPort& view, std::string_view title) -> void;

//! Writes on a dark ground around a place in the window.
/*!
 \param within Nothing is written outside of it.
*/
auto DrawLabel(const ViewPort& within, const glm::vec2& middle,
  std::string_view text) -> void;

} // namespace oxygen::examples::multiview
