//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/Types/Geometry.h>
#include <Oxygen/Clap/Cli.h>
#include <Oxygen/Clap/Command.h>
#include <Oxygen/Clap/CommandLineContext.h>
#include <Oxygen/Clap/Fluent/CommandBuilder.h>
#include <Oxygen/Config/GraphicsConfig.h>
#include <Oxygen/Config/PathFinder.h>
#include <Oxygen/Config/PathFinderConfig.h>
#include <Oxygen/Console/CVar.h>
#include <Oxygen/Core/Meta/Scripting/ScriptCompileMode.h>
#include <Oxygen/Graphics/Common/BackendModule.h>
#include <Oxygen/Host/HostConfig.h>
#include <Oxygen/Host/RuntimeCli.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/ScopedLogCapture.h>
#include <Oxygen/Testing/TempDirTest.h>

namespace {

using oxygen::FrameCaptureInitMode;
using oxygen::FrameCaptureProvider;
using oxygen::PathFinder;
using oxygen::PathFinderConfig;
using oxygen::clap::CmdLineArgumentsError;
using oxygen::clap::Command;
using oxygen::clap::CommandBuilder;
using oxygen::clap::CommandLineContext;
using oxygen::console::CVarValue;
using oxygen::host::ApplyRuntimeCli;
using oxygen::host::BuildCli;
using oxygen::host::HostConfig;
using oxygen::host::MakeAdvancedCaptureOptions;
using oxygen::host::MakeCaptureOptions;
using oxygen::host::MakeGraphicsAdapterOptions;
using oxygen::host::MakeGraphicsToolingOptions;
using oxygen::host::MakePathFinder;
using oxygen::host::MakeRuntimeOptions;
using oxygen::host::ParseWindowResolution;
using oxygen::host::RuntimeCliError;
using oxygen::host::RuntimeCliState;
using oxygen::host::RuntimeOptionSet;
using oxygen::testing::ScopedLogCapture;

class RuntimeCliTest : public oxygen::testing::TempDirTest {
protected:
  auto Parse(std::initializer_list<const char*> arguments,
    const RuntimeOptionSet selection = {}) -> CommandLineContext
  {
    const Command::Ptr command
      = CommandBuilder(Command::DEFAULT)
          .WithOptions(MakeRuntimeOptions(state_, selection))
          .WithOptions(MakeGraphicsToolingOptions(state_))
          .WithOptions(MakeGraphicsAdapterOptions(state_))
          .WithOptions(MakeCaptureOptions(state_))
          .WithOptions(MakeAdvancedCaptureOptions(state_), true);
    cli_ = BuildCli("host-test", "Runtime CLI test", command);
    argv_ = { "host-test" };
    argv_.insert(argv_.end(), arguments);
    return cli_->Parse(argv_);
  }

  auto ParseAndApply(std::initializer_list<const char*> arguments) -> void
  {
    state_ = {};
    static_cast<void>(Parse(arguments));
    path_finder_.emplace(MakePathFinder(state_, paths_));
    ApplyRuntimeCli(state_, *path_finder_, config_);
  }

  //! The variables that `arguments` set, as `name=value`.
  auto StartupCVars(std::initializer_list<const char*> arguments)
    -> std::vector<std::string>
  {
    config_.startup_cvars = {};
    ParseAndApply(arguments);
    auto assignments = std::vector<std::string> {};
    for (const auto& [name, stamped] : config_.startup_cvars.Entries()) {
      assignments.push_back(name + "=" + std::get<std::string>(stamped.value));
    }
    return assignments;
  }

  [[nodiscard]] auto FindCVar(const std::string_view name) const
    -> std::optional<CVarValue>
  {
    for (const auto& entry : config_.startup_cvars.Entries()) {
      if (entry.name == name) {
        return entry.stamped_value.value;
      }
    }
    return std::nullopt;
  }

  [[nodiscard]] auto Config() const -> const HostConfig& { return config_; }
  auto MutableConfig() -> HostConfig& { return config_; }

  //! The paths that the program has before its command line is read.
  auto SetPaths(PathFinderConfig paths) -> void { paths_ = std::move(paths); }
  //! The paths after `ParseAndApply`.
  [[nodiscard]] auto Paths() const -> const PathFinder&
  {
    CHECK_F(path_finder_.has_value(), "no command line was applied");
    return *path_finder_;
  }

private:
  RuntimeCliState state_ {};
  HostConfig config_ {};
  PathFinderConfig paths_;
  std::optional<PathFinder> path_finder_;
  std::unique_ptr<oxygen::clap::Cli> cli_;
  std::vector<const char*> argv_;
};

//! Scripts run as fast as possible, unless somebody asks for something else.
NOLINT_TEST_F(RuntimeCliTest, ScriptsAreOptimizedUnlessToldOtherwise)
{
  using oxygen::core::meta::scripting::ScriptCompileMode;
  const auto& mode = Config().engine.scripting.compile_mode;

  ParseAndApply({});
  EXPECT_EQ(mode, ScriptCompileMode::kOptimized);
  ParseAndApply({ "--optimize-scripts=false" });
  EXPECT_EQ(mode, ScriptCompileMode::kDebug);
  ParseAndApply({ "--optimize-scripts=true" });
  EXPECT_EQ(mode, ScriptCompileMode::kOptimized);
}

//! Options the user omits keep the application's defaults.
NOLINT_TEST_F(RuntimeCliTest, NoArgumentsKeepApplicationDefaults)
{
  ParseAndApply({});

  EXPECT_EQ(Config().engine.frame_count, 0U);
  EXPECT_FALSE(Config().platform.headless);
  EXPECT_FALSE(Config().window.fullscreen);
  EXPECT_FALSE(Config().window.resolution.has_value());
  EXPECT_EQ(Config().engine.graphics.frame_capture.provider,
    FrameCaptureProvider::kNone);
  EXPECT_FALSE(Config().engine.graphics.preferred_card_name.has_value());
  EXPECT_FALSE(Config().engine.graphics.preferred_card_device_id.has_value());
  EXPECT_FALSE(Config().engine.graphics.require_display);
  // Nothing is set that nobody has typed, so saved values apply.
  EXPECT_TRUE(Config().startup_cvars.Entries().empty());
}

//! Runtime options reach the engine and the window.
NOLINT_TEST_F(RuntimeCliTest, RuntimeOptionsFillEngineAndWindow)
{
  ParseAndApply({
    "--frames=5",
    "--fullscreen",
    "--resolution=1920x1080",
  });

  EXPECT_EQ(Config().engine.frame_count, 5U);
  EXPECT_TRUE(Config().window.fullscreen);
  const auto resolution
    = Config().window.resolution.value_or(oxygen::Extent<std::uint32_t> {});
  EXPECT_EQ(resolution.width, 1920U);
  EXPECT_EQ(resolution.height, 1080U);
}

//! `--cvar` sets any variable at the start, as often as it is given; a value
//! may hold `=`.
NOLINT_TEST_F(RuntimeCliTest, CVarsReachTheStartupPlan)
{
  ParseAndApply({ "--cvar=vtx.occlusion.enable=true", "-c", "app.text=a=b" });

  EXPECT_EQ(
    FindCVar("vtx.occlusion.enable"), CVarValue { std::string("true") });
  EXPECT_EQ(FindCVar("app.text"), CVarValue { std::string("a=b") });
}

//! `--fps` and `--vsync` are only another way to write `--cvar`.
NOLINT_TEST_F(RuntimeCliTest, FpsAndVsyncAreShortForCVars)
{
  const auto as_cvars
    = StartupCVars({ "--cvar=ngin.target_fps=0", "--cvar=gfx.vsync=false" });
  ASSERT_EQ(as_cvars.size(), 2U);

  EXPECT_EQ(StartupCVars({ "--fps=0", "--vsync=false" }), as_cvars);
  EXPECT_EQ(StartupCVars({ "-r", "0", "-s", "false" }), as_cvars);
}

//! Of two values for one variable, the one that is typed last counts.
NOLINT_TEST_F(RuntimeCliTest, TheLastValueOfACVarCounts)
{
  using Assignments = std::vector<std::string>;

  EXPECT_EQ(StartupCVars({ "--fps=30", "--cvar=ngin.target_fps=90" }),
    Assignments { "ngin.target_fps=90" });
  EXPECT_EQ(StartupCVars({ "--cvar=ngin.target_fps=90", "--fps=30" }),
    Assignments { "ngin.target_fps=30" });
}

//! An assignment needs a name and a value.
NOLINT_TEST_F(RuntimeCliTest, MalformedCVarIsRejected)
{
  NOLINT_EXPECT_THROW(ParseAndApply({ "--cvar=gfx.vsync" }), RuntimeCliError);
}

//! `--workspace` replaces the workspace of the program, and no other path. A
//! relative one is relative to where the program was started.
NOLINT_TEST_F(RuntimeCliTest, WorkspaceReplacesOnlyTheWorkspace)
{
  SetPaths(PathFinderConfig::Create()
      .WithEngineRoot("engine")
      .WithSourceMount("Harbour", "scripts")
      .WithWorkspace(TempDir() / "player")
      .Build());

  ParseAndApply({});
  EXPECT_EQ(Paths().Workspace().Root(), TempDir() / "player");

  ParseAndApply({ "--workspace=out/run-17" });
  EXPECT_EQ(Paths().Workspace().Root(),
    std::filesystem::absolute("out/run-17").make_preferred());
  EXPECT_EQ(Paths().EngineRoot(), "engine");
  EXPECT_TRUE(Paths().SourceMounts().contains("Harbour"));
}

//! Asks for a log file in a workspace of its own.
class LogFileTest : public RuntimeCliTest {
protected:
  LogFileTest()
  {
    SetPaths(
      PathFinderConfig::Create().WithWorkspace(TempDir() / "harbour").Build());
  }

  void TearDown() override
  {
    // Closes the files, which a program does when it ends.
    loguru::remove_all_callbacks();
    TempDirTest::TearDown();
  }

  [[nodiscard]] auto Logs() const -> std::filesystem::path
  {
    return TempDir() / "harbour" / "logs";
  }

  //! Logs a line, and returns what is in the file then.
  static auto ContentAfter(const std::string_view line,
    const std::filesystem::path& file) -> std::string
  {
    const ScopedLogCapture quiet { "LogFileTest" };
    LOG_F(WARNING, "{}", line);
    auto stream = std::ifstream(file);
    return { std::istreambuf_iterator<char>(stream), {} };
  }
};

NOLINT_TEST_F(LogFileTest, NoFileIsWrittenUnasked)
{
  ParseAndApply({});

  EXPECT_FALSE(std::filesystem::exists(Logs()));
}

//! A plain name is a file in the logs. What it had before is gone.
NOLINT_TEST_F(LogFileTest, ANameIsAFileInTheLogs)
{
  std::filesystem::create_directories(Logs());
  std::ofstream(Logs() / "crane.log") << "an old line";

  ParseAndApply({ "-L", "crane.log" });

  const auto content = ContentAfter("the crane turns", Logs() / "crane.log");
  EXPECT_TRUE(content.contains("the crane turns"));
  EXPECT_FALSE(content.contains("an old line"));
}

NOLINT_TEST_F(LogFileTest, AFullPathIsThatFile)
{
  const auto file = TempDir() / "elsewhere" / "crane.log";

  ParseAndApply({ ("--log-file=" + file.string()).c_str() });

  EXPECT_TRUE(ContentAfter("the crane turns", file).contains("crane turns"));
}

//! Two runs right after each other have two files.
NOLINT_TEST_F(LogFileTest, WithoutANameEveryRunHasANewFile)
{
  ParseAndApply({ "--log-file" });
  ParseAndApply({ "-L" });

  EXPECT_EQ(std::distance(std::filesystem::directory_iterator(Logs()),
              std::filesystem::directory_iterator {}),
    2);
}

NOLINT_TEST_F(LogFileTest, APathThatBeginsNowhereIsRefused)
{
  NOLINT_EXPECT_THROW(ParseAndApply({ "-L", "../crane.log" }), RuntimeCliError);
}

//! The program runs without its log file, and says so.
NOLINT_TEST_F(LogFileTest, AFileThatCannotBeWrittenIsAnError)
{
  std::ofstream(TempDir() / "harbour") << "not a folder";
  const ScopedLogCapture errors { "LogFileTest", loguru::Verbosity_ERROR };

  NOLINT_EXPECT_NO_THROW(ParseAndApply({ "-L", "crane.log" }));

  EXPECT_FALSE(errors.Messages().empty());
}

//! `--headless` is a run without a window and without a graphics card.
NOLINT_TEST_F(RuntimeCliTest, HeadlessNeedsNoWindowAndNoGraphicsCard)
{
  ParseAndApply({ "--headless" });

  EXPECT_TRUE(Config().platform.headless);
  EXPECT_EQ(Config().backend, oxygen::graphics::BackendType::kHeadless);
}

//! A window resolution has no meaning without a window.
NOLINT_TEST_F(RuntimeCliTest, ResolutionWithHeadlessIsRejected)
{
  NOLINT_EXPECT_THROW(
    ParseAndApply({ "--headless", "--resolution=640x480" }), RuntimeCliError);
}

//! Resolutions need two positive dimensions separated by `x`.
NOLINT_TEST_F(RuntimeCliTest, MalformedResolutionIsRejected)
{
  for (const auto* value : { "1920", "0x1080", "1920x", "ax1080", "19x10y" }) {
    NOLINT_EXPECT_THROW((void)ParseWindowResolution(value), RuntimeCliError)
      << value;
  }
  EXPECT_EQ(ParseWindowResolution("640X480").height, 480U);
}

//! The debug layer and Aftermath cannot run together.
NOLINT_TEST_F(RuntimeCliTest, DebugLayerWithAftermathIsRejected)
{
  NOLINT_EXPECT_THROW(
    ParseAndApply({ "--debug-layer=true", "--aftermath=true" }),
    RuntimeCliError);
}

//! Graphics tooling switches reach the graphics configuration.
NOLINT_TEST_F(RuntimeCliTest, GraphicsToolingReachesGraphicsConfig)
{
  ParseAndApply({ "--debug-layer=false", "--aftermath=true" });

  EXPECT_FALSE(Config().engine.graphics.enable_debug_layer);
  EXPECT_TRUE(Config().engine.graphics.enable_aftermath);
}

//! `--gpu` prefers the GPU whose name contains the text.
NOLINT_TEST_F(RuntimeCliTest, GpuNameReachesGraphicsConfig)
{
  ParseAndApply({ "--gpu=Radeon(TM) Graphics" });

  EXPECT_EQ(Config().engine.graphics.preferred_card_name,
    std::optional<std::string> { "Radeon(TM) Graphics" });
  EXPECT_FALSE(Config().engine.graphics.preferred_card_device_id.has_value());
}

//! `--gpu-id` takes a decimal or `0x` hexadecimal PCI device id.
NOLINT_TEST_F(RuntimeCliTest, GpuIdAcceptsDecimalAndHexadecimal)
{
  ParseAndApply({ "--gpu-id=0x13C0" });
  EXPECT_EQ(Config().engine.graphics.preferred_card_device_id,
    std::optional<oxygen::DeviceId> { 0x13C0 });

  ParseAndApply({ "--gpu-id=5056" });
  EXPECT_EQ(Config().engine.graphics.preferred_card_device_id,
    std::optional<oxygen::DeviceId> { 5056 });
  EXPECT_FALSE(Config().engine.graphics.preferred_card_name.has_value());
}

//! A device id must be a whole non-negative number.
NOLINT_TEST_F(RuntimeCliTest, MalformedGpuIdIsRejected)
{
  for (const auto* value :
    { "--gpu-id=abc", "--gpu-id=0x", "--gpu-id=-1", "--gpu-id=12z" }) {
    NOLINT_EXPECT_THROW(ParseAndApply({ value }), RuntimeCliError) << value;
  }
}

//! The two GPU preferences are mutually exclusive.
NOLINT_TEST_F(RuntimeCliTest, GpuWithGpuIdIsRejected)
{
  NOLINT_EXPECT_THROW(
    ParseAndApply({ "--gpu=Radeon", "--gpu-id=0x13C0" }), RuntimeCliError);
}

//! `--require-display` reaches the graphics configuration.
NOLINT_TEST_F(RuntimeCliTest, RequireDisplayReachesGraphicsConfig)
{
  ParseAndApply({ "--require-display=true" });

  EXPECT_TRUE(Config().engine.graphics.require_display);
}

//! Capture options produce the frame capture configuration.
NOLINT_TEST_F(RuntimeCliTest, CaptureOptionsBuildCaptureConfig)
{
  ParseAndApply({
    "--capture-provider=RenderDoc",
    "--capture-from-frame=3",
    "--capture-frame-count=2",
  });

  const auto& capture = Config().engine.graphics.frame_capture;
  EXPECT_EQ(capture.provider, FrameCaptureProvider::kRenderDoc);
  EXPECT_EQ(capture.init_mode, FrameCaptureInitMode::kAttachedOnly);
  EXPECT_EQ(capture.from_frame, 3U);
  EXPECT_EQ(capture.frame_count, 2U);
}

//! Capture needs a Direct3D12 run.
NOLINT_TEST_F(RuntimeCliTest, CaptureWithHeadlessIsRejected)
{
  NOLINT_EXPECT_THROW(
    ParseAndApply({ "--headless", "--capture-provider=pix" }), RuntimeCliError);
}

//! Unknown capture providers are rejected.
NOLINT_TEST_F(RuntimeCliTest, UnknownCaptureProviderIsRejected)
{
  NOLINT_EXPECT_THROW(
    ParseAndApply({ "--capture-provider=nsight" }), RuntimeCliError);
}

//! PIX cannot capture the startup frame: frame 0 has no PIX attachment yet.
NOLINT_TEST_F(RuntimeCliTest, PixCaptureFromFrameZeroIsRejected)
{
  NOLINT_EXPECT_THROW(ParseAndApply({ "--capture-provider=pix",
                        "--capture-load=search", "--capture-frame-count=1" }),
    RuntimeCliError);
}

//! A PIX capture of later frames is accepted.
NOLINT_TEST_F(RuntimeCliTest, PixCaptureFromPositiveFrameIsAccepted)
{
  ParseAndApply({
    "--capture-provider=pix",
    "--capture-load=search",
    "--capture-from-frame=1",
    "--capture-frame-count=1",
  });

  const auto& capture = Config().engine.graphics.frame_capture;
  EXPECT_EQ(capture.provider, FrameCaptureProvider::kPix);
  EXPECT_EQ(capture.init_mode, FrameCaptureInitMode::kSearchPath);
  EXPECT_EQ(capture.from_frame, 1U);
  EXPECT_EQ(capture.frame_count, 1U);
}

//! Without `--control` there is no control server.
NOLINT_TEST_F(RuntimeCliTest, ControlServerIsOffByDefault)
{
  ParseAndApply({});

  EXPECT_FALSE(Config().control.has_value());
}

//! `--control` alone takes an ephemeral port; with a value, that port.
NOLINT_TEST_F(RuntimeCliTest, ControlStartsTheServer)
{
  ParseAndApply({ "--control" });
  const auto& ephemeral = Config().control;
  ASSERT_HAS_VALUE(ephemeral);
  EXPECT_EQ(ephemeral->port, 0U);

  ParseAndApply({ "--control=50513" });
  const auto& fixed = Config().control;
  ASSERT_HAS_VALUE(fixed);
  EXPECT_EQ(fixed->port, 50513U);
}

//! The command line's port keeps the ownership rule the application set.
NOLINT_TEST_F(RuntimeCliTest, ControlPortKeepsTheOwnershipRule)
{
  MutableConfig().control = oxygen::control::ControlServerConfig {
    .port = 1U,
    .application = "Launcher",
    .exit_when_owner_leaves = true,
  };

  ParseAndApply({ "--control=50513" });

  const auto& control = Config().control;
  ASSERT_HAS_VALUE(control);
  EXPECT_EQ(control->port, 50513U);
  EXPECT_EQ(control->application, "Launcher");
  EXPECT_TRUE(control->exit_when_owner_leaves);
}

//! `--control-name` labels the instance for control clients.
NOLINT_TEST_F(RuntimeCliTest, ControlNameLabelsTheInstance)
{
  ParseAndApply({ "--control", "--control-name=left" });

  const auto& control = Config().control;
  ASSERT_HAS_VALUE(control);
  EXPECT_EQ(control->name, "left");
}

//! A label without a control server labels nothing.
NOLINT_TEST_F(RuntimeCliTest, ControlNameWithoutControlIsRejected)
{
  NOLINT_EXPECT_THROW(
    ParseAndApply({ "--control-name=left" }), RuntimeCliError);
}

//! What is not a port is rejected.
NOLINT_TEST_F(RuntimeCliTest, ControlPortOutOfRangeIsRejected)
{
  for (const auto* value : { "--control=70000", "--control=-1" }) {
    NOLINT_EXPECT_THROW(ParseAndApply({ value }), RuntimeCliError) << value;
  }
}

//! An explicit capture library path is required with `--capture-load=path`.
NOLINT_TEST_F(RuntimeCliTest, CapturePathLoadWithoutLibraryIsRejected)
{
  NOLINT_EXPECT_THROW(
    ParseAndApply({ "--capture-provider=renderdoc", "--capture-load=path" }),
    RuntimeCliError);
}

//! Options left out of the selection are not accepted.
NOLINT_TEST_F(RuntimeCliTest, UnselectedRuntimeOptionIsUnknown)
{
  NOLINT_EXPECT_THROW(
    (void)Parse({ "--headless" }, RuntimeOptionSet { .headless = false }),
    CmdLineArgumentsError);
}

} // namespace
