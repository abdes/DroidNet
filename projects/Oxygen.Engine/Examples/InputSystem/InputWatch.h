//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <chrono>
#include <cstdint>
#include <deque>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Types/Geometry.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Input/Action.h>
#include <Oxygen/Input/InputActionMapping.h>
#include <Oxygen/Input/InputMappingContext.h>
#include <Oxygen/Input/InputSnapshot.h>
#include <Oxygen/Input/InputSystem.h>
#include <Oxygen/Platform/Input.h>

namespace oxygen::examples::input_system {

using Seconds = std::chrono::duration<float>;

//! What an action was during some frames in which nothing changed.
struct Stretch {
  Seconds length {};
  bool key_is_down { false };
  bool ongoing { false };
  bool triggered { false };
  bool started { false }; //!< At its beginning.
  bool completed { false }; //!< At its beginning.
  bool canceled { false }; //!< At its beginning.
  Axis2D value {}; //!< Of an axis; x alone for one with one dimension.
};

//! How often each edge was seen.
struct EdgeCounts {
  std::uint32_t started { 0U };
  std::uint32_t triggered { 0U };
  std::uint32_t completed { 0U };
  std::uint32_t canceled { 0U };
};

//! What stays on show for a moment, since an edge lasts for one frame only.
enum class ShownState : std::uint8_t {
  kIdle,
  kOngoing,
  kTriggered,
  kCompleted,
  kCanceled,
};

//! An action, the keys that move it, and what has become of it lately.
struct Track {
  std::shared_ptr<const input::Action> action;
  std::vector<platform::InputSlot> keys;
  std::string trigger; //!< In words.
  std::deque<Stretch> stretches; //!< The oldest first.
  EdgeCounts counts;
  ShownState shown { ShownState::kIdle };
  Seconds shown_for {};
  Seconds elapsed {};
};

//! A mapping context, as a person may want to read it.
struct KeySet {
  struct Row {
    std::vector<platform::InputSlot> keys;
    std::string action;
    std::string trigger;
    //! The set above that takes a key of this row, or empty.
    std::string taken_by;
  };

  std::string name;
  std::int32_t priority { 0 };
  bool is_active { false };
  std::vector<Row> rows;
};

//! Watches the actions and the sets of keys that a scene has brought.
/*!
 It knows nothing of the scene, and reads all from the input system: the sets,
 their mappings and triggers, and the snapshot of each frame. To know which
 keys are down, it has a set of its own above all others, which takes no key
 from them.
*/
class InputWatch {
public:
  //! How far back the tracks go.
  static constexpr auto kMemory = Seconds { 6.0F };

  explicit InputWatch(observer_ptr<engine::InputSystem> input);
  ~InputWatch();

  OXYGEN_MAKE_NON_COPYABLE(InputWatch)
  OXYGEN_MAKE_NON_MOVABLE(InputWatch)

  //! The input is empty, but for the sets of the program, which are not
  //! watched. Called before a scene brings its own.
  auto BeginScene() -> void;

  //! Takes down what this frame has brought. Follows sets that come and go.
  auto Record(const input::InputSnapshot& snapshot, Seconds step) -> void;

  //! Starts all tracks and counts anew.
  auto Forget() -> void;

  [[nodiscard]] auto Tracks() const -> std::span<const Track>
  {
    return tracks_;
  }

  //! The sets of the scene, the strongest first.
  [[nodiscard]] auto Sets() const -> std::span<const KeySet> { return sets_; }

  [[nodiscard]] auto IsDown(const platform::InputSlot& key) const -> bool;

  //! A mapping of the action in a set that is active, or none.
  [[nodiscard]] auto FindMapping(std::string_view action) const
    -> std::shared_ptr<const input::InputActionMapping>;

private:
  struct WatchedKey {
    platform::InputSlot slot;
    std::shared_ptr<input::Action> is_down;
  };
  using Context = std::shared_ptr<input::InputMappingContext>;

  [[nodiscard]] auto ContextsOfScene() const -> std::vector<
    observer_ptr<const engine::InputSystem::InputMappingContextEntry>>;
  auto FollowContexts() -> void;
  auto WatchKeys() -> void;
  auto DescribeSets() -> void;

  observer_ptr<engine::InputSystem> input_;
  std::vector<data::AssetKey> of_the_program_;
  std::vector<Context> known_;
  std::vector<Track> tracks_;
  std::vector<KeySet> sets_;
  std::vector<WatchedKey> keys_;
  Context key_context_;
};

//! What a mapping waits for, in words: "hold 1 s, with Shift".
[[nodiscard]] auto DescribeTriggers(const input::InputActionMapping& mapping)
  -> std::string;

[[nodiscard]] auto to_string(ShownState state) -> std::string_view;

} // namespace oxygen::examples::input_system
