//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/Types/Geometry.h>
#include <Oxygen/Core/Time/Types.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Core/Types/Ray.h>
#include <Oxygen/Input/Action.h>
#include <Oxygen/Input/ActionState.h>
#include <Oxygen/Input/ActionValue.h>
#include <Oxygen/Input/InputSnapshot.h>
#include <Oxygen/Replay/Recorder.h>
#include <Oxygen/Replay/Recording.h>
#include <Oxygen/Replay/RecordingFile.h>
#include <Oxygen/Serio/AtomicFile.h>
#include <Oxygen/Serio/Types.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::input::ActionInput;
using oxygen::input::ActionState;
using oxygen::input::ActionValue;
using oxygen::input::InputSnapshot;
using oxygen::input::MouseState;
using oxygen::replay::MakeRoom;
using oxygen::replay::ReadRecording;
using oxygen::replay::RecordedScene;
using oxygen::replay::Recorder;
using oxygen::replay::RecordingPacker;

using Input = std::shared_ptr<const InputSnapshot>;
using Inputs = std::vector<Input>;
using Bytes = std::vector<std::byte>;

constexpr auto kRoom = std::uint64_t { 1024U * 1024U };

constexpr auto kTickLength = std::chrono::nanoseconds { 16'666'667 };

auto SceneAt(const std::string& name, const std::size_t begin) -> RecordedScene
{
  return {
    .seed = 0xFEEDU + begin,
    .start = {
      .path = "/Content/Scenes/" + name + ".oscene",
      .given = "gold for " + name,
    },
    .begin = begin,
  };
}

auto MakeAction(const std::string& name, const ActionValue value) -> ActionInput
{
  auto action = ActionInput {};
  action.asset_key
    = oxygen::data::AssetKey::FromVirtualPath("/Content/" + name + ".oiact");
  action.name = name;
  action.value = value;
  return action;
}

//! What somebody does in a few ticks: nothing, a click with an aim, a stick
//! that is held, a list of actions that changes, and ticks without any input.
auto SomeTicks() -> Inputs
{
  const auto idle = std::make_shared<const InputSnapshot>(
    std::vector { MakeAction("Place", ActionValue { false }),
      MakeAction("Zoom", ActionValue { oxygen::Axis1D { .x = 0.0F } }) },
    MouseState {});

  auto click = MakeAction("Place", ActionValue { true });
  click.state = { .triggered = true, .completed = true };
  click.elapsed
    = oxygen::time::CanonicalDuration { std::chrono::milliseconds { 7 } };
  click.value_updated = true;
  click.transitions = {
    { .from_state = ActionState::kNone,
      .to_state = ActionState::kTriggered,
      .value_at_transition = ActionValue { true } },
    { .from_state = ActionState::kTriggered,
      .to_state = ActionState::kCompleted,
      .value_at_transition = ActionValue { false } },
  };
  const auto clicked = std::make_shared<const InputSnapshot>(
    std::vector {
      click, MakeAction("Zoom", ActionValue { oxygen::Axis1D { .x = 0.1F } }) },
    MouseState {
      .position = oxygen::SubPixelPosition { .x = 12.5F, .y = 700.25F },
      .is_over_ui = true,
      .ray = oxygen::Ray { .origin = { 1.0F, 2.0F, 3.0F },
        .direction = { 0.0F, 0.6F, -0.8F } },
    });

  const auto other_list = std::make_shared<const InputSnapshot>(
    std::vector { MakeAction(
      "Steer", ActionValue { oxygen::Axis2D { .x = -0.3F, .y = 0.7F } }) },
    MouseState {});
  return { nullptr, nullptr, idle, idle, idle, clicked, idle, other_list,
    other_list, nullptr, clicked, clicked };
}

//! The bytes that a snapshot takes when it is the only one: equal when all that
//! a game can ask of it is.
auto BytesOf(const Input& input) -> Bytes
{
  auto bytes = Bytes {};
  auto packer = RecordingPacker {};
  packer.Add(std::span { &input, 1U }, bytes);
  return bytes;
}

auto ExpectSame(const Inputs& expected, const Inputs& actual) -> void
{
  ASSERT_EQ(actual.size(), expected.size());
  for (auto i = std::size_t { 0U }; i < expected.size(); ++i) {
    EXPECT_EQ(BytesOf(actual[i]), BytesOf(expected[i])) << "tick " << i + 1U;
  }
}

auto ReadFile(const std::filesystem::path& path)
  -> oxygen::replay::ReadRecordingResult
{
  const auto bytes = oxygen::serio::ReadPublishedFile(
    path, oxygen::serio::ByteCount { kRoom });
  EXPECT_TRUE(bytes.has_value());
  auto result = ReadRecording(bytes->Bytes());
  EXPECT_TRUE(result.has_value());
  return std::move(result).value();
}

class RecorderTest : public ::testing::Test {
protected:
  RecorderTest()
    : folder_(std::filesystem::temp_directory_path() / "oxygen-recorder-test"
        / ::testing::UnitTest::GetInstance()->current_test_info()->name())
  {
    std::filesystem::remove_all(folder_);
  }
  ~RecorderTest() override
  {
    auto ignored = std::error_code {};
    std::filesystem::remove_all(folder_, ignored);
  }
  OXYGEN_MAKE_NON_COPYABLE(RecorderTest)
  OXYGEN_MAKE_NON_MOVABLE(RecorderTest)

  //! A file of this size, that was changed so many hours ago.
  auto MakeFile(const std::string_view name, const std::size_t size,
    const int hours_ago) const -> std::filesystem::path
  {
    std::filesystem::create_directories(folder_);
    const auto path = folder_ / name;
    std::ofstream(path, std::ios::binary) << std::string(size, 'x');
    std::filesystem::last_write_time(path,
      std::filesystem::file_time_type::clock::now()
        - std::chrono::hours { hours_ago });
    return path;
  }

  std::filesystem::path folder_;
};

//=== The file ===-----------------------------------------------------------//

NOLINT_TEST(RecordingFileTest, GivesBackWhatWasPacked)
{
  const auto ticks = SomeTicks();
  // However they are cut into parts, the ticks are the same.
  for (const auto size :
    { std::size_t { 1U }, std::size_t { 5U }, ticks.size() }) {
    auto bytes = Bytes {};
    RecordingPacker::Begin(kTickLength, bytes);
    auto packer = RecordingPacker {};
    for (auto at = std::size_t { 0U }; at < ticks.size(); at += size) {
      packer.Add(
        std::span { ticks }.subspan(at, std::min(size, ticks.size() - at)),
        bytes);
    }

    const auto read = ReadRecording(bytes);

    ASSERT_TRUE(read.has_value()) << read.error();
    EXPECT_FALSE(read->is_cut_off);
    EXPECT_EQ(read->recording.tick_length, kTickLength);
    ExpectSame(ticks, read->recording.ticks);
  }
}

//! After a crash, a file can end anywhere.
NOLINT_TEST(RecordingFileTest, ReadsAllWholePartsOfAFileThatIsCutOff)
{
  const auto ticks = SomeTicks();
  auto bytes = Bytes {};
  RecordingPacker::Begin(kTickLength, bytes);
  const auto beginning = bytes.size();
  auto packer = RecordingPacker {};
  auto ends = std::vector<std::size_t> {};
  for (const auto& tick : ticks) {
    packer.Add(std::span { &tick, 1U }, bytes);
    ends.push_back(bytes.size());
  }

  for (auto size = std::size_t { 0U }; size < bytes.size(); ++size) {
    const auto read = ReadRecording(std::span { bytes }.first(size));

    ASSERT_EQ(read.has_value(), size >= beginning) << size << " bytes";
    if (read) {
      const auto whole = std::ranges::count_if(
        ends, [size](const std::size_t end) -> bool { return end <= size; });
      EXPECT_EQ(std::ssize(read->recording.ticks), whole) << size << " bytes";
    }
  }
}

NOLINT_TEST(RecordingFileTest, StopsBeforeADamagedPart)
{
  const auto ticks = SomeTicks();
  auto bytes = Bytes {};
  RecordingPacker::Begin(kTickLength, bytes);
  auto packer = RecordingPacker {};
  packer.Add(std::span { ticks }.first(4U), bytes);
  const auto end_of_first = bytes.size();
  packer.Add(std::span { ticks }.subspan(4U), bytes);
  bytes[end_of_first + 20U] ^= std::byte { 0x10 };

  const auto read = ReadRecording(bytes);

  ASSERT_TRUE(read.has_value());
  EXPECT_TRUE(read->is_cut_off);
  ExpectSame({ ticks.begin(), ticks.begin() + 4 }, read->recording.ticks);
}

NOLINT_TEST(RecordingFileTest, RefusesWhatIsNoRecording)
{
  EXPECT_FALSE(ReadRecording(Bytes(64U, std::byte { 7 })).has_value());
  EXPECT_FALSE(ReadRecording({}).has_value());
}

//! To look around is not to play, and neither is a stick that moves all the
//! time.
NOLINT_TEST(RecordingTest, ListsWhatTheRulesAskedForAndWasPressed)
{
  auto recording = oxygen::replay::Recording {};
  const auto press = [](const std::string& name, const ActionValue value) {
    auto action = MakeAction(name, value);
    action.transitions = { {
      .from_state = ActionState::kNone,
      .to_state = ActionState::kOngoing,
      .value_at_transition = value,
    } };
    return action;
  };
  const auto stick = ActionValue { oxygen::Axis2D { .x = 0.5F, .y = 0.0F } };
  recording.ticks = { nullptr,
    std::make_shared<const InputSnapshot>(
      std::vector { press("Place", ActionValue { true }),
        press("HoldLook", ActionValue { true }), press("Steer", stick) },
      MouseState {}) };
  const auto names = [&recording]() -> std::vector<std::string> {
    auto found = std::vector<std::string> {};
    for (const auto& action : oxygen::replay::ListActions(recording)) {
      EXPECT_EQ(action.tick, 2U);
      found.push_back(action.name);
    }
    return found;
  };

  EXPECT_EQ(names(), (std::vector<std::string> { "Place", "HoldLook" }))
    << "nobody knows the rules";
  recording.actions_of_rules
    = { MakeAction("Place", {}).asset_key, MakeAction("Steer", {}).asset_key };
  EXPECT_EQ(names(), (std::vector<std::string> { "Place" }));
}

//=== The recorder ===-------------------------------------------------------//

//! Somebody plays from the level into the cave and on to the city.
NOLINT_TEST_F(RecorderTest, KeepsAllScenesOfASessionInOneFile)
{
  const auto some = SomeTicks();
  const auto path = folder_ / "session.orec";
  const auto scenes = std::vector {
    SceneAt("Level", 0U),
    SceneAt("Cave", 130U),
    SceneAt("City", 135U),
  };
  auto played = Inputs {};
  {
    auto recorder
      = Recorder { { .path = path, .max_folder_bytes = kRoom }, kTickLength };
    for (auto i = std::size_t { 0U }; i < 200U; ++i) {
      for (const auto& scene : scenes) {
        if (scene.begin == i) {
          recorder.BeginScene(scene);
        }
      }
      played.push_back(some[i % some.size()]);
      recorder.Add(played.back());
    }
  }

  const auto read = ReadFile(path);
  ExpectSame(played, read.recording.ticks);
  ASSERT_EQ(read.recording.scenes.size(), scenes.size());
  for (auto i = std::size_t { 0U }; i < scenes.size(); ++i) {
    EXPECT_EQ(read.recording.scenes[i].start.path, scenes[i].start.path);
    EXPECT_EQ(read.recording.scenes[i].start.given, scenes[i].start.given);
    EXPECT_EQ(read.recording.scenes[i].seed, scenes[i].seed);
    EXPECT_EQ(read.recording.scenes[i].begin, scenes[i].begin);
  }
}

//! Who takes over after an hour hands over all of it at once.
NOLINT_TEST_F(RecorderTest, TakesManyScenesAtOnce)
{
  constexpr auto kScenes = 500U;
  const auto path = folder_ / "session.orec";
  {
    auto recorder
      = Recorder { { .path = path, .max_folder_bytes = kRoom }, kTickLength };
    for (auto i = 0U; i < kScenes; ++i) {
      recorder.BeginScene(SceneAt("Cave", i * 12U));
      recorder.AddAll(SomeTicks());
    }
    EXPECT_FALSE(recorder.Failure().has_value());
  }

  const auto read = ReadFile(path);
  EXPECT_EQ(read.recording.scenes.size(), kScenes);
  EXPECT_EQ(read.recording.ticks.size(), kScenes * SomeTicks().size());
}

NOLINT_TEST_F(RecorderTest, WritesTheWholeSession)
{
  const auto some = SomeTicks();
  auto played = Inputs {};
  const auto path = folder_ / "session.orec";
  {
    auto recorder
      = Recorder { { .path = path, .max_folder_bytes = kRoom }, kTickLength };
    // More than one batch, and the last one is not full.
    for (auto i = 0U; i < 200U; ++i) {
      played.push_back(some[i % some.size()]);
      recorder.Add(played.back());
    }
    recorder.Finish();
    recorder.Add(some[2]); // The session is over.
  }

  const auto read = ReadFile(path);
  EXPECT_FALSE(read.is_cut_off);
  ExpectSame(played, read.recording.ticks);
}

//! The game goes on, and hears of it once.
NOLINT_TEST_F(RecorderTest, EndsWhenItsFileCannotBeMade)
{
  // There is a file where its folder should be.
  const auto blocked = MakeFile("not-a-folder", 1U, 0);
  auto recorder = Recorder {
    { .path = blocked / "session.orec", .max_folder_bytes = kRoom }, kTickLength
  };
  recorder.Finish();
  while (!recorder.IsClosed()) {
    std::this_thread::yield();
  }

  EXPECT_TRUE(recorder.Failure().has_value());
  recorder.Add(nullptr);
}

//! Somebody wants to keep it while it is still written, or long after that.
NOLINT_TEST_F(RecorderTest, MovesWhatIsKeptWhenItsFileIsClosed)
{
  const auto path = folder_ / "session.orec";
  const auto kept = folder_ / "kept" / "best.orec";
  const auto later = folder_ / "kept" / "better.orec";
  auto recorder
    = Recorder { { .path = path, .max_folder_bytes = kRoom }, kTickLength };
  const auto played = SomeTicks();
  const auto of_rules
    = std::vector { MakeAction("Place", ActionValue { false }).asset_key };
  recorder.AddAll(played);
  recorder.NoteActionsOfRules(of_rules);
  recorder.Keep(kept);
  recorder.AddAll(played);
  EXPECT_EQ(recorder.Path(), path);
  recorder.Finish();
  while (!recorder.IsClosed()) {
    std::this_thread::yield();
  }

  EXPECT_EQ(recorder.Path(), kept);
  EXPECT_FALSE(exists(path));
  const auto read = ReadFile(kept).recording;
  EXPECT_EQ(read.ticks.size(), played.size() * 2U);
  EXPECT_EQ(read.actions_of_rules, of_rules);
  recorder.Keep(later);
  EXPECT_EQ(recorder.Path(), later);
  EXPECT_TRUE(exists(later));
  EXPECT_TRUE(recorder.TakeNews().empty()) << "nothing has gone wrong";
}

//! What it has written until then can be read.
NOLINT_TEST_F(RecorderTest, EndsWhenItAloneNeedsAllTheRoom)
{
  const auto path = folder_ / "session.orec";
  auto recorder
    = Recorder { { .path = path, .max_folder_bytes = 200U }, kTickLength };
  const auto some = SomeTicks();
  for (auto i = 0U; i < 6'000U && !recorder.IsClosed(); ++i) {
    recorder.Add(some[i % some.size()]);
  }
  recorder.Finish();
  while (!recorder.IsClosed()) {
    std::this_thread::yield();
  }

  EXPECT_TRUE(recorder.Failure().has_value());
  EXPECT_FALSE(ReadFile(path).recording.ticks.empty());
}

//=== The folder ===---------------------------------------------------------//

NOLINT_TEST_F(RecorderTest, DeletesTheOldestUntilTheRestFits)
{
  const auto oldest = MakeFile("a.orec", 400U, 9);
  const auto older = MakeFile("b.orec", 400U, 8);
  const auto old = MakeFile("c.orec", 400U, 7);
  const auto present = MakeFile("present.orec", 400U, 10);
  const auto other = MakeFile("notes.txt", 4'000U, 11);

  EXPECT_EQ(MakeRoom(folder_, 900U, present), 800U);

  EXPECT_FALSE(exists(oldest));
  EXPECT_FALSE(exists(older));
  EXPECT_TRUE(exists(old));
  EXPECT_TRUE(exists(present));
  EXPECT_TRUE(exists(other)) << "it is not a recording";
}

//! Another copy of the game records too.
NOLINT_TEST_F(RecorderTest, KeepsARecordingThatIsBeingWritten)
{
  const auto path = folder_ / "other.orec";
  auto other
    = Recorder { { .path = path, .max_folder_bytes = kRoom }, kTickLength };
  while (other.WrittenBytes() == 0U) {
    std::this_thread::yield();
  }

  MakeRoom(folder_, 0U, folder_ / "present.orec");

  EXPECT_TRUE(exists(path));
}

} // namespace
