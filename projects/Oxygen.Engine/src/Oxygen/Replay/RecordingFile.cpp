//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <fmt/format.h>

#include <Oxygen/Base/Crc32.h>
#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Core/Time/Types.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Core/Types/Ray.h>
#include <Oxygen/Input/Action.h>
#include <Oxygen/Input/ActionState.h>
#include <Oxygen/Input/ActionValue.h>
#include <Oxygen/Input/InputSnapshot.h>
#include <Oxygen/Replay/Recording.h>
#include <Oxygen/Replay/RecordingFile.h>
#include <Oxygen/Serio/ByteReader.h>
#include <Oxygen/Serio/Types.h>

namespace oxygen::replay {

using input::Action;
using input::ActionInput;
using input::ActionState;
using input::ActionValue;
using input::ActionValueType;
using input::InputSnapshot;
using input::MouseState;

namespace {

  using Bytes = std::vector<std::byte>;

  constexpr auto kMagic = std::uint32_t { 0x4345524FU }; // "OREC"
  constexpr auto kVersion = std::uint32_t { 3U };

  enum class PartKind : std::uint32_t {
    kOrigin = 1U,
    kActions = 2U,
    kTicks = 3U,
    kScene = 4U,
    kActionsOfRules = 5U,
  };

  //! What differs from the tick before.
  enum TickChange : std::uint8_t {
    //! The tick has no input at all. Nothing follows.
    kNoInput = 1U << 0U,
    //! Which actions there are, and in which order.
    kList = 1U << 1U,
    kMouse = 1U << 2U,
  };

  enum ActionBits : std::uint8_t {
    kTriggered = 1U << 0U,
    kOngoing = 1U << 1U,
    kCompleted = 1U << 2U,
    kCanceled = 1U << 3U,
    kValueUpdated = 1U << 4U,
  };

  enum MouseBits : std::uint8_t {
    kHasPosition = 1U << 0U,
    kIsOverUi = 1U << 1U,
    kHasRay = 1U << 2U,
  };

  //=== Writing ===----------------------------------------------------------//

  template <typename T> auto Put(Bytes& bytes, const T value) -> void
  {
    static_assert(std::endian::native == std::endian::little);
    const auto raw = std::bit_cast<std::array<std::byte, sizeof(T)>>(value);
    bytes.insert(bytes.end(), raw.begin(), raw.end());
  }

  auto PutText(Bytes& bytes, const std::string_view text) -> void
  {
    Put(bytes, static_cast<std::uint32_t>(text.size()));
    const auto raw = std::as_bytes(std::span { text });
    bytes.insert(bytes.end(), raw.begin(), raw.end());
  }

  auto PutPart(Bytes& bytes, const PartKind kind, const Bytes& content) -> void
  {
    Put(bytes, static_cast<std::uint32_t>(kind));
    Put(bytes, static_cast<std::uint32_t>(content.size()));
    Put(bytes, base::ComputeCrc32(content));
    bytes.insert(bytes.end(), content.begin(), content.end());
  }

  auto PutValue(Bytes& bytes, const ActionValue& value) -> void
  {
    Put(bytes, static_cast<std::uint8_t>(value.GetType()));
    switch (value.GetType()) {
    case ActionValueType::kBool:
      Put(bytes, static_cast<std::uint8_t>(value.GetAs<bool>() ? 1U : 0U));
      return;
    case ActionValueType::kAxis1D:
      Put(bytes, value.GetAs<Axis1D>().x);
      return;
    case ActionValueType::kAxis2D:
      Put(bytes, value.GetAs<Axis2D>().x);
      Put(bytes, value.GetAs<Axis2D>().y);
      return;
    }
  }

  auto PutAction(Bytes& bytes, const ActionInput& action) -> void
  {
    const auto bit = [](const bool is_set, const ActionBits which) -> unsigned {
      return is_set ? static_cast<unsigned>(which) : 0U;
    };
    Put(bytes,
      static_cast<std::uint8_t>(bit(action.state.triggered, kTriggered)
        | bit(action.state.ongoing, kOngoing)
        | bit(action.state.completed, kCompleted)
        | bit(action.state.canceled, kCanceled)
        | bit(action.value_updated, kValueUpdated)));
    PutValue(bytes, action.value);
    Put(bytes, static_cast<std::int64_t>(action.elapsed.get().count()));
    Put(bytes, static_cast<std::uint16_t>(action.transitions.size()));
    for (const auto& transition : action.transitions) {
      Put(bytes, static_cast<std::uint8_t>(transition.from_state));
      Put(bytes, static_cast<std::uint8_t>(transition.to_state));
      PutValue(bytes, transition.value_at_transition);
    }
  }

  auto PutMouse(Bytes& bytes, const MouseState& mouse) -> void
  {
    Put(bytes,
      static_cast<std::uint8_t>((mouse.position ? kHasPosition : 0U)
        | (mouse.is_over_ui ? kIsOverUi : 0U) | (mouse.ray ? kHasRay : 0U)));
    if (mouse.position) {
      Put(bytes, mouse.position->x);
      Put(bytes, mouse.position->y);
    }
    if (mouse.ray) {
      for (const auto& vector : { mouse.ray->origin, mouse.ray->direction }) {
        Put(bytes, vector.x);
        Put(bytes, vector.y);
        Put(bytes, vector.z);
      }
    }
  }

} // namespace

auto RecordingPacker::Begin(
  const std::chrono::nanoseconds tick_length, Bytes& bytes) -> void
{
  Put(bytes, kMagic);
  Put(bytes, kVersion);
  auto content = Bytes {};
  Put(content, static_cast<std::int64_t>(tick_length.count()));
  PutPart(bytes, PartKind::kOrigin, content);
}

auto RecordingPacker::BeginScene(const RecordedScene& scene, Bytes& bytes)
  -> void
{
  auto content = Bytes {};
  Put(content, scene.seed);
  PutText(content, scene.start.path);
  PutText(content, scene.start.given);
  PutPart(bytes, PartKind::kScene, content);
}

auto RecordingPacker::NoteActionsOfRules(
  const std::span<const data::AssetKey> actions, Bytes& bytes) -> void
{
  auto content = Bytes {};
  for (const auto& action : actions) {
    Put(content, std::bit_cast<data::AssetKey::ByteArray>(action));
  }
  PutPart(bytes, PartKind::kActionsOfRules, content);
}

auto RecordingPacker::NumberOf(const ActionInput& action) -> std::uint16_t
{
  const auto found
    = std::ranges::find(actions_, action.asset_key, &KnownAction::key);
  if (found != actions_.end()) {
    return static_cast<std::uint16_t>(found - actions_.begin());
  }
  CHECK_LT_F(actions_.size(), 0xFFFFU, "a game has fewer actions than that");
  Put(new_actions_, std::bit_cast<data::AssetKey::ByteArray>(action.asset_key));
  PutText(new_actions_, action.name);
  actions_.push_back({ .key = action.asset_key, .last = {} });
  return static_cast<std::uint16_t>(actions_.size() - 1U);
}

//! Writes what differs from the tick before, even when that is nothing.
auto RecordingPacker::AddTick(const InputSnapshot& input) -> void
{
  list_.clear();
  changes_.clear();
  auto changed = std::uint16_t { 0U };
  for (const auto& action : input.GetActions()) {
    const auto number = NumberOf(action);
    list_.push_back(number);
    scratch_.clear();
    PutAction(scratch_, action);
    if (auto& last = actions_[number].last; last != scratch_) {
      last = scratch_;
      ++changed;
      Put(changes_, number);
      changes_.insert(changes_.end(), scratch_.begin(), scratch_.end());
    }
  }
  scratch_.clear();
  PutMouse(scratch_, input.GetMouse());

  const auto has_new_list = list_ != last_list_;
  const auto has_new_mouse = scratch_ != last_mouse_;
  Put(ticks_,
    static_cast<std::uint8_t>(
      (has_new_list ? kList : 0U) | (has_new_mouse ? kMouse : 0U)));
  if (has_new_list) {
    Put(ticks_, static_cast<std::uint16_t>(list_.size()));
    for (const auto number : list_) {
      Put(ticks_, number);
    }
    last_list_ = list_;
  }
  if (has_new_mouse) {
    ticks_.insert(ticks_.end(), scratch_.begin(), scratch_.end());
    last_mouse_ = scratch_;
  }
  Put(ticks_, changed);
  ticks_.insert(ticks_.end(), changes_.begin(), changes_.end());
}

/*!
 The ticks are a row of: how many are as the one before, and then one that is
 not. The last row has no such one when the ticks are over.
*/
auto RecordingPacker::Add(
  const std::span<const std::shared_ptr<const InputSnapshot>> ticks,
  Bytes& bytes) -> void
{
  new_actions_.clear();
  ticks_.clear();
  Put(ticks_, static_cast<std::uint32_t>(ticks.size()));
  auto same = std::uint32_t { 0U };
  for (const auto& input : ticks) {
    if (!is_first_ && input == last_input_) {
      ++same;
      continue;
    }
    Put(ticks_, std::exchange(same, 0U));
    if (input == nullptr) {
      Put(ticks_, static_cast<std::uint8_t>(kNoInput));
    } else {
      AddTick(*input);
    }
    last_input_ = input;
    is_first_ = false;
  }
  if (same > 0U) {
    Put(ticks_, same);
  }
  if (!new_actions_.empty()) {
    PutPart(bytes, PartKind::kActions, new_actions_);
  }
  PutPart(bytes, PartKind::kTicks, ticks_);
}

//=== Reading ===------------------------------------------------------------//

namespace {

  //! Reads one value after the other. After the first one that is not there or
  //! cannot be, all others are empty, and `IsGood` says so.
  class Source {
  public:
    explicit Source(const std::span<const std::byte> bytes)
      : reader_(bytes)
    {
    }

    [[nodiscard]] auto IsGood() const -> bool { return is_good_; }
    [[nodiscard]] auto IsAtEnd() const -> bool
    {
      return reader_.Remaining().get() == 0U;
    }
    auto Spoil() -> void { is_good_ = false; }

    template <typename T> auto Take() -> T
    {
      const auto raw = TakeBytes(sizeof(T));
      auto value = std::array<std::byte, sizeof(T)> {};
      std::ranges::copy(raw, value.begin());
      return std::bit_cast<T>(value);
    }

    auto TakeBytes(const std::size_t count) -> std::span<const std::byte>
    {
      if (is_good_) {
        if (const auto bytes = reader_.ReadBytes(serio::CountOf(count))) {
          return *bytes;
        }
        Spoil();
      }
      return {};
    }

    auto TakeText() -> std::string
    {
      const auto raw = TakeBytes(Take<std::uint32_t>());
      auto text = std::string(raw.size(), '\0');
      std::ranges::transform(raw, text.begin(),
        [](const std::byte byte) -> char { return static_cast<char>(byte); });
      return text;
    }

  private:
    serio::ByteReader reader_;
    bool is_good_ { true };
  };

  auto TakeValue(Source& source) -> ActionValue
  {
    switch (static_cast<ActionValueType>(source.Take<std::uint8_t>())) {
    case ActionValueType::kBool:
      return ActionValue { source.Take<std::uint8_t>() != 0U };
    case ActionValueType::kAxis1D:
      return ActionValue { Axis1D { .x = source.Take<float>() } };
    case ActionValueType::kAxis2D: {
      const auto x = source.Take<float>();
      const auto y = source.Take<float>();
      return ActionValue { Axis2D { .x = x, .y = y } };
    }
    }
    source.Spoil();
    return {};
  }

  auto TakeActionInto(Source& source, ActionInput& action) -> void
  {
    const auto bits = source.Take<std::uint8_t>();
    action.state = {
      .triggered = (bits & kTriggered) != 0U,
      .ongoing = (bits & kOngoing) != 0U,
      .completed = (bits & kCompleted) != 0U,
      .canceled = (bits & kCanceled) != 0U,
    };
    action.value_updated = (bits & kValueUpdated) != 0U;
    action.value = TakeValue(source);
    action.elapsed = time::CanonicalDuration { std::chrono::nanoseconds {
      source.Take<std::int64_t>() } };
    action.transitions.clear();
    const auto count = source.Take<std::uint16_t>();
    for (auto i = 0U; i < count && source.IsGood(); ++i) {
      const auto from = static_cast<ActionState>(source.Take<std::uint8_t>());
      const auto to = static_cast<ActionState>(source.Take<std::uint8_t>());
      action.transitions.push_back({
        .from_state = from,
        .to_state = to,
        .value_at_transition = TakeValue(source),
      });
    }
  }

  auto TakeMouse(Source& source) -> MouseState
  {
    const auto bits = source.Take<std::uint8_t>();
    auto mouse = MouseState { .is_over_ui = (bits & kIsOverUi) != 0U };
    if ((bits & kHasPosition) != 0U) {
      const auto x = source.Take<float>();
      const auto y = source.Take<float>();
      mouse.position = SubPixelPosition { .x = x, .y = y };
    }
    if ((bits & kHasRay) != 0U) {
      const auto take_vector = [&source] -> Vec3 {
        const auto x = source.Take<float>();
        const auto y = source.Take<float>();
        const auto z = source.Take<float>();
        return { x, y, z };
      };
      const auto origin = take_vector();
      mouse.ray = Ray { .origin = origin, .direction = take_vector() };
    }
    return mouse;
  }

  //! Puts the ticks together again, from what each has that is new.
  class Unpacker {
  public:
    auto TakeActions(Source& source) -> void
    {
      while (source.IsGood() && !source.IsAtEnd()) {
        const auto key
          = data::AssetKey::FromBytes(source.Take<data::AssetKey::ByteArray>());
        auto name = source.TakeText();
        if (source.IsGood()) {
          auto action = ActionInput {};
          action.asset_key = key;
          action.name = std::move(name);
          actions_.push_back(std::move(action));
        }
      }
    }

    //! Appends the ticks of a part, all or none of them.
    auto TakeTicks(Source& source, Recording& recording) -> void
    {
      const auto before = recording.ticks.size();
      const auto count = source.Take<std::uint32_t>();
      auto left = std::size_t { count };
      while (source.IsGood() && left > 0U) {
        const auto same = std::size_t { source.Take<std::uint32_t>() };
        if (same > left) {
          source.Spoil();
          break;
        }
        recording.ticks.insert(recording.ticks.end(), same, last_);
        left -= same;
        if (left > 0U) {
          last_ = TakeTick(source);
          recording.ticks.push_back(last_);
          --left;
        }
      }
      if (!source.IsGood()) {
        recording.ticks.resize(before);
      }
    }

  private:
    auto TakeTick(Source& source) -> std::shared_ptr<const InputSnapshot>
    {
      const auto what = source.Take<std::uint8_t>();
      if ((what & kNoInput) != 0U) {
        return nullptr;
      }
      if ((what & kList) != 0U) {
        list_.resize(source.Take<std::uint16_t>());
        for (auto& number : list_) {
          number = source.Take<std::uint16_t>();
        }
        if (std::ranges::any_of(list_, [this](const auto number) -> bool {
              return number >= actions_.size();
            })) {
          source.Spoil();
          return nullptr;
        }
      }
      if ((what & kMouse) != 0U) {
        mouse_ = TakeMouse(source);
      }
      const auto changed = source.Take<std::uint16_t>();
      for (auto i = 0U; i < changed && source.IsGood(); ++i) {
        const auto number = source.Take<std::uint16_t>();
        if (number >= actions_.size()) {
          source.Spoil();
          return nullptr;
        }
        TakeActionInto(source, actions_[number]);
      }
      auto present = std::vector<ActionInput> {};
      present.reserve(list_.size());
      for (const auto number : list_) {
        present.push_back(actions_[number]);
      }
      return std::make_shared<const InputSnapshot>(std::move(present), mouse_);
    }

    std::vector<ActionInput> actions_;
    std::vector<std::uint16_t> list_;
    MouseState mouse_;
    std::shared_ptr<const InputSnapshot> last_;
  };

  struct Part {
    PartKind kind {};
    std::span<const std::byte> content;
  };

  //! The next part; nothing when it is not whole.
  auto TakePart(Source& file) -> std::optional<Part>
  {
    const auto kind = file.Take<PartKind>();
    const auto size = file.Take<std::uint32_t>();
    const auto checksum = file.Take<std::uint32_t>();
    const auto content = file.TakeBytes(size);
    if (!file.IsGood() || base::ComputeCrc32(content) != checksum) {
      return std::nullopt;
    }
    return Part { .kind = kind, .content = content };
  }

} // namespace

auto ReadRecording(const std::span<const std::byte> bytes)
  -> Result<ReadRecordingResult, std::string>
{
  auto file = Source { bytes };
  if (file.Take<std::uint32_t>() != kMagic) {
    return Err(std::string { "it is no recording" });
  }
  if (const auto version = file.Take<std::uint32_t>(); version != kVersion) {
    return Err(fmt::format(
      "it has format {}, and this program reads format {}", version, kVersion));
  }
  const auto first = TakePart(file);
  if (!first || first->kind != PartKind::kOrigin) {
    return Err(std::string { "its beginning is damaged" });
  }
  auto result = ReadRecordingResult {};
  auto head = Source { first->content };
  result.recording.tick_length
    = std::chrono::nanoseconds { head.Take<std::int64_t>() };
  if (!head.IsGood()) {
    return Err(std::string { "its beginning is damaged" });
  }

  auto unpacker = Unpacker {};
  while (!file.IsAtEnd()) {
    const auto part = TakePart(file);
    if (!part) {
      result.is_cut_off = true;
      break;
    }
    auto content = Source { part->content };
    if (part->kind == PartKind::kActions) {
      unpacker.TakeActions(content);
    } else if (part->kind == PartKind::kTicks) {
      unpacker.TakeTicks(content, result.recording);
    } else if (part->kind == PartKind::kActionsOfRules) {
      // Each one has all of those before it.
      auto& actions = result.recording.actions_of_rules;
      actions.clear();
      while (content.IsGood() && !content.IsAtEnd()) {
        actions.push_back(
          data::AssetKey::FromBytes(content.Take<data::AssetKey::ByteArray>()));
      }
    } else if (part->kind == PartKind::kScene) {
      const auto seed = content.Take<std::uint64_t>();
      auto path = content.TakeText();
      auto given = content.TakeText();
      if (content.IsGood()) {
        result.recording.scenes.push_back({
          .seed = seed,
          .start = { .path = std::move(path), .given = std::move(given) },
          .begin = result.recording.ticks.size(),
        });
      }
    } else {
      content.Spoil();
    }
    if (!content.IsGood()) {
      result.is_cut_off = true;
      break;
    }
  }
  return Ok(std::move(result));
}

} // namespace oxygen::replay
