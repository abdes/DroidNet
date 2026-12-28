//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Composition/TypedObject.h>
#include <Oxygen/Config/EngineConfig.h>
#include <Oxygen/Config/GraphicsConfig.h>
#include <Oxygen/Config/PlatformConfig.h>
#include <Oxygen/Content/InputContextHydration.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/Time/Types.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/InputMappingContextAsset.h>
#include <Oxygen/Data/PakFormat_input.h>
#include <Oxygen/Engine/AsyncEngine.h>
#include <Oxygen/Graphics/Common/BackendModule.h>
#include <Oxygen/Host/HostConfig.h>
#include <Oxygen/Host/HostModule.h>
#include <Oxygen/Host/HostViews.h>
#include <Oxygen/Host/SceneStage.h>
#include <Oxygen/Input/Action.h>
#include <Oxygen/Input/ActionTriggers.h>
#include <Oxygen/Input/ActionValue.h>
#include <Oxygen/Input/CodeInput.h>
#include <Oxygen/Input/InputActionMapping.h>
#include <Oxygen/Input/InputMappingContext.h>
#include <Oxygen/Input/InputSystem.h>
#include <Oxygen/Loader/GraphicsBackendLoader.h>
#include <Oxygen/OxCo/BroadcastChannel.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Run.h>
#include <Oxygen/OxCo/test/Utils/TestEventLoop.h>
#include <Oxygen/Platform/Input.h>
#include <Oxygen/Platform/InputEvent.h>
#include <Oxygen/Platform/Platform.h>
#include <Oxygen/Platform/Types.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/TestPathFinder.h>

namespace oxygen::host::testing {
namespace {

  constexpr auto kInputOwner = std::string_view { "Test/SceneInput" };
  constexpr std::int32_t kProgramPriority = -10;
  constexpr std::int32_t kScenePriority = 0;

  //! An action that consumes the key it is bound to.
  auto MakeAction(std::string name) -> std::shared_ptr<input::Action>
  {
    auto action = input::MakeCodeAction(
      kInputOwner, std::move(name), input::ActionValueType::kBool);
    action->SetConsumesInput(true);
    return action;
  }

  auto BindSpace(input::InputMappingContext& context,
    const std::shared_ptr<input::Action>& action) -> void
  {
    auto trigger = std::make_shared<input::ActionTriggerPressed>();
    trigger->MakeExplicit();
    auto mapping = std::make_shared<input::InputActionMapping>(
      action, platform::InputSlots::Space);
    mapping->AddTrigger(std::move(trigger));
    context.AddMapping(std::move(mapping));
  }

  //! A program with one key of its own, which every scene may take.
  class Program final : public HostModule {
    OXYGEN_TYPED(Program)

  public:
    explicit Program(const HostContext& host)
      : HostModule(host)
      , look_(MakeAction("Look"))
      , controls_(input::MakeCodeContext(kInputOwner, "Controls"))
    {
      BindSpace(*controls_, look_);
    }

    [[nodiscard]] auto GetName() const noexcept -> std::string_view override
    {
      return "Program";
    }
    [[nodiscard]] auto GetPriority() const noexcept
      -> engine::ModulePriority override
    {
      return engine::kModulePriorityHighest;
    }
    [[nodiscard]] auto GetSupportedPhases() const noexcept
      -> engine::ModulePhaseMask override
    {
      return kHostPhases;
    }

    auto StageScene(std::vector<content::StartingInputContext> contexts) -> void
    {
      Stage().Stage(std::make_shared<scene::Scene>("scene"));
      Stage().SetStagedInputContexts(std::move(contexts));
    }

    [[nodiscard]] auto Look() const -> const input::Action& { return *look_; }

  protected:
    auto BuildViews(engine::FrameContext& /*context*/, HostViews& /*views*/)
      -> void override
    {
    }

    auto InstallInput(engine::InputSystem& input) -> void override
    {
      input.AddAction(look_);
      input.AddMappingContext(controls_, kProgramPriority);
      input.ActivateMappingContext(controls_);
    }

  private:
    std::shared_ptr<input::Action> look_;
    std::shared_ptr<input::InputMappingContext> controls_;
  };

  class SceneInputTest : public ::testing::Test {
  protected:
    void SetUp() override
    {
      platform::InputSlots::Initialize();
      host_.headless = true;
      host_.platform
        = std::make_shared<Platform>(PlatformConfig { .headless = true });
      auto graphics = GraphicsConfig {};
      graphics.headless = true;
      host_.gfx_weak = GraphicsBackendLoader::GetInstanceRelaxed().LoadBackend(
        graphics::BackendType::kHeadless, graphics, {});
      ASSERT_FALSE(host_.gfx_weak.expired());
      auto config = EngineConfig {};
      config.enable_asset_loader = true;
      config.load_console_state = false;
      config.save_console_state = false;
      host_.engine
        = std::make_shared<AsyncEngine>(host_.platform, host_.gfx_weak,
          oxygen::testing::MakeTestPathFinder(), std::move(config));
      host_.input_system = observer_ptr { &input_ };
      program_ = std::make_unique<Program>(host_);
    }

    void TearDown() override
    {
      program_.reset();
      host_.engine.reset();
      GraphicsBackendLoader::GetInstanceRelaxed().UnloadBackend();
    }

    //! Starts a frame, which publishes a staged scene.
    auto StartFrame() -> void
    {
      auto frame = engine::FrameContext {};
      program_->OnFrameStart(observer_ptr { &frame });
    }

    //! Sends Space and runs the input phases of one frame.
    auto SendSpace(const platform::ButtonState state) -> void
    {
      ASSERT_TRUE(
        input_channel_.ForWrite().TrySend(std::make_shared<platform::KeyEvent>(
          time::PhysicalTime { std::chrono::steady_clock::now() },
          platform::kInvalidWindowId,
          platform::input::KeyInfo(platform::Key::kSpace, false), state)));
      auto frame = engine::FrameContext {};
      co::testing::TestEventLoop loop;
      co::Run(loop, [this, &frame] -> co::Co<> {
        input_.OnFrameStart(observer_ptr { &frame });
        co_await input_.OnInput(observer_ptr { &frame });
      });
    }

    [[nodiscard]] auto TheProgram() -> Program& { return *program_; }
    [[nodiscard]] auto Input() -> engine::InputSystem& { return input_; }

  private:
    HostContext host_;
    co::BroadcastChannel<platform::InputEvent> input_channel_;
    engine::InputSystem input_ { input_channel_.ForRead() };
    std::unique_ptr<Program> program_;
  };

  auto WalkingKey() -> data::AssetKey
  {
    return data::AssetKey::FromVirtualPath("/Game/Walking.oimap");
  }

  auto Walking() -> content::StartingInputContext
  {
    return {
      .asset = std::make_shared<const data::InputMappingContextAsset>(
        WalkingKey(), data::pak::input::InputMappingContextAssetDesc {}),
      .priority = kScenePriority,
    };
  }

  //! Every scene starts with the input of the program and its own, and with
  //! nothing of the scene before: neither what that one started with, nor what
  //! its scripts added.
  NOLINT_TEST_F(SceneInputTest, NothingOfTheSceneBeforeStays)
  {
    TheProgram().StageScene({ Walking() });
    EXPECT_EQ(Input().GetMappingContextCount(), 0U);
    StartFrame();
    EXPECT_EQ(Input().GetMappingContextCount(), 2U);
    EXPECT_NE(Input().GetMappingContextByKey(WalkingKey()), nullptr);

    const auto by_script = input::MakeCodeContext(kInputOwner, "By script");
    Input().AddAction(MakeAction("By script"));
    Input().AddMappingContext(by_script, kScenePriority);
    Input().ActivateMappingContext(by_script);
    StartFrame();
    EXPECT_EQ(Input().GetMappingContextCount(), 3U);

    TheProgram().StageScene({});
    StartFrame();
    EXPECT_EQ(Input().GetMappingContextCount(), 1U);
    EXPECT_EQ(Input().GetActionCount(), 1U);
    EXPECT_EQ(Input().GetMappingContextByKey(WalkingKey()), nullptr);
  }

  //! A scene that uses a key of the program has it, and the program has it back
  //! with the next scene.
  NOLINT_TEST_F(SceneInputTest, SceneTakesTheKeyOfTheProgram)
  {
    TheProgram().StageScene({ Walking() });
    StartFrame();
    const auto walking = Input().GetMappingContextByKey(WalkingKey());
    ASSERT_NE(walking, nullptr);
    const auto jump = MakeAction("Jump");
    Input().AddAction(jump);
    BindSpace(*walking, jump);

    SendSpace(platform::ButtonState::kPressed);
    EXPECT_TRUE(jump->IsTriggered());
    EXPECT_FALSE(TheProgram().Look().IsTriggered());
    SendSpace(platform::ButtonState::kReleased);

    TheProgram().StageScene({});
    StartFrame();
    SendSpace(platform::ButtonState::kPressed);
    EXPECT_FALSE(jump->IsTriggered());
    EXPECT_TRUE(TheProgram().Look().IsTriggered());
  }

} // namespace
} // namespace oxygen::host::testing
