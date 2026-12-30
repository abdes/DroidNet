//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <string_view>

#include "DemoShell/Runtime/SceneDemoModule.h"

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Platform/Window.h>

#ifdef OXYGEN_BUILD_UI_TESTS
struct ImGuiTestEngine;
#endif

namespace oxygen::examples::render_scene {

//! Shows any cooked scene, with all panels.
class MainModule final : public SceneDemoModule {
  OXYGEN_TYPED(MainModule)
public:
  using SceneDemoModule::SceneDemoModule;
  ~MainModule() override = default;

  OXYGEN_MAKE_NON_COPYABLE(MainModule)
  OXYGEN_MAKE_NON_MOVABLE(MainModule)

  [[nodiscard]] auto GetName() const noexcept -> std::string_view override
  {
    return "MainModule";
  }

protected:
  [[nodiscard]] auto BuildWindowProperties() const
    -> platform::window::Properties override
  {
    auto properties = SceneDemoModule::BuildWindowProperties();
    properties.title = "Oxygen :: Examples :: RenderScene";
    return properties;
  }

private:
#ifdef OXYGEN_BUILD_UI_TESTS
  auto RegisterUiTests(ImGuiTestEngine* engine) -> void override;
  auto RegisterEmptySceneUiTest(ImGuiTestEngine* engine) -> void;
  auto RegisterModelImportRecordUiTest(ImGuiTestEngine* engine) -> void;
  auto RegisterIblControlsUiTest(ImGuiTestEngine* engine) -> void;
  auto RegisterIblSourceAndFogUiTest(ImGuiTestEngine* engine) -> void;
  auto RegisterStartupSkyboxUiTest(ImGuiTestEngine* engine) -> void;
  auto RegisterIblAppearanceUiTests(ImGuiTestEngine* engine) -> void;
  auto RegisterIblPersistAndReplaceUiTest(ImGuiTestEngine* engine) -> void;
  auto RegisterIblReopenUiTest(ImGuiTestEngine* engine) -> void;
#endif
};

} // namespace oxygen::examples::render_scene
