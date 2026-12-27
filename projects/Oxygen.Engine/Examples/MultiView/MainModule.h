//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "DemoShell/DemoShell.h"
#include "DemoShell/Runtime/DemoModuleBase.h"
#include "MultiView/Scenario.h"
#include "MultiView/ScenarioPanel.h"

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Host/HostViews.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Platform/Window.h>
#include <Oxygen/Vortex/Renderer.h>

namespace oxygen {
class IAsyncEngine;
} // namespace oxygen

namespace oxygen::examples::multiview {

//! Runs one of the scenarios of the catalog.
/*!
 It knows none of them. It gives them an area of the window, draws the titles of
 their views, and lets a person or a remote client choose the scenario, the step
 of its story, and a single view.
*/
class MainModule final : public DemoModuleBase {
  OXYGEN_TYPED(MainModule)

public:
  //! \param scenario Its place in the catalog.
  MainModule(const host::HostContext& host, std::size_t scenario);
  ~MainModule() override;

  OXYGEN_MAKE_NON_COPYABLE(MainModule)
  OXYGEN_MAKE_NON_MOVABLE(MainModule)

  [[nodiscard]] auto GetName() const noexcept -> std::string_view override
  {
    return "MultiViewExample";
  }
  [[nodiscard]] auto GetPriority() const noexcept
    -> engine::ModulePriority override
  {
    constexpr auto kPriority = std::int32_t { 500 };
    return engine::ModulePriority { kPriority };
  }
  [[nodiscard]] auto GetSupportedPhases() const noexcept
    -> engine::ModulePhaseMask override
  {
    return kDemoPhases | engine::MakeModuleMask<core::PhaseId::kPreRender>();
  }
  [[nodiscard]] auto IsCritical() const noexcept -> bool override
  {
    return true;
  }

  auto OnShutdown() noexcept -> void override;
  auto OnSceneMutation(observer_ptr<engine::FrameContext> context)
    -> co::Co<> override;
  auto OnGuiUpdate(observer_ptr<engine::FrameContext> context)
    -> co::Co<> override;
  auto OnPreRender(observer_ptr<engine::FrameContext> context)
    -> co::Co<> override;

protected:
  auto OnAttachedImpl(observer_ptr<IAsyncEngine> engine) noexcept
    -> std::unique_ptr<DemoShell> override;
  [[nodiscard]] auto BuildWindowProperties() const
    -> platform::window::Properties override;
  auto OnScenePublished(engine::FrameContext& context) -> void override;
  auto BuildViews(engine::FrameContext& context, host::HostViews& views)
    -> void override;
  auto AppendCompositionLayers(engine::FrameContext& context,
    vortex::Renderer::RuntimeCompositionInput& input) -> void override;
  [[nodiscard]] auto RetainInactiveView(ViewId view_id) const noexcept
    -> bool override;

private:
  auto RegisterCommands(DemoShell& shell) -> void;
  //! Builds a scenario beside the one that is shown, which it replaces in the
  //! next frame.
  auto StageScenario(std::size_t scenario) -> void;
  [[nodiscard]] auto DescribeShown() const -> ScenarioPanel::Shown;
  auto DrawTitles() const -> void;
  //! Views that measure their picture do it anew.
  auto MeasureAnew() const -> void;

  //! What the user interface leaves of the window.
  [[nodiscard]] auto FreeArea() -> ViewPort;

  struct Running {
    std::size_t index { 0U };
    std::unique_ptr<Scenario> scenario;
  };
  Running shown_;
  Seconds shown_for_ { 0.0F };
  Running staged_;

  //! The name of the view that is drawn alone. All are drawn when it is empty.
  std::string only_;
  //! As they were last drawn, for their titles.
  std::vector<TitledView> views_;
  //! The ones to choose from, also when one is drawn alone.
  std::vector<ScenarioPanel::View> choice_;
  ViewPort area_;
};

} // namespace oxygen::examples::multiview
