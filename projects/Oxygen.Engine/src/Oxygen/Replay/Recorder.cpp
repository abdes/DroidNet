//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include <fmt/format.h>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Input/InputSnapshot.h>
#include <Oxygen/Replay/Recorder.h>
#include <Oxygen/Replay/Recording.h>
#include <Oxygen/Replay/RecordingFile.h>
#include <Oxygen/Serio/NativeFile.h>
#include <Oxygen/Serio/Types.h>

namespace oxygen::replay {

namespace {

  constexpr auto kTicksInBatch = std::size_t { 60U };
  //! How many batches may wait for the disk: about a minute.
  constexpr auto kMaxWaiting = std::size_t { 60U };
  //! How much is written between two looks at the size of the folder.
  constexpr auto kBytesBetweenLooks = std::uint64_t { 16U } * 1024U * 1024U;

} // namespace

Recorder::Recorder(Config config, const std::chrono::nanoseconds tick_length)
  : config_(std::move(config))
  , tick_length_(tick_length)
  , path_(config_.path)
{
  batch_.reserve(kTicksInBatch);
  empty_.emplace_back().reserve(kTicksInBatch);
  writer_ = std::jthread([this] -> void { WriteBatches(); });
}

Recorder::~Recorder()
{
  Finish();
  // The thread uses the other members, so it ends before any of them goes.
  writer_.join();
}

auto Recorder::BeginScene(RecordedScene scene) -> void
{
  if (is_finished_ || has_failed_.load(std::memory_order_relaxed)) {
    return;
  }
  HandOver(std::move(scene));
}

auto Recorder::Add(std::shared_ptr<const input::InputSnapshot> input) -> void
{
  if (is_finished_ || has_failed_.load(std::memory_order_relaxed)) {
    return;
  }
  batch_.push_back(std::move(input));
  if (batch_.size() < kTicksInBatch) {
    return;
  }
  const auto is_too_slow = [this] -> bool {
    const auto lock = std::scoped_lock { mutex_ };
    return waiting_.size() >= kMaxWaiting;
  }();
  if (is_too_slow) {
    batch_.clear();
    Fail("the disk is too slow");
    return;
  }
  HandOver();
}

auto Recorder::AddAll(
  const std::span<const std::shared_ptr<const input::InputSnapshot>> inputs)
  -> void
{
  if (is_finished_ || has_failed_.load(std::memory_order_relaxed)) {
    return;
  }
  batch_.insert(batch_.end(), inputs.begin(), inputs.end());
  HandOver();
}

auto Recorder::NoteActionsOfRules(std::vector<data::AssetKey> actions) -> void
{
  if (is_finished_ || has_failed_.load(std::memory_order_relaxed)) {
    return;
  }
  HandOver({}, std::move(actions));
}

auto Recorder::Keep(std::filesystem::path path) -> void
{
  const auto lock = std::scoped_lock { mutex_ };
  keep_as_ = std::move(path);
  if (IsClosed()) {
    MoveToKept();
  }
}

auto Recorder::Path() const -> std::filesystem::path
{
  const auto lock = std::scoped_lock { mutex_ };
  return path_;
}

auto Recorder::MoveToKept() -> void
{
  const auto target = std::exchange(keep_as_, std::nullopt);
  if (!target) {
    return;
  }
  auto error = std::error_code {};
  std::filesystem::create_directories(target->parent_path(), error);
  std::filesystem::rename(path_, *target, error);
  if (error) {
    LOG_F(ERROR, "The recording '{}' cannot be kept as '{}': {}",
      path_.string(), target->string(), error.message());
    news_.push_back(
      fmt::format("The recording cannot be kept: {}", error.message()));
  } else {
    path_ = *target;
    LOG_F(INFO, "The recording is kept as '{}'", path_.string());
  }
  has_news_.store(true, std::memory_order_release);
}

auto Recorder::Close() -> void
{
  const auto lock = std::scoped_lock { mutex_ };
  MoveToKept();
  is_closed_.store(true, std::memory_order_release);
}

auto Recorder::Finish() -> void
{
  if (std::exchange(is_finished_, true)) {
    return;
  }
  {
    const auto lock = std::scoped_lock { mutex_ };
    if (!batch_.empty()) {
      waiting_.push_back({
        .ticks = std::move(batch_),
        .next_scene = {},
        .actions_of_rules = {},
      });
    }
    will_end_ = true;
  }
  has_work_.notify_one();
}

auto Recorder::Failure() const -> std::optional<std::string>
{
  const auto lock = std::scoped_lock { mutex_ };
  return failure_;
}

//! Most of the time there is nothing, and nobody waits for the lock.
auto Recorder::TakeNews() -> std::vector<std::string>
{
  if (!has_news_.exchange(false, std::memory_order_acquire)) {
    return {};
  }
  const auto lock = std::scoped_lock { mutex_ };
  return std::exchange(news_, {});
}

auto Recorder::HandOver(std::optional<RecordedScene> next_scene,
  std::vector<data::AssetKey> actions_of_rules) -> void
{
  auto next = Batch {};
  {
    const auto lock = std::scoped_lock { mutex_ };
    waiting_.push_back({
      .ticks = std::move(batch_),
      .next_scene = std::move(next_scene),
      .actions_of_rules = std::move(actions_of_rules),
    });
    if (!empty_.empty()) {
      next = std::move(empty_.back());
      empty_.pop_back();
    }
  }
  has_work_.notify_one();
  // There is memory in it already, unless the disk is behind.
  next.reserve(kTicksInBatch);
  batch_ = std::move(next);
}

//! The first reason counts.
auto Recorder::Fail(std::string reason) -> void
{
  {
    const auto lock = std::scoped_lock { mutex_ };
    if (failure_) {
      return;
    }
    LOG_F(ERROR, "The recording '{}' has ended before its game: {}",
      config_.path.string(), reason);
    news_.push_back(
      fmt::format("The recording has ended: {}. The game goes on, "
                  "and what was recorded can be watched.",
        reason));
    has_news_.store(true, std::memory_order_release);
    failure_ = std::move(reason);
    has_failed_.store(true, std::memory_order_relaxed);
  }
  has_work_.notify_one();
}

//=== On its own thread ===--------------------------------------------------//

auto Recorder::NextWork() -> std::optional<Work>
{
  auto lock = std::unique_lock { mutex_ };
  has_work_.wait(lock, [this] -> bool {
    return !waiting_.empty() || will_end_ || failure_.has_value();
  });
  if (waiting_.empty()) {
    return std::nullopt;
  }
  auto work = std::move(waiting_.front());
  waiting_.pop_front();
  return work;
}

auto Recorder::WriteBatches() -> void
{
  loguru::set_thread_name("replay-writer");
  try {
    const auto folder = config_.path.parent_path();
    std::filesystem::create_directories(folder);
    // Nobody may delete the file while it is written, so that another program
    // that makes room leaves it alone.
    auto file = serio::NativeFile::Open(config_.path,
      {
        .access = serio::Access::kWrite,
        .creation = serio::Creation::kCreateAlways,
        .sharing = serio::Sharing::kRead,
        .hint = serio::AccessHint::kSequential,
      });
    if (!file) {
      Fail(file.error().message());
    }
    auto packer = RecordingPacker {};
    auto bytes = std::vector<std::byte> {};
    RecordingPacker::Begin(tick_length_, bytes);
    auto position = std::uint64_t { 0U };
    auto look_at = std::uint64_t { 0U };

    while (file) {
      if (const auto written
        = file->WriteAt(serio::ByteOffset { position }, bytes);
        !written) {
        Fail(written.error().message());
        break;
      }
      position += bytes.size();
      written_.store(position, std::memory_order_relaxed);
      if (position >= look_at) {
        look_at = position + kBytesBetweenLooks;
        MakeRoom(folder, config_.max_folder_bytes, config_.path);
      }
      if (position > config_.max_folder_bytes
        && config_.max_folder_bytes > 0U) {
        Fail(fmt::format("it alone takes all the room that recordings may "
                         "have, {} MiB",
          config_.max_folder_bytes / (1024U * 1024U)));
        break;
      }
      auto work = NextWork();
      if (!work) {
        break;
      }

      bytes.clear();
      if (!work->ticks.empty()) {
        packer.Add(work->ticks, bytes);
      }
      if (!work->actions_of_rules.empty()) {
        RecordingPacker::NoteActionsOfRules(work->actions_of_rules, bytes);
      }
      if (work->next_scene) {
        RecordingPacker::BeginScene(*work->next_scene, bytes);
      }
      work->ticks.clear();
      const auto lock = std::scoped_lock { mutex_ };
      empty_.push_back(std::move(work->ticks));
    }
  } catch (const std::exception& ex) {
    Fail(ex.what());
  }
  Close();
}

//=== The folder ===---------------------------------------------------------//

auto ListRecordings(const std::filesystem::path& folder)
  -> std::vector<StoredRecording>
{
  auto recordings = std::vector<StoredRecording> {};
  auto error = std::error_code {};
  for (auto it = std::filesystem::directory_iterator { folder, error };
    !error && it != std::filesystem::directory_iterator {};
    it.increment(error)) {
    if (it->path().extension() != kRecordingEnding) {
      continue;
    }
    auto gone = std::error_code {};
    // The folder has an old size while somebody writes the file.
    const auto bytes = std::filesystem::file_size(it->path(), gone);
    if (gone) {
      continue; // Somebody else has just deleted it.
    }
    const auto changed = it->last_write_time(gone);
    if (!gone) {
      recordings.push_back(
        { .path = it->path(), .changed = changed, .bytes = bytes });
    }
  }
  return recordings;
}

auto MakeRoom(const std::filesystem::path& folder,
  const std::uint64_t max_bytes, const std::filesystem::path& present)
  -> std::uint64_t
{
  auto files = ListRecordings(folder);
  auto total = std::uint64_t { 0U };
  for (const auto& file : files) {
    total += file.bytes;
  }
  std::ranges::sort(files, {}, &StoredRecording::changed);
  for (const auto& file : files) {
    if (total <= max_bytes) {
      break;
    }
    if (file.path.filename() == present.filename()) {
      continue;
    }
    auto delete_error = std::error_code {};
    if (std::filesystem::remove(file.path, delete_error)) {
      total -= file.bytes;
      LOG_F(INFO, "Deleted the old recording '{}' to make room",
        file.path.string());
    } else if (delete_error) {
      LOG_F(INFO, "Kept the old recording '{}', which is in use: {}",
        file.path.string(), delete_error.message());
    }
  }
  return total;
}

} // namespace oxygen::replay
