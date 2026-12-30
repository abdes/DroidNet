//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "DemoShell/DemoShell.h"
#include "DemoShell/Runtime/SceneDemoModule.h"
#include "InputSystem/Gesture.h"
#include "InputSystem/InputView.h"
#include "InputSystem/InputWatch.h"
#include <nlohmann/json.hpp>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Host/HostConfig.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Platform/Input.h>
#include <Oxygen/Platform/Window.h>

namespace oxygen {
class IAsyncEngine;
} // namespace oxygen

namespace oxygen::examples::input_system {

//! Plays a cooked scene, and shows beside it what becomes of its input.
class MainModule final : public SceneDemoModule {
  OXYGEN_TYPED(MainModule)
public:
  MainModule(const host::HostContext& host, SceneDemoOptions options);
  ~MainModule() override;

  OXYGEN_MAKE_NON_COPYABLE(MainModule)
  OXYGEN_MAKE_NON_MOVABLE(MainModule)

  [[nodiscard]] auto GetName() const noexcept -> std::string_view override
  {
    return "InputSystemExample";
  }

  auto OnAttachedImpl(observer_ptr<IAsyncEngine> engine) noexcept
    -> std::unique_ptr<DemoShell> override;
  auto OnSceneMutation(observer_ptr<engine::FrameContext> context)
    -> co::Co<> override;
  auto OnGuiUpdate(observer_ptr<engine::FrameContext> context)
    -> co::Co<> override;

protected:
  [[nodiscard]] auto BuildWindowProperties() const
    -> platform::window::Properties override;
  [[nodiscard]] auto MainViewArea() -> ViewPort override;
  auto InstallInput(engine::InputSystem& input) -> void override;

private:
  auto RegisterDemoCommands(DemoShell& shell) -> void;
  //! Plays the gesture of an action. Answers what is wrong, if it cannot.
  [[nodiscard]] auto ShowMe(std::string_view action, bool mistake)
    -> std::optional<std::string>;
  auto Send(const platform::InputSlot& key, bool is_down) -> void;
  [[nodiscard]] auto DescribeState() const -> nlohmann::json;

  InputWatch watch_;
  GesturePlayer player_;
  InputView view_;
  std::optional<Layout> layout_;
  float line_height_ { 0.0F };
};

} // namespace oxygen::examples::input_system
