//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "DemoShell/UI/DemoPanel.h"

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>

namespace oxygen::examples {
class PanelCommands;
} // namespace oxygen::examples

namespace oxygen::examples::ui {
class CameraRigController;
} // namespace oxygen::examples::ui

namespace oxygen::examples::multiview {

class Story;

//! The commands of the example. Remote clients use them too.
inline constexpr std::string_view kScenarioCommand = "multiview.scenario";
inline constexpr std::string_view kStepCommand = "multiview.step";
inline constexpr std::string_view kOnlyCommand = "multiview.only";

//! Guides a person through the scenarios.
/*!
 It says what the scenario shows, what to try and what is right then, and has
 the controls for that: the steps of the story, the camera, and the single
 views. While it is open, some keys do the same as its buttons.
*/
class ScenarioPanel final : public DemoPanel {
public:
  struct View {
    std::string name;
    std::string title; //!< Never empty.
    bool is_moved { false }; //!< The camera controls move what it shows.
  };
  struct Shown {
    std::size_t scenario { 0U };
    observer_ptr<const Story> story; //!< None when it has none.
    std::vector<View> views;
    std::string only; //!< Empty when all views are drawn.
  };

  //! \param shown What runs now.
  ScenarioPanel(observer_ptr<PanelCommands> commands,
    observer_ptr<const ui::CameraRigController> camera_rig,
    std::function<Shown()> shown);
  ~ScenarioPanel() override = default;

  OXYGEN_MAKE_NON_COPYABLE(ScenarioPanel)
  OXYGEN_MAKE_NON_MOVABLE(ScenarioPanel)

  [[nodiscard]] auto GetName() const noexcept -> std::string_view override;
  [[nodiscard]] auto GetIcon() const noexcept -> std::string_view override;
  [[nodiscard]] auto GetPreferredWidth() const noexcept -> float override;
  auto DrawContents() -> void override;
  auto OnLoaded() -> void override { }
  auto OnUnloaded() -> void override { }

private:
  auto DrawChoice(std::size_t scenario) const -> void;
  auto DrawStory(const Story& story) const -> void;
  auto DrawCamera(std::span<const View> views) const -> void;
  auto DrawViews(const Shown& shown) const -> void;

  observer_ptr<PanelCommands> commands_;
  observer_ptr<const ui::CameraRigController> camera_rig_;
  std::function<Shown()> shown_;
};

} // namespace oxygen::examples::multiview
