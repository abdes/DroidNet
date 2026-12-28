//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <ios>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <asio/steady_timer.hpp>
#include <nlohmann/json.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Config/PathFinder.h>
#include <Oxygen/Config/PlatformConfig.h>
#include <Oxygen/Control/CommandDispatcher.h>
#include <Oxygen/Control/test/TestEngine.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Host/Internal/ISnapshotSource.h>
#include <Oxygen/Host/Internal/PngEncoder.h>
#include <Oxygen/Host/Internal/SnapshotCommand.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Nursery.h>
#include <Oxygen/OxCo/Run.h>
#include <Oxygen/OxCo/asio.h>
#include <Oxygen/Platform/Platform.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/TempDirTest.h>
#include <Oxygen/Testing/TestPathFinder.h>

namespace {

using namespace std::chrono_literals;
using nlohmann::json;
using oxygen::observer_ptr;
using oxygen::Platform;
using oxygen::PlatformConfig;
using oxygen::WorkspaceFolder;
using oxygen::co::Co;
using oxygen::commands::CommandResult;
using oxygen::commands::ExecutionStatus;
using oxygen::control::CommandDispatcher;
using oxygen::control::testing::TestEngine;
using oxygen::host::ISnapshotSource;
using oxygen::host::RgbaImage;
using oxygen::host::Snapshot;
using oxygen::host::SnapshotCommand;
using oxygen::host::SnapshotRequest;

//! Gives a small image of frame 571 of the view "Main", at once unless told
//! otherwise.
class FakeSnapshotSource final : public ISnapshotSource {
public:
  static constexpr auto kWidth = std::uint32_t { 3U };
  static constexpr auto kHeight = std::uint32_t { 2U };
  static constexpr auto kFrame = std::uint64_t { 571U };

  auto Take(SnapshotRequest request) -> std::shared_ptr<Snapshot> override
  {
    requests.push_back(std::move(request));
    auto snapshot = std::make_shared<Snapshot>();
    snapshot->failure = failure;
    snapshot->view = "Main";
    snapshot->frame = oxygen::frame::SequenceNumber { kFrame };
    snapshot->image = {
      .bytes = std::vector(
        std::size_t { kWidth } * kHeight * RgbaImage::kBytesPerPixel,
        std::byte { 0x7F }),
      .width = kWidth,
      .height = kHeight,
    };
    if (is_ready) {
      snapshot->done.Trigger();
    }
    last = snapshot;
    return snapshot;
  }

  //! What the images fail with; empty for images that are there.
  std::string failure;
  bool is_ready { true };
  std::vector<SnapshotRequest> requests;
  std::shared_ptr<Snapshot> last;
};

//! Runs `host.snapshot` as a remote client does, in a workspace of the test.
class SnapshotCommandTest : public oxygen::testing::TempDirTest {
protected:
  SnapshotCommandTest() { command_.Register(engine_.GetCommands()); }

  //! Runs the command to its end. `while_waiting` is called once, after the
  //! image was asked for.
  auto Run(const json& arguments,
    const std::function<void()>& while_waiting = {}) -> CommandResult
  {
    auto invocation
      = engine_.GetCommands().BindJson(SnapshotCommand::kName, arguments);
    if (!invocation) {
      return invocation.error();
    }
    auto result = std::optional<CommandResult> {};
    oxygen::co::Run(platform_->Async().IoContext(), [&] -> Co<> {
      OXCO_WITH_NURSERY(n)
      {
        co_await n.Start(&CommandDispatcher::ActivateAsync, &dispatcher_);
        n.Start(
          [&] -> Co<> { result = co_await dispatcher_.Run(*invocation, {}); });
        constexpr auto kMostFrames = std::uint64_t { 5000U };
        for (std::uint64_t frame = 1U; !result && frame < kMostFrames;
          ++frame) {
          co_await LoopTurn();
          dispatcher_.OnFrameStart(
            oxygen::frame::SequenceNumber { frame }, true);
          if (constexpr auto kLater = std::uint64_t { 5U };
            frame == kLater && while_waiting) {
            EXPECT_FALSE(result.has_value());
            while_waiting();
          }
        }
        co_return oxygen::co::kCancel;
      };
    });
    EXPECT_TRUE(result.has_value()) << "the command did not reply";
    return result.value_or(CommandResult {});
  }

  [[nodiscard]] auto Captures() const -> std::filesystem::path
  {
    return engine_.GetPathFinder().Workspace().Folder(
      WorkspaceFolder::kCaptures);
  }

  static auto IsPng(const std::filesystem::path& path) -> bool
  {
    auto file = std::ifstream(path, std::ios::binary);
    auto signature = std::string(4U, '\0');
    file.read(signature.data(), 4);
    return signature == "\x89PNG";
  }

  auto Source() -> FakeSnapshotSource& { return source_; }

private:
  auto LoopTurn() -> Co<>
  {
    auto timer = asio::steady_timer(platform_->Async().IoContext(), 1ms);
    co_await timer.async_wait(oxygen::co::asio_awaitable);
  }

  std::shared_ptr<Platform> platform_
    = std::make_shared<Platform>(PlatformConfig { .headless = true });
  TestEngine engine_ { oxygen::testing::MakeTestPathFinder(TempDir()) };
  CommandDispatcher dispatcher_ {
    observer_ptr<oxygen::IAsyncEngine> { &engine_ }, {}
  };
  FakeSnapshotSource source_;
  SnapshotCommand command_ {
    engine_.GetPathFinder().Workspace(),
    platform_,
    observer_ptr<ISnapshotSource> { &source_ },
  };
};

NOLINT_TEST_F(SnapshotCommandTest, ANameIsAFileInTheCaptures)
{
  const auto result = Run({ { "path", "crane.png" } });

  ASSERT_EQ(result.status, ExecutionStatus::kOk) << result.error;
  EXPECT_EQ(result.data.at("path"), (Captures() / "crane.png").string());
  EXPECT_TRUE(IsPng(Captures() / "crane.png"));
}

NOLINT_TEST_F(SnapshotCommandTest, AFullPathIsThatFile)
{
  const auto path = TempDir() / "elsewhere" / "crane.png";

  const auto result = Run({ { "path", path.string() } });

  ASSERT_EQ(result.status, ExecutionStatus::kOk) << result.error;
  EXPECT_EQ(result.data.at("path"), path.string());
  EXPECT_TRUE(IsPng(path));
}

//! Two images of the same frame, one right after the other, are two files.
NOLINT_TEST_F(SnapshotCommandTest, WithoutANameEveryImageHasANewFile)
{
  const auto first = Run(json::object());
  const auto second = Run(json::object());

  ASSERT_EQ(first.status, ExecutionStatus::kOk) << first.error;
  ASSERT_EQ(second.status, ExecutionStatus::kOk) << second.error;
  EXPECT_NE(first.data.at("path"), second.data.at("path"));
  for (const auto& result : { first, second }) {
    const auto path
      = std::filesystem::path(result.data.at("path").get<std::string>());
    EXPECT_EQ(path.parent_path(), Captures());
    EXPECT_TRUE(IsPng(path));
  }
}

NOLINT_TEST_F(SnapshotCommandTest, AFileWithTheNameIsReplaced)
{
  std::filesystem::create_directories(Captures());
  std::ofstream(Captures() / "crane.png") << "an old picture";

  EXPECT_EQ(Run({ { "path", "crane.png" } }).status, ExecutionStatus::kOk);

  EXPECT_TRUE(IsPng(Captures() / "crane.png"));
}

NOLINT_TEST_F(SnapshotCommandTest, TheReplySaysWhatTheImageShows)
{
  const auto result = Run({ { "view", "Mirror" } });

  ASSERT_EQ(Source().requests.size(), 1U);
  EXPECT_EQ(Source().requests.front().view, "Mirror");
  EXPECT_EQ(Source().requests.front().mode, "shown");
  EXPECT_EQ(result.data.at("view"), "Main");
  EXPECT_EQ(result.data.at("mode"), "shown");
  EXPECT_EQ(result.data.at("frame"), FakeSnapshotSource::kFrame);
  EXPECT_EQ(result.data.at("width"), FakeSnapshotSource::kWidth);
  EXPECT_EQ(result.data.at("height"), FakeSnapshotSource::kHeight);
}

//! The reply waits for the image, and comes when the file is there.
NOLINT_TEST_F(SnapshotCommandTest, TheReplyComesWithTheFile)
{
  Source().is_ready = false;

  const auto result = Run({ { "path", "crane.png" } }, [this] -> void {
    EXPECT_FALSE(std::filesystem::exists(Captures() / "crane.png"));
    Source().last->done.Trigger();
  });

  EXPECT_EQ(result.status, ExecutionStatus::kOk) << result.error;
  EXPECT_TRUE(IsPng(Captures() / "crane.png"));
}

//! What cannot be saved is refused before an image is taken.
NOLINT_TEST_F(SnapshotCommandTest, APathThatBeginsNowhereIsRefused)
{
  const auto result = Run({ { "path", "../crane.png" } });

  EXPECT_EQ(result.status, ExecutionStatus::kInvalidArguments);
  EXPECT_TRUE(result.error.contains(Captures().string()));
  EXPECT_TRUE(Source().requests.empty());
}

NOLINT_TEST_F(SnapshotCommandTest, AnUnknownModeIsRefused)
{
  const auto result = Run({ { "mode", "no-such-mode" } });

  EXPECT_EQ(result.status, ExecutionStatus::kInvalidArguments);
  EXPECT_TRUE(Source().requests.empty());
}

NOLINT_TEST_F(SnapshotCommandTest, WithoutAnImageTheReplySaysWhy)
{
  Source().failure = "there is no view 'Mirror'";

  const auto result = Run({ { "path", "crane.png" } });

  EXPECT_EQ(result.status, ExecutionStatus::kError);
  EXPECT_EQ(result.error, Source().failure);
  EXPECT_FALSE(std::filesystem::exists(Captures() / "crane.png"));
}

NOLINT_TEST_F(SnapshotCommandTest, AFileThatCannotBeWrittenIsNamed)
{
  // A file is where the folder of the captures has to be.
  std::ofstream(Captures()) << "not a folder";

  const auto result = Run({ { "path", "crane.png" } });

  EXPECT_EQ(result.status, ExecutionStatus::kError);
  EXPECT_TRUE(result.error.contains((Captures() / "crane.png").string()));
}

} // namespace
