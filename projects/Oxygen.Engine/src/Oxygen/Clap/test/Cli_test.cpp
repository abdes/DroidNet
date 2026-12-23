//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <iostream>
#include <memory>
#include <ostream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <fmt/format.h>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Clap/Cli.h>
#include <Oxygen/Clap/CliTheme.h>
#include <Oxygen/Clap/Command.h>
#include <Oxygen/Clap/CommandLineContext.h>
#include <Oxygen/Clap/Fluent/DSL.h>
#include <Oxygen/Clap/Option.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/ScopedStreamCapture.h>

using oxygen::testing::ScopedStreamCapture;
using ::testing::Eq;
using ::testing::HasSubstr;
using ::testing::IsTrue;
using ::testing::Not;

namespace oxygen::clap {

namespace {

  //! In-memory output and error streams a test hands to the parser.
  struct TestStreams {
    std::ostringstream out;
    std::ostringstream err;

    [[nodiscard]] auto Streams() -> CliStreams
    {
      return CliStreams {
        .out = make_observer<std::ostream>(&out),
        .err = make_observer<std::ostream>(&err),
      };
    }
  };

  // NOLINTNEXTLINE(cppcoreguidelines-special-member-functions)
  class BaseCli {
  public:
    [[nodiscard]] [[maybe_unused]] virtual auto CommandLine() -> Cli& = 0;

    [[nodiscard]] auto CommonOptions() const -> const std::shared_ptr<Options>&
    {
      if (!common_options_) {
        common_options_ = std::make_shared<Options>("Common options");
        common_options_->Add(Option::WithKey("help")
            .Long("help")
            .About("show this message, then exit")
            .WithValue<bool>()
            .Build());
        common_options_->Add(Option::WithKey("version")
            .About(
              fmt::format("show {} version info, then exit", ProgramName()))
            .Long("version")
            .WithValue<bool>()
            .Build());
      }
      return common_options_;
    }

  protected:
    ~BaseCli() = default;

    [[nodiscard]] virtual auto ProgramName() const -> const char* = 0;

  private:
    mutable Options::Ptr common_options_;
  };

  constexpr auto about_head
    = "Print the first 10 lines of each FILE to standard output. With more "
      "than "
      "one FILE, precede each with a header giving the file name.\n"
      "\n"
      "With no FILE, or when FILE is -, read standard input.\n"
      "\n"
      "Mandatory arguments to long options are mandatory for short options "
      "too.";

  // constexpr const auto head_command_detailed_usage =
  //     "NUM may have a multiplier suffix: b 512, kB 1000, K 1024, MB
  //     1000*1000, " "M 1024*1024, GB 1000*1000*1000, G 1024*1024*1024, and so
  //     on for T, P, E, " "Z, Y. Binary prefixes can be used, too: KiB=K,
  //     MiB=M, and so on.";

  // TODO(Abdessattar): add support for usage footer
  // constexpr const auto usage_footer =
  //     "GNU coreutils online help: <https://www.gnu.org/software/coreutils/>.
  //     " "Report head translation bugs to
  //     <https://translationproject.org/team/>. " "Full documentation at:
  //     <https://www.gnu.org/software/coreutils/head> or " "available locally
  //     via: info '(coreutils) head invocation'.";

  constexpr int default_num_lines = 10;

  // NOLINTNEXTLINE(cppcoreguidelines-special-member-functions)
  class HeadCli : public BaseCli {
  public:
    virtual ~HeadCli() = default;
    auto CommandLine() -> Cli& override
    {
      if (!cli_) {
        const Command::Ptr command {
          CommandBuilder(Command::DEFAULT).WithOptions(CommonOptions()).Build()
        };
        cli_ = CliBuilder()
                 .ProgramName(ProgramName())
                 .Version("1.1.0")
                 .About(about_head)
                 .WithTheme(CliTheme::Plain())
                 // TODO(Abdessattar) support usage footer
                 //.Footer(usage_footer)
                 .WithCommand(command);
      }
      return *cli_;
    }
    [[nodiscard]] auto MakeCommand(std::string name) const -> Command::Ptr
    {
      if (!command_) {
        command_
          = CommandBuilder(std::move(name))
              .About("output the first part of files")
              .WithOption(Option::WithKey("bytes")
                  .About("print the first NUM bytes of each file; with the "
                         "leading '-', print all but the last NUM bytes of "
                         "each file")
                  .Short("c")
                  .Long("bytes")
                  .WithValue<int>()
                  .Build())
              .WithOption(Option::WithKey("lines")
                  .About("print the first NUM lines instead of the "
                         "first 10; with "
                         "the leading '-', print all but the last  "
                         "NUM lines of "
                         "each file")
                  .Short("n")
                  .Long("lines")
                  .WithValue<int>()
                  .DefaultValue(default_num_lines)
                  .Build())
              .WithOption(Option::WithKey("quiet")
                  .About("never print headers giving file names")
                  .Short("q")
                  .Long("quiet")
                  // TODO(Abdessattar): support multiple name
                  // aliases .Long("silent")
                  .WithValue<bool>()
                  .Build())
              .WithOption(Option::WithKey("verbose")
                  .About("always print headers giving file names")
                  .Short("v")
                  .Long("verbose")
                  .WithValue<bool>()
                  .DefaultValue(false)
                  .Build())
              .WithOption(Option::WithKey("zero-terminated")
                  .About("line delimiter is NULL, not newline")
                  .Short("z")
                  .Long("zero-terminated")
                  .WithValue<bool>()
                  .DefaultValue(false)
                  .Build())
              .WithPositionalArguments(
                Option::Rest().WithValue<std::string>().Build())
              .Build();
      }
      return command_;
    }

  protected:
    [[nodiscard]] auto ProgramName() const -> const char* override
    {
      return "head";
    }

  private:
    mutable Command::Ptr command_;
    std::unique_ptr<Cli> cli_;
  };

  // NOLINTNEXTLINE(cppcoreguidelines-special-member-functions)
  class PaintCli : public BaseCli {
  public:
    enum class Color { red = 1, green = 2, blue = 3 };

    virtual ~PaintCli() = default;
    auto CommandLine() -> Cli& override
    {
      if (!cli_) {
        const std::shared_ptr<Command> command {
          CommandBuilder(Command::DEFAULT).WithOptions(CommonOptions()).Build()
        };
        cli_ = CliBuilder()
                 .ProgramName(ProgramName())
                 .Version("1.0.0")
                 .About("Paint something using a color")
                 .WithTheme(CliTheme::Plain())
                 // TODO(Abdessattar) support usage footer
                 //.Footer(usage_footer)
                 .WithCommand(command);
      }
      return *cli_;
    }
    [[nodiscard]] auto MakeCommand(std::string name) const -> Command::Ptr
    {
      if (!command_) {
        command_ = CommandBuilder(std::move(name))
                     .About("paint something")
                     .WithOption(Option::WithKey("color")
                         .About("select a color from possible "
                                "values `Red`(1), `Green`(2) "
                                "or `Blue`(3)")
                         .Short("c")
                         .Long("color")
                         .WithValue<Color>()
                         .Repeatable()
                         .Build())
                     .Build();
      }
      return command_;
    }

  protected:
    [[nodiscard]] auto ProgramName() const -> const char* override
    {
      return "paint";
    }

  private:
    mutable Command::Ptr command_;
    std::unique_ptr<Cli> cli_;
  };

  // NOLINTNEXTLINE(cppcoreguidelines-special-member-functions)
  class UtilsCli : public BaseCli {
  public:
    virtual ~UtilsCli() = default;
    auto CommandLine() -> Cli& override
    {
      if (!cli_) {
        const Command::Ptr default_command {
          CommandBuilder(Command::DEFAULT).WithOptions(CommonOptions()).Build()
        };
        HeadCli head;
        PaintCli paint;
        cli_ = CliBuilder()
                 .ProgramName(ProgramName())
                 .Version("1.1.0")
                 .About("GNU Core Utils - the basic file, shell and text "
                        "manipulation utilities of the GNU operating system.")
                 .WithTheme(CliTheme::Plain())
                 // TODO(Abdessattar) support usage footer
                 //.Footer(usage_footer)
                 .WithCommand(default_command)
                 .WithCommand(head.MakeCommand("head"))
                 .WithCommand(paint.MakeCommand("paint"));
      }
      return *cli_;
    }

  protected:
    [[nodiscard]] auto ProgramName() const -> const char* override
    {
      return "utils";
    }

  private:
    std::unique_ptr<Cli> cli_;
  };

  //! Scenario: Global options are parsed before the command.
  NOLINT_TEST(GlobalOptions, BeforeCommand_IsParsed)
  {
    // Arrange
    const auto global_verbose
      = Option::WithKey("verbose").Long("verbose").WithValue<bool>().Build();
    const Command::Ptr run_command = CommandBuilder("run").WithOption(
      Option::WithKey("count").Long("count").WithValue<int>().Build());
    const auto cli = CliBuilder()
                       .ProgramName("tool")
                       .WithTheme(CliTheme::Plain())
                       .WithGlobalOption(global_verbose)
                       .WithCommand(run_command)
                       .Build();

    constexpr int argc = 5;
    const auto argv = std::array<const char*, argc> {
      "tool",
      "--verbose",
      "run",
      "--count",
      "3",
    };

    // Act
    const auto context = cli->Parse(argv);

    // Assert
    const auto& ovm = context.ovm;
    EXPECT_TRUE(ovm.HasOption("verbose"));
    EXPECT_TRUE(ovm.HasOption("count"));
    EXPECT_THAT(ovm.ValuesOf("count").at(0).GetAs<int>(), Eq(3));
    EXPECT_THAT(ovm.ValuesOf("verbose").at(0).GetAs<bool>(), IsTrue());
  }

  //! Scenario: A global option stores its value, or its default, as a command
  //! option does.
  NOLINT_TEST(GlobalOptions, StoreTo_IsApplied)
  {
    // Arrange
    auto verbose = false;
    auto level = 0;
    const auto cli = CliBuilder()
                       .ProgramName("tool")
                       .WithGlobalOption(Option::WithKey("verbose")
                           .Long("verbose")
                           .WithValue<bool>()
                           .StoreTo(&verbose)
                           .Build())
                       .WithGlobalOption(Option::WithKey("level")
                           .Long("level")
                           .WithValue<int>()
                           .DefaultValue(2)
                           .StoreTo(&level)
                           .Build())
                       .WithCommand(CommandBuilder("run"))
                       .Build();
    constexpr int argc = 3;
    const auto argv
      = std::array<const char*, argc> { "tool", "--verbose", "run" };

    // Act
    (void)cli->Parse(argv);

    // Assert
    EXPECT_TRUE(verbose);
    EXPECT_EQ(level, 2);
  }

  //! Scenario: Global options after the command are rejected.
  NOLINT_TEST(GlobalOptions, AfterCommand_IsAccepted)
  {
    // Arrange
    const auto global_verbose
      = Option::WithKey("verbose").Long("verbose").WithValue<bool>().Build();
    const Command::Ptr run_command = CommandBuilder("run");
    const auto cli = CliBuilder()
                       .ProgramName("tool")
                       .WithTheme(CliTheme::Plain())
                       .WithGlobalOption(global_verbose)
                       .WithCommand(run_command)
                       .Build();

    constexpr int argc = 3;
    const auto argv
      = std::array<const char*, argc> { "tool", "run", "--verbose" };

    // Act & Assert
    const auto context = cli->Parse(argv);
    const auto& ovm = context.ovm;
    EXPECT_TRUE(ovm.HasOption("verbose"));
  }

  //! Scenario: Command options take precedence over global options.
  NOLINT_TEST(GlobalOptions, CommandOptions_TakePrecedence)
  {
    // Arrange
    const auto global_mode
      = Option::WithKey("global_mode").Long("mode").WithValue<bool>().Build();
    const Command::Ptr run_command = CommandBuilder("run").WithOption(
      Option::WithKey("mode").Long("mode").WithValue<int>().Build());
    const auto cli = CliBuilder()
                       .ProgramName("tool")
                       .WithTheme(CliTheme::Plain())
                       .WithGlobalOption(global_mode)
                       .WithCommand(run_command)
                       .Build();

    constexpr int argc = 4;
    const auto argv
      = std::array<const char*, argc> { "tool", "run", "--mode", "7" };

    // Act
    const auto context = cli->Parse(argv);

    // Assert
    const auto& ovm = context.ovm;
    EXPECT_TRUE(ovm.HasOption("mode"));
    EXPECT_FALSE(ovm.HasOption("global_mode"));
    EXPECT_THAT(ovm.ValuesOf("mode").at(0).GetAs<int>(), Eq(7));
  }

  //! Scenario: Help output lists global options before command options.
  NOLINT_TEST(GlobalOptions, HelpOutput_ListsGlobalBeforeCommandOptions)
  {
    // Arrange
    const auto global_verbose
      = Option::WithKey("verbose").Long("verbose").WithValue<bool>().Build();
    const Command::Ptr run_command = CommandBuilder("run").WithOption(
      Option::WithKey("count").Long("count").WithValue<int>().Build());
    const auto cli = CliBuilder()
                       .ProgramName("tool")
                       .WithTheme(CliTheme::Plain())
                       .WithGlobalOption(global_verbose)
                       .WithCommand(run_command)
                       .WithHelpCommand()
                       .Build();

    constexpr int argc = 3;
    const auto argv = std::array<const char*, argc> { "tool", "run", "--help" };
    TestStreams streams;

    // Act
    (void)cli->Parse(argv, streams.Streams());
    const auto output = streams.out.str();

    // Assert
    const auto global_header_pos = output.find("GLOBAL OPTIONS");
    const auto command_option_pos = output.find("--count", global_header_pos);
    EXPECT_NE(global_header_pos, std::string::npos);
    EXPECT_NE(command_option_pos, std::string::npos);
    EXPECT_LT(global_header_pos, command_option_pos);
  }

  //! Scenario: Global options without a command are rejected.
  NOLINT_TEST(GlobalOptions, GlobalsOnly_NoCommand_IsRejected)
  {
    // Arrange
    const auto global_verbose
      = Option::WithKey("verbose").Long("verbose").WithValue<bool>().Build();
    const auto cli = CliBuilder()
                       .ProgramName("tool")
                       .WithTheme(CliTheme::Plain())
                       .WithGlobalOption(global_verbose)
                       .Build();

    constexpr int argc = 2;
    const auto argv = std::array<const char*, argc> { "tool", "--verbose" };

    // Act & Assert
    NOLINT_EXPECT_THROW(cli->Parse(argv), CmdLineArgumentsError);
  }

  //! Scenario: Dash-dash before any command is rejected.
  NOLINT_TEST(GlobalOptions, DashDashBeforeCommand_IsRejected)
  {
    // Arrange
    const auto global_verbose
      = Option::WithKey("verbose").Long("verbose").WithValue<bool>().Build();
    const Command::Ptr run_command = CommandBuilder("run");
    const auto cli = CliBuilder()
                       .ProgramName("tool")
                       .WithTheme(CliTheme::Plain())
                       .WithGlobalOption(global_verbose)
                       .WithCommand(run_command)
                       .Build();

    constexpr int argc = 2;
    const auto argv = std::array<const char*, argc> { "tool", "--" };

    // Act & Assert
    NOLINT_EXPECT_THROW(cli->Parse(argv), CmdLineArgumentsError);
  }

  //! Scenario: Dash-dash routes all following tokens to default positionals.
  NOLINT_TEST(
    GlobalOptions, DashDashWithDefaultCommandTreatsFollowingAsPositionalValues)
  {
    // Arrange
    const Command::Ptr default_command { CommandBuilder(Command::DEFAULT)
        .WithPositionalArguments(
          Option::Rest().WithValue<std::string>().Build())
        .Build() };
    const Command::Ptr batch_command = CommandBuilder("batch");
    const auto cli = CliBuilder()
                       .ProgramName("tool")
                       .WithTheme(CliTheme::Plain())
                       .WithCommand(default_command)
                       .WithCommand(batch_command)
                       .Build();

    constexpr int argc = 6;
    const auto argv = std::array<const char*, argc> {
      "tool",
      "--",
      "batch",
      "--manifest",
      "m.json",
      "--to-ui",
    };

    // Act
    const auto context = cli->Parse(argv);

    // Assert
    ASSERT_TRUE(context.ovm.HasOption(Option::key_rest_));
    const auto& values = context.ovm.ValuesOf(Option::key_rest_);
    ASSERT_THAT(values.size(), Eq(4U));
    EXPECT_THAT(values.at(0).GetAs<std::string>(), Eq("batch"));
    EXPECT_THAT(values.at(1).GetAs<std::string>(), Eq("--manifest"));
    EXPECT_THAT(values.at(2).GetAs<std::string>(), Eq("m.json"));
    EXPECT_THAT(values.at(3).GetAs<std::string>(), Eq("--to-ui"));
  }

  //! Scenario: Dash-dash with no positional sink reports an argument error.
  NOLINT_TEST(GlobalOptions, DashDashWithDefaultCommandAndNoPositionalIsError)
  {
    // Arrange
    const Command::Ptr default_command { CommandBuilder(Command::DEFAULT) };
    const Command::Ptr batch_command = CommandBuilder("batch");
    const auto cli = CliBuilder()
                       .ProgramName("tool")
                       .WithTheme(CliTheme::Plain())
                       .WithCommand(default_command)
                       .WithCommand(batch_command)
                       .Build();

    constexpr int argc = 3;
    const auto argv = std::array<const char*, argc> { "tool", "--", "batch" };

    // Act & Assert
    NOLINT_EXPECT_THROW(cli->Parse(argv), CmdLineArgumentsError);
  }

  //! Scenario: Hidden global options are not listed in help output.
  NOLINT_TEST(GlobalOptions, HiddenGlobals_AreNotListedInHelp)
  {
    // Arrange
    const auto hidden_group = std::make_shared<Options>("Hidden globals");
    hidden_group->Add(
      Option::WithKey("hidden").Long("hidden").WithValue<bool>().Build());
    const Command::Ptr run_command = CommandBuilder("run");
    const auto cli = CliBuilder()
                       .ProgramName("tool")
                       .WithTheme(CliTheme::Plain())
                       .WithGlobalOptions(hidden_group, true)
                       .WithCommand(run_command)
                       .WithHelpCommand()
                       .Build();

    constexpr int argc = 3;
    const auto argv = std::array<const char*, argc> { "tool", "run", "--help" };
    TestStreams streams;

    // Act
    (void)cli->Parse(argv, streams.Streams());
    const auto output = streams.out.str();

    // Assert
    EXPECT_EQ(output.find("GLOBAL OPTIONS"), std::string::npos);
  }

  //! Scenario: Hidden command option groups can be printed explicitly.
  NOLINT_TEST(CommandOptions, HiddenGroups_CanBePrintedExplicitly)
  {
    // Arrange
    const auto visible_group = std::make_shared<Options>("Runtime options");
    visible_group->Add(
      Option::WithKey("frames").Long("frames").WithValue<int>().Build());
    const auto hidden_group = std::make_shared<Options>("Advanced options");
    hidden_group->Add(Option::WithKey("capture-load")
        .Long("capture-load")
        .WithValue<std::string>()
        .Build());

    Command::Ptr active_command = CommandBuilder(Command::DEFAULT)
                                    .WithOptions(visible_group)
                                    .WithOptions(hidden_group, true);
    TestStreams streams;
    CommandLineContext context("tool", active_command, 80U, streams.Streams());
    context.theme = &CliTheme::Plain();

    // Act
    active_command->PrintHiddenOptions(context, context.output_width);
    const auto output = streams.out.str();

    // Assert
    EXPECT_TRUE(active_command->HasHiddenOptionGroups());
    EXPECT_NE(output.find("Advanced options"), std::string::npos);
    EXPECT_NE(output.find("--capture-load"), std::string::npos);
    EXPECT_EQ(output.find("--frames"), std::string::npos);
  }

  //! Scenario: Theme global option selects the output theme.
  NOLINT_TEST(GlobalOptions, ThemeSelection_UsesRequestedTheme)
  {
    // Arrange
    const Command::Ptr run_command = CommandBuilder("run");
    const auto cli = CliBuilder()
                       .ProgramName("tool")
                       .WithThemeSelectionOption()
                       .WithCommand(run_command)
                       .WithHelpCommand()
                       .Build();

    constexpr int argc = 5;
    const auto argv = std::array<const char*, argc> {
      "tool",
      "--theme",
      "plain",
      "run",
      "--help",
    };
    TestStreams streams;

    // Act
    (void)cli->Parse(argv, streams.Streams());
    const auto output = streams.out.str();

    // Assert
    EXPECT_EQ(output.find("\x1b["), std::string::npos);
  }

  //! Scenario: Per-value notifier is called for each parsed value.
  NOLINT_TEST(Callbacks, PerValueNotifier_FiresForEachOccurrence)
  {
    // Arrange
    std::vector<int> values;
    const Command::Ptr command
      = CommandBuilder(Command::DEFAULT)
          .WithOption(Option::WithKey("tag")
              .Long("tag")
              .WithValue<int>()
              .Repeatable()
              .CallOnEachValue(
                [&values](const int& v) -> void { values.push_back(v); })
              .Build())
          .Build();
    const auto cli
      = CliBuilder().ProgramName("tool").WithCommand(command).Build();

    constexpr int argc = 5;
    const auto argv
      = std::array<const char*, argc> { "tool", "--tag", "1", "--tag", "2" };

    // Act
    (void)cli->Parse(argv);

    // Assert
    ASSERT_EQ(values.size(), 2U);
    EXPECT_EQ(values.at(0), 1);
    EXPECT_EQ(values.at(1), 2);
  }

  //! Scenario: Per-value notifier is not called for defaulted values.
  NOLINT_TEST(Callbacks, PerValueNotifier_SkipsDefaults)
  {
    // Arrange
    std::vector<int> values;
    const Command::Ptr command
      = CommandBuilder(Command::DEFAULT)
          .WithOption(Option::WithKey("count")
              .Long("count")
              .WithValue<int>()
              .DefaultValue(42)
              .CallOnEachValue(
                [&values](const int& v) -> void { values.push_back(v); })
              .Build())
          .Build();
    const auto cli
      = CliBuilder().ProgramName("tool").WithCommand(command).Build();

    constexpr int argc = 1;
    const auto argv = std::array<const char*, argc> { "tool" };

    // Act
    (void)cli->Parse(argv);

    // Assert
    EXPECT_TRUE(values.empty());
  }

  //! Scenario: Usage footer is printed in help output.
  NOLINT_TEST(HelpOutput, Footer_IsPrinted)
  {
    // Arrange
    const auto cli = CliBuilder()
                       .ProgramName("tool")
                       .WithTheme(CliTheme::Plain())
                       .Footer("Footer text goes here.")
                       .WithHelpCommand()
                       .WithCommand(CommandBuilder(Command::DEFAULT))
                       .Build();

    constexpr int argc = 2;
    const auto argv = std::array<const char*, argc> { "tool", "--help" };
    TestStreams streams;

    // Act
    (void)cli->Parse(argv, streams.Streams());
    const auto output = streams.out.str();

    // Assert
    EXPECT_NE(output.find("FOOTER"), std::string::npos);
    EXPECT_NE(output.find("Footer text goes here."), std::string::npos);
  }

  //! Scenario: Help goes to the output stream the caller gives, not to the
  //! process standard output.
  NOLINT_TEST(HelpOutput, GoesToTheGivenStream)
  {
    // Arrange
    const auto cli = CliBuilder()
                       .ProgramName("tool")
                       .WithTheme(CliTheme::Plain())
                       .WithHelpCommand()
                       .WithCommand(CommandBuilder(Command::DEFAULT))
                       .Build();
    constexpr int argc = 2;
    const auto argv = std::array<const char*, argc> { "tool", "--help" };
    auto out = std::ostringstream {};
    auto err = std::ostringstream {};
    const ScopedStreamCapture process_stdout { std::cout };

    // Act
    (void)cli->Parse(argv,
      CliStreams {
        .out = make_observer<std::ostream>(&out),
        .err = make_observer<std::ostream>(&err),
      });
    const auto process_output = process_stdout.Text();

    // Assert
    EXPECT_NE(out.str().find("SUB-COMMANDS"), std::string::npos);
    EXPECT_TRUE(process_output.empty());
    EXPECT_TRUE(err.str().empty());
  }

  //! The help of the command `run` of a tool that has only that command.
  auto HelpOfRun(const Command::Ptr& run_command) -> std::string
  {
    const auto cli = CliBuilder()
                       .ProgramName("tool")
                       .WithTheme(CliTheme::Plain())
                       .OutputWidth(60)
                       .WithCommand(run_command)
                       .WithHelpCommand()
                       .Build();
    const auto argv = std::array { "tool", "run", "--help" };
    TestStreams streams;
    (void)cli->Parse(argv, streams.Streams());
    return streams.out.str();
  }

  //! Scenario: The synopsis lists required options first, brackets the others,
  //! and names their values; the option list marks the required ones.
  NOLINT_TEST(HelpOutput, TellsRequiredOptionsFromOptionalOnes)
  {
    const auto output = HelpOfRun(CommandBuilder("run")
        .WithOption(Option::WithKey("count")
            .Long("count")
            .WithValue<int>()
            .UserFriendlyName("N")
            .Build())
        .WithOption(Option::WithKey("out")
            .Long("out")
            .Required()
            .WithValue<std::string>()
            .UserFriendlyName("PATH")
            .Build()));

    EXPECT_THAT(output, HasSubstr("tool run --out <PATH> "));
    EXPECT_THAT(output, HasSubstr("[--count <N>]"));
    EXPECT_THAT(output, HasSubstr("--out=<PATH> (required)\n"));
    EXPECT_THAT(output, HasSubstr("--count=<N>\n"));
  }

  //! Scenario: A synopsis wider than the output breaks between options, never
  //! between an option and its value.
  NOLINT_TEST(HelpOutput, LongSynopsisBreaksBetweenOptions)
  {
    const auto option = [](const std::string& name) -> Option::Ptr {
      return Option::WithKey(name)
        .Long(name)
        .Required()
        .WithValue<std::string>()
        .UserFriendlyName("SOME-VALUE")
        .Build();
    };

    const auto output = HelpOfRun(CommandBuilder("run")
        .WithOption(option("first-option"))
        .WithOption(option("second-option"))
        .WithOption(option("third-option")));

    EXPECT_THAT(output, HasSubstr("run --first-option <SOME-VALUE>\n"));
    EXPECT_THAT(output, HasSubstr("      --second-option <SOME-VALUE>\n"));
    EXPECT_THAT(output, HasSubstr("      --third-option <SOME-VALUE>"));
  }

  //! Scenario: Details and sections are in the command's own help, with
  //! paragraphs wrapped and indented lines kept.
  NOLINT_TEST(HelpOutput, PrintsDetailsAndSections)
  {
    const auto output = HelpOfRun(CommandBuilder("run")
        .About("Runs it.")
        .Details("One paragraph that is\nwritten on two lines.\n\nAnother.")
        .WithSection("EXAMPLES", "Run once:\n\n  tool run   --count 1"));

    EXPECT_THAT(output,
      HasSubstr("   One paragraph that is written on two lines.\n"
                "\n"
                "   Another.\n"));
    EXPECT_THAT(output,
      HasSubstr("EXAMPLES\n"
                "   Run once:\n"
                "\n"
                "     tool run   --count 1\n"));
  }

  //! Scenario: The list of commands shows what each one is about, not its
  //! details.
  NOLINT_TEST(HelpOutput, CommandListLeavesDetailsOut)
  {
    const auto cli = CliBuilder()
                       .ProgramName("tool")
                       .WithTheme(CliTheme::Plain())
                       .WithCommand(CommandBuilder("run")
                           .About("Runs it.")
                           .Details("The long story.")
                           .WithSection("EXAMPLES", "tool run"))
                       .WithHelpCommand()
                       .Build();
    const auto argv = std::array { "tool", "--help" };
    TestStreams streams;

    (void)cli->Parse(argv, streams.Streams());

    const auto output = streams.out.str();
    EXPECT_THAT(output, HasSubstr("Runs it."));
    EXPECT_THAT(output, Not(HasSubstr("The long story.")));
    EXPECT_THAT(output, Not(HasSubstr("EXAMPLES")));
  }

  NOLINT_TEST(PositionalArguments,
    OmittedOptionalUsesDefaultAndExplicitValueIsNotDefaulted)
  {
    const Command::Ptr command = CommandBuilder("run").WithPositionalArguments(
      Option::Positional("source")
        .WithValue<std::string>()
        .DefaultValue(std::string {})
        .Build());
    const auto cli
      = CliBuilder().ProgramName("tool").WithCommand(command).Build();
    auto absent_args = std::array { "tool", "run" };
    const auto absent = cli->Parse(absent_args);
    ASSERT_TRUE(absent.ovm.HasOption("source"));
    EXPECT_TRUE(absent.ovm.ValuesOf("source").front().IsDefaulted());
    auto explicit_args = std::array { "tool", "run", "source.gltf" };
    const auto explicit_context = cli->Parse(explicit_args);
    ASSERT_TRUE(explicit_context.ovm.HasOption("source"));
    ASSERT_EQ(explicit_context.ovm.ValuesOf("source").size(), 1U);
    EXPECT_FALSE(explicit_context.ovm.ValuesOf("source").front().IsDefaulted());
    EXPECT_EQ(
      explicit_context.ovm.ValuesOf("source").front().GetAs<std::string>(),
      "source.gltf");
  }

  NOLINT_TEST(PositionalArguments, MissingRequiredStillFails)
  {
    const Command::Ptr command = CommandBuilder("run").WithPositionalArguments(
      Option::Positional("source").Required().WithValue<std::string>().Build());
    const auto cli
      = CliBuilder().ProgramName("tool").WithCommand(command).Build();
    auto args = std::array { "tool", "run" };
    NOLINT_EXPECT_THROW(cli->Parse(args), CmdLineArgumentsError);
  }

  NOLINT_TEST(PositionalArguments, OmittedDefaultRemainsDistinguishable)
  {
    const Command::Ptr command = CommandBuilder("run").WithPositionalArguments(
      Option::Positional("source")
        .WithValue<std::string>()
        .DefaultValue("default.gltf")
        .Build());
    const auto cli
      = CliBuilder().ProgramName("tool").WithCommand(command).Build();
    auto args = std::array { "tool", "run" };
    const auto context = cli->Parse(args);
    ASSERT_TRUE(context.ovm.HasOption("source"));
    EXPECT_TRUE(context.ovm.ValuesOf("source").front().IsDefaulted());
    EXPECT_EQ(context.ovm.ValuesOf("source").front().GetAs<std::string>(),
      "default.gltf");
  }

  //! Scenario: Invalid values report expected type names.
  NOLINT_TEST(ErrorReporting, InvalidValue_ReportsExpectedType)
  {
    // Arrange
    const Command::Ptr command
      = CommandBuilder(Command::DEFAULT)
          .WithOption(
            Option::WithKey("count").Long("count").WithValue<int>().Build())
          .Build();
    const auto cli
      = CliBuilder().ProgramName("tool").WithCommand(command).Build();

    constexpr int argc = 3;
    const auto argv
      = std::array<const char*, argc> { "tool", "--count", "nope" };
    TestStreams streams;

    // Act
    NOLINT_EXPECT_THROW(
      cli->Parse(argv, streams.Streams()), CmdLineArgumentsError);
    const auto err = streams.err.str();

    // Assert
    EXPECT_NE(err.find("expected type 'integer'"), std::string::npos);
  }

  //! Scenario: Unrecognized command suggests closest match.
  NOLINT_TEST(ErrorReporting, UnrecognizedCommand_SuggestsClosestMatch)
  {
    // Arrange
    const Command::Ptr run_command = CommandBuilder("run");
    const auto cli
      = CliBuilder().ProgramName("tool").WithCommand(run_command).Build();

    constexpr int argc = 2;
    const auto argv = std::array<const char*, argc> { "tool", "rnu" };
    TestStreams streams;

    // Act
    NOLINT_EXPECT_THROW(
      cli->Parse(argv, streams.Streams()), CmdLineArgumentsError);
    const auto err = streams.err.str();

    // Assert
    EXPECT_NE(err.find("Did you mean 'run'"), std::string::npos);
  }

  //! Scenario: Unrecognized option suggests closest match.
  NOLINT_TEST(ErrorReporting, UnrecognizedOption_SuggestsClosestMatch)
  {
    // Arrange
    const Command::Ptr command = CommandBuilder(Command::DEFAULT)
                                   .WithOption(Option::WithKey("verbose")
                                       .Short("v")
                                       .Long("verbose")
                                       .WithValue<bool>()
                                       .Build())
                                   .Build();
    const auto cli
      = CliBuilder().ProgramName("tool").WithCommand(command).Build();

    constexpr int argc = 2;
    const auto argv = std::array<const char*, argc> { "tool", "--verobse" };
    TestStreams streams;

    // Act
    NOLINT_EXPECT_THROW(
      cli->Parse(argv, streams.Streams()), CmdLineArgumentsError);
    const auto err = streams.err.str();

    // Assert
    EXPECT_NE(err.find("Did you mean '--verbose'"), std::string::npos);
  }

  //! Scenario: Unexpected positional suggests a command match.
  NOLINT_TEST(ErrorReporting, UnexpectedPositional_SuggestsCommand)
  {
    // Arrange
    const Command::Ptr default_command = CommandBuilder(Command::DEFAULT);
    const auto cli = CliBuilder()
                       .ProgramName("tool")
                       .WithCommand(default_command)
                       .WithVersionCommand()
                       .Build();

    constexpr int argc = 2;
    const auto argv = std::array<const char*, argc> { "tool", "vex" };
    TestStreams streams;

    // Act
    NOLINT_EXPECT_THROW(
      cli->Parse(argv, streams.Streams()), CmdLineArgumentsError);
    const auto err = streams.err.str();

    // Assert
    EXPECT_NE(err.find("Did you mean 'version'"), std::string::npos);
  }

} // namespace

} // namespace oxygen::clap
