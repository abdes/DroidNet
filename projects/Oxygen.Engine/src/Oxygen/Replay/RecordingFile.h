//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Replay/Recording.h>
#include <Oxygen/Replay/api_export.h>

namespace oxygen::input {
class InputSnapshot;
struct MouseState;
struct ActionInput;
} // namespace oxygen::input

namespace oxygen::replay {

//! The ending of the name of a recording.
inline constexpr std::string_view kRecordingEnding = ".orec";

//! Turns a session into the bytes of its file, one part after the other.
/*!
 A tick has only what differs from the one before. So the parts belong together,
 and one packer makes all of them, in their order. The first is `Begin`.

 Each part has its length and its checksum. A file that ends in the middle of
 one can be read up to there.
*/
class RecordingPacker final {
public:
  //! Appends the beginning of a file to `bytes`.
  OXGN_RPLY_API static auto Begin(std::chrono::nanoseconds tick_length,
    std::vector<std::byte>& bytes) -> void;

  //! Appends that the ticks after it are those of another scene to `bytes`.
  OXGN_RPLY_API static auto BeginScene(
    const RecordedScene& scene, std::vector<std::byte>& bytes) -> void;

  //! Appends which actions the rules of the game have looked at until now to
  //! `bytes`.
  OXGN_RPLY_API static auto NoteActionsOfRules(
    std::span<const data::AssetKey> actions, std::vector<std::byte>& bytes)
    -> void;

  //! Appends the ticks that come next to `bytes`.
  OXGN_RPLY_API auto Add(
    std::span<const std::shared_ptr<const input::InputSnapshot>> ticks,
    std::vector<std::byte>& bytes) -> void;

private:
  //! An action that was seen, and how it was then.
  struct KnownAction {
    data::AssetKey key;
    std::vector<std::byte> last;
  };

  auto NumberOf(const input::ActionInput& action) -> std::uint16_t;
  auto AddTick(const input::InputSnapshot& input) -> void;

  std::vector<KnownAction> actions_;
  std::vector<std::uint16_t> last_list_;
  std::vector<std::byte> last_mouse_;
  std::shared_ptr<const input::InputSnapshot> last_input_;
  bool is_first_ { true };

  // Kept from one call to the next for their memory only.
  std::vector<std::byte> new_actions_;
  std::vector<std::byte> ticks_;
  std::vector<std::byte> changes_;
  std::vector<std::byte> scratch_;
  std::vector<std::uint16_t> list_;
};

//! What a file holds.
struct ReadRecordingResult {
  Recording recording;
  //! Whether something behind the last tick could not be read, as after a
  //! crash.
  bool is_cut_off { false };
};

//! Reads the bytes of a file.
/*!
 All whole parts before a damaged one are taken.

 \return What it holds, or why it is no recording that this program can read.
*/
OXGN_RPLY_NDAPI auto ReadRecording(std::span<const std::byte> bytes)
  -> Result<ReadRecordingResult, std::string>;

} // namespace oxygen::replay
