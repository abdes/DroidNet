//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Tools/ImportTool/CookedContextRootOption.cpp

#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Clap/CommandLineContext.h> // IWYU pragma: keep
#include <Oxygen/Clap/Fluent/CliBuilder.h>
#include <Oxygen/Cooker/Import/AsyncImportService.h>
#include <Oxygen/Cooker/Tools/Common/ReportFile.h>
#include <Oxygen/Cooker/Tools/ImportTool/GlobalOptions.h>
#include <Oxygen/Cooker/Tools/ImportTool/InputCommand.h>
#include <Oxygen/Cooker/Tools/ImportTool/MessageWriter.h>
#include <Oxygen/Cooker/Tools/ImportTool/PhysicsSidecarCommand.h>
#include <Oxygen/Cooker/Tools/ImportTool/ScriptingSidecarCommand.h>
#include <Oxygen/Cooker/Tools/ImportTool/test/CapturingWriter.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/TempDirTest.h>

namespace {

namespace tool = oxygen::content::import::tool;
namespace report_codes = oxygen::content::toolkit::report_codes;
using oxygen::content::import::AsyncImportService;

//! Runs import commands from the test's folder, so their relative paths
//! resolve inside it.
class CookedContextRootOptionTest : public oxygen::testing::TempDirTest {
protected:
  void SetUp() override
  {
    TempDirTest::SetUp();
    working_directory_ = std::filesystem::current_path();
    std::filesystem::current_path(TempDir());
    options_.no_tui = true;
    options_.writer = oxygen::make_observer<tool::IMessageWriter>(&writer_);
    options_.import_service = oxygen::make_observer(&service_);
  }

  void TearDown() override
  {
    // A refused command submits no job, so the service is still running.
    if (!service_.IsStopped()) {
      service_.Stop();
    }
    std::filesystem::current_path(working_directory_);
    TempDirTest::TearDown();
  }

  //! Runs `command` with `arguments` and two more: a cooked context root
  //! `context`, and a report inside it. The report guard refuses that report
  //! only if the context root reached the job, absolute.
  template <typename Command>
  auto ExpectContextRootReachesTheJob(
    const std::string& name, std::vector<std::string> arguments) -> void
  {
    options_.command_line = "tool " + name;
    auto command = Command(&options_);
    const auto cli = oxygen::clap::CliBuilder()
                       .ProgramName("tool")
                       .WithCommand(command.BuildCommand())
                       .Build();
    arguments.insert(arguments.begin(), { "tool", name });
    arguments.insert(arguments.end(),
      {
        "--cooked-context-root",
        "context",
        "--report",
        (TempDir() / "context" / "report.json").string(),
      });
    auto argv = std::vector<const char*> {};
    for (const auto& argument : arguments) {
      argv.push_back(argument.c_str());
    }
    static_cast<void>(cli->Parse(argv));

    const auto result = command.Execute();

    ASSERT_FALSE(result.has_value()) << writer_.JoinedMessages();
    EXPECT_EQ(
      result.error(), std::make_error_code(std::errc::invalid_argument));
    EXPECT_THAT(writer_.JoinedMessages(),
      ::testing::HasSubstr(report_codes::kDestinationInCookedRoot));
  }

private:
  std::filesystem::path working_directory_;
  tool::test::CapturingWriter writer_;
  AsyncImportService service_ { AsyncImportService::Config {
    .thread_pool_size = 1U,
    .max_in_flight_jobs = 1U,
  } };
  tool::GlobalOptions options_ {};
};

NOLINT_TEST_F(CookedContextRootOptionTest, InputJobReadsTheContextRoot)
{
  ExpectContextRootReachesTheJob<tool::InputCommand>("input",
    {
      "Player.input.json",
      "--virtual-path",
      "/Content/Player.input",
      "--mount",
      "Content=" + TempDir().string(),
      "--output",
      (TempDir() / "cooked").string(),
    });
}

NOLINT_TEST_F(CookedContextRootOptionTest, ScriptSidecarJobReadsTheContextRoot)
{
  ExpectContextRootReachesTheJob<tool::ScriptingSidecarCommand>(
    "script-sidecar",
    {
      "Main.scripts.json",
      "--target-scene-virtual-path",
      "/Content/Main.oscene",
      "--output",
      (TempDir() / "cooked").string(),
    });
}

NOLINT_TEST_F(CookedContextRootOptionTest, PhysicsSidecarJobReadsTheContextRoot)
{
  ExpectContextRootReachesTheJob<tool::PhysicsSidecarCommand>("physics-sidecar",
    {
      "Main.physics.json",
      "--target-scene-virtual-path",
      "/Content/Main.oscene",
      "--output",
      (TempDir() / "cooked").string(),
    });
}

} // namespace
