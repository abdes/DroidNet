//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <concepts>

namespace oxygen::scene {

class OrthographicCamera;
class PerspectiveCamera;

//! The kinds of camera that a node can have.
template <typename T>
concept CameraType
  = std::same_as<T, PerspectiveCamera> || std::same_as<T, OrthographicCamera>;

} // namespace oxygen::scene
