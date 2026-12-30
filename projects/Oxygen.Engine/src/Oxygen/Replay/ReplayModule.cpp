//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <future>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Commands/Params.h>
#include <Oxygen/Config/Workspace.h>
#include <Oxygen/Console/CVar.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Engine/IAsyncEngine.h>
#include <Oxygen/Input/InputSnapshot.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Replay/Recorder.h>
#include <Oxygen/Replay/Recording.h>
#include <Oxygen/Replay/RecordingFile.h>
#include <Oxygen/Replay/ReplayModule.h>
#include <Oxygen/Serio/AtomicFile.h>
#include <Oxygen/Serio/Types.h>

namespace oxygen::replay {

using commands::CommandArgs;
using commands::CommandAvailability;
using commands::CommandContext;
using commands::CommandParam;
using commands::CommandResult;
using commands::ExecutionStatus;
using commands::ParamType;
using commands::ParamValue;

namespace {

  using Mode = ReplayModule::Mode;
  using SessionState = IAsyncEngine::SessionState;

  constexpr auto kRecordSessions
    = std::string_view { "replay.record_sessions" };
  constexpr auto kMaxDisk = std::string_view { "replay.max_disk_mb" };
  constexpr auto kShowTimeline = std::string_view { "replay.show_timeline" };

  constexpr auto kKibibyte = std::uint64_t { 1024U };
  constexpr auto kMebibyte = kKibibyte * 1024U;
  constexpr auto kUsualMaxDisk = std::int64_t { 1024 };

  constexpr auto kSlowest = 0.1;
  //! At 60 pictures a second, a frame can run as many ticks.
  constexpr auto kFastest = 4.0;

  constexpr auto NameOf(const Mode mode) -> std::string_view
  {
    switch (mode) {
    case Mode::kIdle:
      return "idle";
    case Mode::kRecording:
      return "recording";
    case Mode::kWatching:
      return "watching";
    }
    return {};
  }

  //! Whatever the size of a recording, there is room for it in memory: the
  //! limit for the folder is far below that.
  auto ReadFile(const std::filesystem::path& path)
    -> Result<ReadRecordingResult, std::string>
  {
    const auto bytes = serio::ReadPublishedFile(
      path, serio::ByteCount { std::numeric_limits<std::int64_t>::max() });
    if (!bytes) {
      return Err(bytes.error().message());
    }
    return ReadRecording(bytes->Bytes());
  }

  auto Fail(std::string why) -> CommandResult
  {
    return CommandResult::Failure(ExecutionStatus::kError, std::move(why));
  }

  //! `1:20` and `80` are a moment; `+10` and `-10` are counted from now.
  auto ParseTime(std::string_view text, const double now)
    -> std::optional<double>
  {
    const auto is_relative
      = !text.empty() && (text.front() == '+' || text.front() == '-');
    const auto sign = !text.empty() && text.front() == '-' ? -1.0 : 1.0;
    if (is_relative) {
      text.remove_prefix(1U);
    }
    auto seconds = 0.0;
    while (true) {
      const auto colon = text.find(':');
      const auto part = text.substr(0U, colon);
      auto value = 0.0;
      const auto* const end = part.data() + part.size();
      const auto parsed = std::from_chars(part.data(), end, value);
      if (parsed.ec != std::errc {} || parsed.ptr != end || value < 0.0) {
        return std::nullopt;
      }
      constexpr auto kSixty = 60.0;
      seconds = (seconds * kSixty) + value;
      if (colon == std::string_view::npos) {
        break;
      }
      text.remove_prefix(colon + 1U);
    }
    return is_relative ? std::max(0.0, now + (sign * seconds)) : seconds;
  }

  auto TextParam(const std::string_view name, const std::string_view help)
    -> CommandParam
  {
    return {
      .name = std::string { name },
      .type = ParamType::kString,
      .help = std::string { help },
      .default_value = ParamValue { std::string {} },
    };
  }

} // namespace

ReplayModule::ReplayModule(Config config)
  : config_(std::move(config))
{
  CHECK_F(config_.play != nullptr, "somebody has to play the scene again");
  CHECK_F(config_.present_scene != nullptr, "a recording names its scene");
}

ReplayModule::~ReplayModule() = default;

auto ReplayModule::OnAttached(const observer_ptr<IAsyncEngine> engine) noexcept
  -> bool
{
  engine_ = engine;
  return true;
}

//=== What is shown ===------------------------------------------------------//

auto ReplayModule::GetPrepared() const noexcept -> float
{
  if (mode_ != Mode::kWatching || !watched_scene_) {
    return 0.0F;
  }
  const auto begin = watched_.scenes[first_scene_].begin;
  if (ticks_ >= watch_from_ || watch_from_ <= begin) {
    return 1.0F;
  }
  return static_cast<float>(ticks_ - std::min(begin, ticks_))
    / static_cast<float>(watch_from_ - begin);
}

auto ReplayModule::CanWatch() const noexcept -> bool
{
  return mode_ != Mode::kWatching && next_ == Next::kNothing
    && recorder_ != nullptr;
}

auto ReplayModule::TakeNews() -> std::vector<std::string>
{
  return std::exchange(news_, {});
}

auto ReplayModule::ShowsTimeline() const noexcept -> bool
{
  auto is_shown = true;
  if (console_ != nullptr) {
    static_cast<void>(console_->TryGetCVarValue(kShowTimeline, is_shown));
  }
  return is_shown;
}

auto ReplayModule::SecondsOf(const std::size_t ticks) const -> double
{
  return std::chrono::duration<double>(tick_length_).count()
    * static_cast<double>(ticks);
}

//=== What can be asked ===--------------------------------------------------//

auto ReplayModule::RegisterConsoleBindings(
  const observer_ptr<console::Console> console) noexcept -> void
{
  console_ = console;
  static_cast<void>(console->RegisterCVar({
    .name = std::string { kRecordSessions },
    .help = "Record each session of the game. Counts from the next one",
    .default_value = true,
    .flags = console::CVarFlags::kArchive,
  }));
  static_cast<void>(console->RegisterCVar({
    .name = std::string { kMaxDisk },
    .help = "How much all recordings may take, in MiB; the oldest ones go. "
            "Those that were kept do not count. Counts from the next session",
    .default_value = kUsualMaxDisk,
    .flags = console::CVarFlags::kArchive,
    .min_value = 1.0,
  }));
  static_cast<void>(console->RegisterCVar({
    .name = std::string { kShowTimeline },
    .help = "Show the line of time while a game is watched",
    .default_value = true,
    .flags = console::CVarFlags::kArchive,
  }));
}

auto ReplayModule::RegisterCommands(
  const observer_ptr<commands::CommandRegistry> registry) noexcept -> void
{
  const auto while_mode = [this](const Mode mode, std::string reason) {
    return [this, mode, reason = std::move(reason)](
             const CommandContext&) -> CommandAvailability {
      return { .enabled = mode_ == mode, .reason = reason };
    };
  };
  try {
    static_cast<void>(registry->Register({
      .name = "replay.watch",
      .label = "Replay",
      .help = "Play this game again, from its beginning up to now; or a "
              "recording, by its name",
      .params = { TextParam("file", "The name of a recording") },
      .handler = [this](const CommandArgs& args, const CommandContext&)
        -> CommandResult { return Watch(args.GetString("file")); },
    }));
    static_cast<void>(registry->Register({
      .name = "replay.take_over",
      .label = "Take Over",
      .help = "End the replay, and go on playing from this moment",
      .availability = while_mode(Mode::kWatching, "nobody watches a replay"),
      .handler = [this](const CommandArgs&, const CommandContext&)
        -> CommandResult { return TakeOver(); },
    }));
    static_cast<void>(registry->Register({
      .name = "replay.seek",
      .label = "Go to",
      .help = "Go to a moment of the replay, such as 1:20, +10 or -10",
      .params = { TextParam("time", "Minutes and seconds, or seconds") },
      .availability = while_mode(Mode::kWatching, "nobody watches a replay"),
      .handler = [this](const CommandArgs& args, const CommandContext&)
        -> CommandResult { return Seek(args.GetString("time")); },
    }));
    static_cast<void>(registry->Register({
      .name = "replay.speed",
      .label = "Speed",
      .help = "How fast the replay goes, from 0.1 to 4; 1 is as it was",
      .params = { {
        .name = "factor",
        .type = ParamType::kDouble,
        .help = "0.5 is half as fast",
        .default_value = ParamValue { 1.0 },
        .min_value = kSlowest,
        .max_value = kFastest,
      } },
      .availability = while_mode(Mode::kWatching, "nobody watches a replay"),
      .handler = [this](const CommandArgs& args, const CommandContext&)
        -> CommandResult { return SetSpeed(args.GetDouble("factor")); },
    }));
    static_cast<void>(registry->Register({
      .name = "replay.keep",
      .label = "Keep the Recording",
      .help = "This recording is never deleted to make room",
      .params
      = { TextParam("name", "Its name; the time of the game if empty") },
      .handler = [this](const CommandArgs& args, const CommandContext&)
        -> CommandResult { return Keep(args.GetString("name")); },
    }));
    static_cast<void>(registry->Register({
      .name = "replay.list",
      .label = "Recordings",
      .help = "All recordings, the newest first",
      .handler = [this](const CommandArgs&,
                   const CommandContext&) -> CommandResult { return List(); },
    }));
    static_cast<void>(registry->Register({
      .name = "replay.delete",
      .label = "Delete a Recording",
      .help = "Delete a recording, also one that was kept",
      .params = { TextParam("file", "Its name") },
      .handler = [this](const CommandArgs& args, const CommandContext&)
        -> CommandResult { return Delete(args.GetString("file")); },
    }));
    static_cast<void>(registry->Register({
      .name = "replay.clean",
      .label = "Delete All Recordings",
      .help = "Delete all recordings but the present one and those that were "
              "kept",
      .handler = [this](const CommandArgs&,
                   const CommandContext&) -> CommandResult { return Clean(); },
    }));
    static_cast<void>(registry->Register({
      .name = "replay.state",
      .label = "Replay State",
      .help = "Whether the game is recorded or watched, and in which file",
      .handler = [this](const CommandArgs&, const CommandContext&)
        -> CommandResult { return DescribeState(); },
    }));
  } catch (const std::exception& ex) {
    LOG_F(ERROR, "{}: command registration failed: {}", GetName(), ex.what());
  }
}

auto ReplayModule::Find(const std::string& file) const
  -> Result<std::filesystem::path, std::string>
{
  if (file.empty()) {
    return Err(std::string { "it needs the name of a recording" });
  }
  auto name = std::filesystem::path { file };
  if (name.extension() != kRecordingEnding) {
    name += kRecordingEnding;
  }
  for (const auto folder :
    { WorkspaceFolder::kKeptRecordings, WorkspaceFolder::kRecordings }) {
    auto path = config_.workspace.PathOf(folder, name);
    if (!path) {
      return path;
    }
    auto error = std::error_code {};
    if (std::filesystem::is_regular_file(*path, error)) {
      return path;
    }
  }
  return Err(fmt::format("there is no recording '{}'", file));
}

auto ReplayModule::Watch(const std::string& file) -> CommandResult
{
  if (next_ != Next::kNothing) {
    return Fail("a replay is being prepared already");
  }
  if (!file.empty()) {
    auto path = Find(file);
    if (!path) {
      return Fail(path.error());
    }
    file_ = recorder_ != nullptr && *path == recorder_->Path()
      ? std::filesystem::path {}
      : std::move(path).value();
  } else if (recorder_ != nullptr) {
    file_.clear();
  } else {
    return Fail("nothing was recorded");
  }
  LeaveSpeed();
  speed_ = 1.0;
  next_ = Next::kReading;
  engine_->EndSession();
  const auto shown = file_.empty() ? recorder_->Path() : file_;
  return CommandResult::Success(fmt::format("watching '{}'", shown.string()),
    { { "file", shown.string() } });
}

auto ReplayModule::TakeOver() -> CommandResult
{
  if (IsPreparing()) {
    return Fail("the replay is being prepared");
  }
  not_heard_yet_ = std::static_pointer_cast<const input::InputSnapshot>(
    context_->GetInputSnapshot());
  LOG_F(INFO, "Somebody goes on from tick {} of the replay", ticks_);
  GoOn(*context_);
  return CommandResult::Success(
    fmt::format("the game goes on from tick {}", ticks_));
}

auto ReplayModule::Seek(const std::string& time) -> CommandResult
{
  const auto seconds = ParseTime(time, SecondsOf(ticks_));
  if (!seconds) {
    return Fail(fmt::format("'{}' is no time; try 1:20, 80, +10 or -10", time));
  }
  const auto last = static_cast<double>(watched_.ticks.size());
  return SeekTo(
    static_cast<std::size_t>(std::min(last, *seconds / SecondsOf(1U))));
}

/*!
 A game cannot be played in reverse, and it need not be played from its
 beginning: a scene has its dice and what was given to it. So the replay begins
 anew in the scene of that moment, and runs up to it from there. In the scene
 that is played, it only runs ahead.
*/
auto ReplayModule::SeekTo(const std::size_t tick) -> CommandResult
{
  if (mode_ != Mode::kWatching || IsPreparing()) {
    return Fail("nobody watches a replay, or it is being prepared");
  }
  // The last tick is never skipped, so there is always something to see.
  watch_from_ = std::min(tick, watched_.ticks.size() - 1U);
  const auto after = std::ranges::upper_bound(
    watched_.scenes, watch_from_, {}, &RecordedScene::begin);
  const auto scene
    = static_cast<std::size_t>(after - watched_.scenes.begin()) - 1U;
  if (scene == watched_scene_ && watch_from_ >= ticks_) {
    engine_->SetRunsAhead(true);
  } else {
    first_scene_ = scene;
    next_ = Next::kWatching;
    engine_->EndSession();
  }
  return CommandResult::Success(fmt::format("going to tick {}", watch_from_));
}

auto ReplayModule::SetSpeed(const double speed) -> CommandResult
{
  if (mode_ != Mode::kWatching) {
    return Fail("nobody watches a replay");
  }
  speed_ = std::clamp(speed, kSlowest, kFastest);
  engine_->SetTimeScale(speed_);
  return CommandResult::Success(fmt::format("{:g} times as fast", speed_));
}

//! A game may have a speed of its own, so only what was changed is undone.
auto ReplayModule::LeaveSpeed() -> void
{
  if (speed_ != 1.0) {
    engine_->SetTimeScale(1.0);
  }
}

//=== The files ===----------------------------------------------------------//

/*!
 The file is moved when nobody writes it any more. What is watched is that
 already.
*/
auto ReplayModule::Keep(const std::string& name) -> CommandResult
{
  const auto is_watching = mode_ == Mode::kWatching;
  if (!is_watching && recorder_ == nullptr) {
    return Fail("nothing was recorded");
  }
  const auto present = is_watching ? file_ : recorder_->Path();
  const auto folder
    = config_.workspace.Folder(WorkspaceFolder::kKeptRecordings);
  if (present.parent_path() == folder) {
    return Fail("this recording is kept already");
  }
  auto file
    = name.empty() ? present.filename() : std::filesystem::path { name };
  if (file.extension() != kRecordingEnding) {
    file += kRecordingEnding;
  }
  auto path = config_.workspace.PathOf(WorkspaceFolder::kKeptRecordings, file);
  if (!path) {
    return Fail(path.error());
  }
  auto error = std::error_code {};
  if (std::filesystem::exists(*path, error)) {
    return Fail(fmt::format("there is a '{}' already", file.stem().string()));
  }
  const auto is_of_recorder
    = recorder_ != nullptr && present == recorder_->Path();
  if (is_of_recorder) {
    recorder_->Keep(*path);
  } else {
    std::filesystem::create_directories(folder, error);
    std::filesystem::rename(present, *path, error);
    if (error) {
      return Fail(fmt::format("it cannot be kept: {}", error.message()));
    }
  }
  if (is_watching) {
    file_ = is_of_recorder ? recorder_->Path() : *path;
  }
  news_.push_back(
    fmt::format("This recording is kept as '{}'.", file.stem().string()));
  return CommandResult::Success(
    fmt::format("this recording is kept as '{}'", path->string()),
    { { "file", path->string() } });
}

auto ReplayModule::Delete(const std::string& file) -> CommandResult
{
  const auto path = Find(file);
  if (!path) {
    return Fail(path.error());
  }
  auto error = std::error_code {};
  std::filesystem::remove(*path, error);
  if (error) {
    return Fail(
      fmt::format("cannot delete '{}': {}", path->string(), error.message()));
  }
  return CommandResult::Success(fmt::format("deleted '{}'", path->string()));
}

auto ReplayModule::Clean() -> CommandResult
{
  const auto left
    = MakeRoom(config_.workspace.Folder(WorkspaceFolder::kRecordings), 0U,
      recorder_ != nullptr ? recorder_->Path() : std::filesystem::path {});
  return CommandResult::Success(
    fmt::format("the recordings take {} MiB now", left / kMebibyte));
}

auto ReplayModule::List() const -> CommandResult
{
  struct Entry {
    StoredRecording file;
    std::string_view kind;
  };
  auto entries = std::vector<Entry> {};
  const auto add
    = [&](const WorkspaceFolder folder, const std::string_view kind) -> void {
    for (auto& file : ListRecordings(config_.workspace.Folder(folder))) {
      entries.push_back({ .file = std::move(file), .kind = kind });
    }
  };
  add(WorkspaceFolder::kKeptRecordings, "kept");
  add(WorkspaceFolder::kRecordings, "recording");
  std::ranges::sort(entries, std::ranges::greater {},
    [](const Entry& entry) { return entry.file.changed; });

  auto text = std::string {};
  auto data = nlohmann::json::array();
  for (const auto& [file, kind] : entries) {
    const auto name = file.path.stem().string();
    text += fmt::format("{}{:<9}  {:>8} KiB  {}", text.empty() ? "" : "\n",
      kind, (file.bytes + kKibibyte - 1U) / kKibibyte, name);
    data.push_back(
      { { "kind", kind }, { "name", name }, { "bytes", file.bytes } });
  }
  return CommandResult::Success(
    text.empty() ? "there are no recordings" : std::move(text),
    std::move(data));
}

auto ReplayModule::DescribeState() const -> CommandResult
{
  auto data = nlohmann::json {
    { "mode", NameOf(mode_) },
    { "ticks", ticks_ },
    { "is_preparing", IsPreparing() },
  };
  auto text = fmt::format("{}, {} ticks", NameOf(mode_), ticks_);
  if (mode_ == Mode::kWatching) {
    text += fmt::format(" of {} at speed {:g}, from '{}'",
      watched_.ticks.size(), speed_, file_.string());
    data["speed"] = speed_;
    data["total_ticks"] = watched_.ticks.size();
    data["file"] = file_.string();
  } else if (recorder_ != nullptr) {
    text += fmt::format(", {} KiB in '{}'",
      recorder_->WrittenBytes() / kKibibyte, recorder_->Path().string());
    data["bytes"] = recorder_->WrittenBytes();
    data["file"] = recorder_->Path().string();
    if (const auto failure = recorder_->Failure()) {
      text += fmt::format("; ended early: {}", *failure);
      data["failure"] = *failure;
    }
  }
  return CommandResult::Success(std::move(text), std::move(data));
}

//=== From one session to the next ===---------------------------------------//

auto ReplayModule::OnFrameStart(
  const observer_ptr<engine::FrameContext> /*context*/) -> void
{
  const auto hear = [this](Recorder& recorder) -> void {
    auto news = recorder.TakeNews();
    news_.insert(news_.end(), std::make_move_iterator(news.begin()),
      std::make_move_iterator(news.end()));
  };
  if (recorder_ != nullptr) {
    hear(*recorder_);
  }
  for (const auto& old : closing_) {
    hear(*old);
  }
  std::erase_if(closing_, [](const std::unique_ptr<Recorder>& old) -> bool {
    return old->IsClosed();
  });
  if (engine_->GetSessionState() != SessionState::kNone
    || engine_->IsSessionRequested()) {
    return;
  }
  // The next scene could not be played.
  if (is_between_scenes_ && !config_.goes_on()) {
    is_between_scenes_ = false;
    EndGame();
  }
  if (next_ == Next::kNothing) {
    return;
  }
  if (next_ == Next::kReading) {
    StartReading();
    return;
  }
  if (const auto begun = config_.play(watched_.scenes[first_scene_].start);
    !begun) {
    LOG_F(ERROR, "The recording cannot be watched: {}", begun.error());
    news_.push_back(
      fmt::format("The recording cannot be watched: {}", begun.error()));
    next_ = Next::kNothing;
    watched_ = {};
  }
}

//! Reads the file beside the loop, once nobody writes it any more.
auto ReplayModule::StartReading() -> void
{
  if (!reading_.valid()) {
    if (file_.empty()) {
      if (!recorder_->IsClosed()) {
        return;
      }
      file_ = recorder_->Path();
    }
    const auto is_written
      = [this](const std::unique_ptr<Recorder>& it) -> bool {
      return it != nullptr && it->Path() == file_ && !it->IsClosed();
    };
    if (!is_written(recorder_) && std::ranges::none_of(closing_, is_written)) {
      reading_ = std::async(std::launch::async, ReadFile, file_);
    }
    return;
  }
  if (reading_.wait_for(std::chrono::seconds { 0 })
    != std::future_status::ready) {
    return;
  }
  auto read = reading_.get();
  if (!read || read->recording.ticks.empty()
    || read->recording.scenes.empty()) {
    LOG_F(ERROR, "The recording '{}' cannot be watched: {}", file_.string(),
      read ? "it has no tick" : read.error());
    news_.push_back(fmt::format("'{}' cannot be watched: {}",
      file_.stem().string(), read ? "it has no tick" : read.error()));
    next_ = Next::kNothing;
    return;
  }
  if (read->is_cut_off) {
    LOG_F(WARNING, "The recording '{}' is cut off after {} ticks",
      file_.string(), read->recording.ticks.size());
  }
  watched_ = std::move(read->recording);
  first_scene_ = 0U;
  watch_from_ = 0U;
  next_ = Next::kWatching;
}

auto ReplayModule::OnSessionBegin(
  const observer_ptr<IAsyncEngine> engine) noexcept -> bool
{
  if (std::exchange(is_between_scenes_, false)) {
    // The engine has forgotten it with the last session.
    engine->SetRunsAhead(mode_ == Mode::kWatching && ticks_ < watch_from_);
    return true;
  }
  ticks_ = 0U;
  not_heard_yet_.reset();
  if (std::exchange(next_, Next::kNothing) == Next::kWatching) {
    mode_ = Mode::kWatching;
    watched_scene_.reset();
    const auto& first = watched_.scenes[first_scene_];
    ticks_ = first.begin;
    engine->SetSeedOfNextGame(first.seed);
    engine->SetRunsAhead(watch_from_ > ticks_);
    if (speed_ != 1.0) {
      engine->SetTimeScale(speed_);
    }
    return true;
  }
  watched_ = {};
  speed_ = 1.0;
  auto is_wanted = true;
  static_cast<void>(console_->TryGetCVarValue(kRecordSessions, is_wanted));
  mode_ = is_wanted ? Mode::kRecording : Mode::kIdle;
  return true;
}

auto ReplayModule::OnSessionEnd(
  const observer_ptr<IAsyncEngine> /*engine*/) noexcept -> void
{
  // Whoever wants to watch something else ends the game too.
  is_between_scenes_
    = next_ == Next::kNothing && config_.goes_on && config_.goes_on();
  if (!is_between_scenes_) {
    EndGame();
  }
}

auto ReplayModule::EndGame() -> void
{
  if (recorder_ != nullptr) {
    recorder_->Finish();
  }
  LeaveSpeed();
  mode_ = Mode::kIdle;
}

//=== In the tick ===--------------------------------------------------------//

auto ReplayModule::OnFixedSimulation(
  const observer_ptr<engine::FrameContext> context) -> co::Co<>
{
  context_ = context;
  // Between two scenes no game runs, whatever the picture still shows.
  if (mode_ == Mode::kIdle || is_between_scenes_
    || context->GetScene() == nullptr) {
    co_return;
  }
  if (mode_ == Mode::kWatching) {
    GiveInput(*context);
  } else {
    KeepInput(*context);
  }
}

auto ReplayModule::StartRecording(const engine::FrameContext& context) -> void
{
  if (recorder_ != nullptr) {
    recorder_->Finish();
    closing_.push_back(std::move(recorder_));
  }
  tick_length_ = context.GetModuleTimingData().fixed_delta_time.get();
  auto max_disk = kUsualMaxDisk;
  static_cast<void>(console_->TryGetCVarValue(kMaxDisk, max_disk));
  auto path
    = config_.workspace.NewFile(WorkspaceFolder::kRecordings, kRecordingEnding);
  if (!path) {
    LOG_F(ERROR, "The game is not recorded: {}", path.error());
    mode_ = Mode::kIdle;
    return;
  }
  LOG_F(INFO, "The game is recorded in '{}'", path->string());
  noted_actions_ = 0U;
  recorder_ = std::make_unique<Recorder>(
    Recorder::Config {
      .path = std::move(path).value(),
      .max_folder_bytes = static_cast<std::uint64_t>(max_disk) * kMebibyte,
    },
    tick_length_);
}

auto ReplayModule::KeepInput(engine::FrameContext& context) -> void
{
  if (ticks_ == 0U) {
    StartRecording(context);
    if (mode_ != Mode::kRecording) {
      return;
    }
  }
  // Each scene counts its ticks from 1.
  if (const auto& tick = context.GetTick(); tick.number == 1U) {
    recorder_->BeginScene({
      .seed = tick.game_seed,
      .start = config_.present_scene(),
    });
  }
  auto input = std::static_pointer_cast<const input::InputSnapshot>(
    context.GetInputSnapshot());
  if (const auto earlier = std::exchange(not_heard_yet_, nullptr);
    earlier != nullptr && input != nullptr && earlier->HasEdges()) {
    input = input::InputSnapshot::Join(*earlier, *input);
    context.SetTickInputSnapshot(input);
  }
  recorder_->Add(std::move(input));
  ++ticks_;
  // The rules ask for a new one a few times in a game.
  if (const auto& actions = context.GetActionsOfRules();
    actions.size() != noted_actions_) {
    noted_actions_ = actions.size();
    recorder_->NoteActionsOfRules(actions);
  }
}

/*!
 The dice of a scene are chosen before its first tick, so those of the next one
 are said as soon as this one is there.
*/
auto ReplayModule::EnterScene() -> void
{
  watched_scene_ = watched_scene_ ? *watched_scene_ + 1U : first_scene_;
  if (*watched_scene_ >= watched_.scenes.size()) {
    // The game goes where it has not been. It ends the replay in this tick.
    watched_scene_ = watched_.scenes.size() - 1U;
    ticks_ = watched_.ticks.size();
    return;
  }
  const auto& scene = watched_.scenes[*watched_scene_];
  if (const auto present = config_.present_scene();
    present.path != scene.start.path) {
    LOG_F(WARNING, "The replay is in '{}', and the game was in '{}' then",
      present.path, scene.start.path);
  }
  // The game decides when it goes on. What the scene before has left goes.
  ticks_ = scene.begin;
  const auto next = *watched_scene_ + 1U;
  engine_->SetSeedOfNextGame(
    next < watched_.scenes.size() ? watched_.scenes[next].seed : 0U);
}

//! After the last recorded tick, the game goes on with the real input.
auto ReplayModule::GiveInput(engine::FrameContext& context) -> void
{
  tick_length_ = context.GetModuleTimingData().fixed_delta_time.get();
  if (context.GetTick().number == 1U) {
    EnterScene();
  }
  const auto next = watched_scene_.value_or(0U) + 1U;
  const auto end_of_scene = next < watched_.scenes.size()
    ? watched_.scenes[next].begin
    : watched_.ticks.size();
  if (ticks_ < end_of_scene) {
    context.SetTickInputSnapshot(watched_.ticks[ticks_]);
    ++ticks_;
    if (ticks_ >= watch_from_) {
      engine_->SetRunsAhead(false);
    }
    if (ticks_ == end_of_scene && ticks_ < watched_.ticks.size()
      && config_.go_on) {
      engine_->SetRunsAhead(false);
      config_.go_on(watched_.scenes[next].start);
    }
    return;
  }
  if (ticks_ < watched_.ticks.size()) {
    // The game stays longer in this scene than it did then. Nobody did anything
    // here any more.
    context.SetTickInputSnapshot(nullptr);
    return;
  }
  LOG_F(INFO, "The replay is over after {} ticks", ticks_);
  GoOn(context);
  if (mode_ == Mode::kRecording) {
    KeepInput(context);
  }
}

/*!
 The new recording begins with what was watched, so that it can be watched from
 the beginning again.
*/
auto ReplayModule::GoOn(const engine::FrameContext& context) -> void
{
  mode_ = Mode::kRecording;
  StartRecording(context);
  if (mode_ == Mode::kRecording) {
    for (auto i = std::size_t { 0U }; i <= watched_scene_.value_or(0U); ++i) {
      const auto& scene = watched_.scenes[i];
      const auto end = i < watched_scene_.value_or(0U)
        ? watched_.scenes[i + 1U].begin
        : ticks_;
      recorder_->BeginScene(scene);
      recorder_->AddAll(
        std::span { watched_.ticks }.subspan(scene.begin, end - scene.begin));
    }
  }
  engine_->SetSeedOfNextGame(0U);
  engine_->SetRunsAhead(false);
  LeaveSpeed();
  speed_ = 1.0;
  watched_ = {};
}

} // namespace oxygen::replay
