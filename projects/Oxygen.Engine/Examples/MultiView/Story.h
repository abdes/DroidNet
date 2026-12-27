//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <chrono>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace oxygen::examples::multiview {

using Seconds = std::chrono::duration<float>;

//! Named steps that follow each other, and begin again after the last one.
/*!
 It can be held at a step for as long as somebody wants to look at it. So what a
 step shows must not depend on the steps before it.
*/
class Story {
public:
  struct Step {
    std::string_view name;
    Seconds length { 0.0F };
  };

  explicit Story(std::vector<Step> steps);

  //! Lets the time go on.
  /*!
   \return Whether another step has begun.
  */
  auto Advance(Seconds step) -> bool;

  //! Goes to a step at the next `Advance`, and stays there.
  auto HoldAt(std::size_t step) -> void { held_ = step; }
  //! Goes on from where it is.
  auto GoOn() -> void { held_.reset(); }

  [[nodiscard]] auto Steps() const -> std::span<const Step> { return steps_; }
  [[nodiscard]] auto Current() const -> std::size_t { return current_; }
  //! How long the current step has lasted.
  [[nodiscard]] auto InStep() const -> Seconds { return in_step_; }
  [[nodiscard]] auto Held() const -> std::optional<std::size_t>
  {
    return held_;
  }

private:
  auto Begin(std::size_t step) -> void;

  std::vector<Step> steps_;
  std::size_t current_ { 0U };
  Seconds in_step_ { 0.0F };
  std::optional<std::size_t> held_;
};

} // namespace oxygen::examples::multiview
