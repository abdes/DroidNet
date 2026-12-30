//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Replay/Recording.h>
#include <Oxygen/Replay/api_export.h>

namespace oxygen::input {
class InputSnapshot;
} // namespace oxygen::input

namespace oxygen::replay {

//! Writes one session, over all its scenes, to its file while it is played, and
//! never holds it up.
/*!
 A tick only puts a pointer down. A thread of its own packs the ticks of each
 second and writes them, because a write to a growing file waits for the disk.

 When the disk cannot follow, or refuses, the recording ends, and the game goes
 on. `Failure` says why. What was written until then can be read.

 While it writes, it also keeps the folder small enough, see `MakeRoom`.
*/
class Recorder final {
public:
  struct Config {
    //! The file to make. Its folder is made too.
    std::filesystem::path path;
    //! How much all recordings in the folder may take together.
    std::uint64_t max_folder_bytes { 0U };
  };

  OXGN_RPLY_API Recorder(Config config, std::chrono::nanoseconds tick_length);
  //! Waits until all is written.
  OXGN_RPLY_API ~Recorder();

  OXYGEN_MAKE_NON_COPYABLE(Recorder)
  OXYGEN_MAKE_NON_MOVABLE(Recorder)

  //! The next ticks are those of another scene. Its `begin` follows from what
  //! was added before.
  OXGN_RPLY_API auto BeginScene(RecordedScene scene) -> void;

  //! Keeps the input of the next tick. After `Finish` or a failure, it does
  //! nothing.
  OXGN_RPLY_API auto Add(std::shared_ptr<const input::InputSnapshot> input)
    -> void;

  //! Keeps the inputs of many ticks at once, such as those of the game with
  //! which the session goes on.
  OXGN_RPLY_API auto AddAll(
    std::span<const std::shared_ptr<const input::InputSnapshot>> inputs)
    -> void;

  //! Says which actions the rules of the game have looked at until now.
  OXGN_RPLY_API auto NoteActionsOfRules(std::vector<data::AssetKey> actions)
    -> void;

  //! Moves the file to `path` as soon as it is closed, so that it is not
  //! deleted when the recordings need too much room.
  OXGN_RPLY_API auto Keep(std::filesystem::path path) -> void;

  //! The session is over. The thread writes what is left, and closes the file;
  //! nobody waits for it here.
  OXGN_RPLY_API auto Finish() -> void;

  //! Whether the file is closed, after `Finish` or a failure.
  [[nodiscard]] auto IsClosed() const noexcept -> bool
  {
    return is_closed_.load(std::memory_order_acquire);
  }

  //! What a person wants to know since the last call: that the recording is
  //! kept or not, or that it has ended.
  OXGN_RPLY_NDAPI auto TakeNews() -> std::vector<std::string>;

  //! Why the recording has ended before its session; nothing when it has not.
  OXGN_RPLY_NDAPI auto Failure() const -> std::optional<std::string>;

  //! Where the file is. It is somewhere else once it is kept.
  OXGN_RPLY_NDAPI auto Path() const -> std::filesystem::path;
  //! How much is in the file.
  [[nodiscard]] auto WrittenBytes() const noexcept -> std::uint64_t
  {
    return written_.load(std::memory_order_relaxed);
  }

private:
  using Batch = std::vector<std::shared_ptr<const input::InputSnapshot>>;

  //! What the thread has to do: write the ticks, and then what comes after
  //! them.
  struct Work {
    Batch ticks;
    std::optional<RecordedScene> next_scene;
    std::vector<data::AssetKey> actions_of_rules;
  };

  //! Gives the full batch to the thread, and takes an empty one.
  auto HandOver(std::optional<RecordedScene> next_scene = {},
    std::vector<data::AssetKey> actions_of_rules = {}) -> void;
  auto Fail(std::string reason) -> void;

  auto WriteBatches() -> void;
  //! Closes the recording for others. Its file is closed already.
  auto Close() -> void;
  //! Moves the closed file, below the lock.
  auto MoveToKept() -> void;
  //! Waits for work; nothing when there will be none any more.
  auto NextWork() -> std::optional<Work>;

  Config config_;
  std::chrono::nanoseconds tick_length_;

  // Of the thread that plays.
  Batch batch_;
  bool is_finished_ { false };

  // Of both, below the lock.
  mutable std::mutex mutex_;
  std::condition_variable has_work_;
  std::deque<Work> waiting_;
  std::vector<Batch> empty_;
  std::optional<std::string> failure_;
  std::vector<std::string> news_;
  //! Where the file is now, and where it is to go.
  std::filesystem::path path_;
  std::optional<std::filesystem::path> keep_as_;
  bool will_end_ { false };

  std::atomic<bool> has_news_ { false };
  std::atomic<bool> has_failed_ { false };
  std::atomic<bool> is_closed_ { false };
  std::atomic<std::uint64_t> written_ { 0U };

  //! The last one, so that all that it uses is there before and after it.
  std::jthread writer_;
};

//! A file in a folder of recordings.
struct StoredRecording {
  std::filesystem::path path;
  std::filesystem::file_time_type changed;
  std::uint64_t bytes { 0U };
};

//! The recordings in a folder, in any order. Other files do not count.
OXGN_RPLY_NDAPI auto ListRecordings(const std::filesystem::path& folder)
  -> std::vector<StoredRecording>;

//! Deletes the oldest recordings in a folder until all of them together take
//! `max_bytes` at most.
/*!
 `present` is never deleted, and neither is one that somebody writes, in
 whichever program.

 \return How much is left.
*/
OXGN_RPLY_API auto MakeRoom(const std::filesystem::path& folder,
  std::uint64_t max_bytes, const std::filesystem::path& present)
  -> std::uint64_t;

} // namespace oxygen::replay
