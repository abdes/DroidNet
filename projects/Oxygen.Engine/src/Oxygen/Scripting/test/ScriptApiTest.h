//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/Phase.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/MainPicture.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Input/Action.h>
#include <Oxygen/Input/InputSnapshot.h>
#include <Oxygen/OxCo/Run.h>
#include <Oxygen/OxCo/test/Utils/TestEventLoop.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scripting/Module/ScriptingModule.h>
#include <Oxygen/Scripting/test/ScriptingModule_test_fixture.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::scripting::test {

//! Tests an area of the script API with a script.
class ScriptApiTest : public ScriptingModuleTest {
protected:
  enum class RunIn : std::uint8_t { kFrameStart, kGameplay, kSceneMutation };

  //! Shows the scene in this part of a window. An update has seen it then.
  auto ShowPicture(const ViewPort& picture) -> void { picture_ = picture; }

  //! Puts the mouse somewhere in the window, maybe over a UI.
  auto PlaceMouse(const oxygen::input::MouseState& mouse) -> void
  {
    mouse_ = mouse;
  }

  //! Runs the hook of `source` for one phase, with a scene that has one node,
  //! "Lantern". The script has `refuses(expected, call)`, which checks that a
  //! call stops the script, and what the message says.
  auto RunScript(const std::string_view source, const RunIn phase) -> void
  {
    auto module = MakeModule();
    ASSERT_TRUE(AttachModule(module));
    const auto loaded = module.ExecuteScript(ScriptExecutionRequest {
      .source_text = ScriptSourceText { std::string(kRefuses).append(source) },
      .chunk_name = ScriptChunkName { "script_api_test" },
    });
    ASSERT_TRUE(loaded.ok) << loaded.message;

    const auto scene = std::make_shared<scene::Scene>("harbour");
    ASSERT_TRUE(scene->CreateNode("Lantern").IsAlive());
    auto context = engine::FrameContext {};
    context.SetFrameSequenceNumber(frame::SequenceNumber { 1 }, Tag::Get());
    context.SetScene(observer_ptr { scene.get() });
    if (picture_) {
      context.SetMainPicture(MainPicture { .place = *picture_, .sight = {} });
      scene->Update();
    }
    if (mouse_) {
      context.SetCurrentPhase(core::PhaseId::kInput, Tag::Get());
      context.SetInputSnapshot(
        std::make_shared<const oxygen::input::InputSnapshot>(
          std::vector<std::shared_ptr<oxygen::input::Action>> {}, *mouse_),
        Tag::Get());
      context.SetCurrentPhase(core::PhaseId::kFrameStart, Tag::Get());
    }
    const auto frame = observer_ptr { &context };
    auto loop = co::testing::TestEventLoop {};
    switch (phase) {
    case RunIn::kFrameStart:
      module.OnFrameStart(frame);
      break;
    case RunIn::kGameplay:
      co::Run(loop, module.OnGameplay(frame));
      break;
    case RunIn::kSceneMutation:
      co::Run(loop, module.OnSceneMutation(frame));
      break;
    }
    EXPECT_FALSE(context.HasErrors())
      << (context.HasErrors() ? context.GetErrors().front().message : "");
  }

private:
  std::optional<ViewPort> picture_;
  std::optional<oxygen::input::MouseState> mouse_;

  static constexpr auto kRefuses = std::string_view { R"lua(
function refuses(expected, call)
  local ok, message = pcall(call)
  assert(not ok, "accepted, but should say: " .. expected)
  assert(string.find(message, expected, 1, true),
    "should say '" .. expected .. "', and says '" .. message .. "'")
end
)lua" };
};

} // namespace oxygen::scripting::test
