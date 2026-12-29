//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>

#include <fmt/format.h>
#include <lua.h>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Scripting/Bindings/Bridge/CallObserver.h>
#include <Oxygen/Scripting/Bindings/Bridge/Conversion.h>
#include <Oxygen/Scripting/Bindings/Bridge/Handle.h>
#include <Oxygen/Scripting/Bindings/Bridge/Mistakes.h>
#include <Oxygen/Scripting/Bindings/Bridge/PermitIssuer.h>
#include <Oxygen/Scripting/Bindings/Bridge/StackValue.h>
#include <Oxygen/Scripting/Bindings/Contracts/BindingDescription.h>
#include <Oxygen/Scripting/Bindings/EventRuntime.h>
#include <Oxygen/Scripting/Bindings/ScriptPhase.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Changes.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Refusal.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Settings.h>

//! \file
//! The ways from Luau to a function of the script API, and back. All of them go
//! through `CheckedCall`, so the promises of the API are kept in one place.

// clang-tidy removes the names of template parameters that are references: it
// takes the parentheses that it finds around their values for its own.
// NOLINTBEGIN(readability-redundant-parentheses)
namespace oxygen::scripting::bindings::bridge {

using MaybeMistake = std::optional<api::Mistake>;

//=== What a function takes and returns ===---------------------------------//

namespace detail {

  template <typename Function> struct Signature;
  template <typename Answer, typename PermitType, typename... Parameters>
  struct Signature<Answer (*const)(const PermitType&, Parameters...)> {
    using Returned = Answer;
    using Permit = PermitType;
    using Given = std::tuple<std::remove_cvref_t<Parameters>...>;
  };
  template <const auto& kNames>
  using SignatureOf
    = Signature<decltype(std::remove_cvref_t<decltype(kNames)>::kFunction)>;

  template <typename T> struct AnswerIn {
    using Type = T;
  };
  template <> struct AnswerIn<void> {
    using Type = NoAnswer;
  };
  template <typename T> struct AnswerIn<Result<T, api::Mistake>> {
    using Type = T;
  };
  template <typename T> struct AnswerIn<Result<T, api::Failure>> {
    using Type = Result<T, api::Refusal>;
  };

  template <typename T> inline constexpr bool kIsRefusable = false;
  template <typename T>
  inline constexpr bool kIsRefusable<Result<T, api::Refusal>> = true;

} // namespace detail

template <const auto& kNames>
using PermitOf = detail::SignatureOf<kNames>::Permit;

//! What a script gives to a function, as a tuple of types without references.
template <const auto& kNames>
using GivenTo = detail::SignatureOf<kNames>::Given;

//! What a function returns, when it does not return a mistake.
template <const auto& kNames>
using AnswerOf
  = detail::AnswerIn<typename detail::SignatureOf<kNames>::Returned>::Type;

//! The handle that has a method or a property.
template <const auto& kNames>
using SelfOf = std::tuple_element_t<0, GivenTo<kNames>>;

//! Whether a function belongs to the handle that it takes first.
template <const auto& kNames> consteval auto IsMethod() -> bool
{
  return !kNames.parameters.empty() && kNames.parameters.front() == "self";
}

//=== Arguments ===---------------------------------------------------------//

//! An argument between the script and the function.
template <typename T> class Argument {
public:
  auto Read(const StackValue& value) -> MaybeMistake
  {
    auto read = Conversion<T>::Read(value);
    if (!read) {
      return std::move(read).error();
    }
    value_ = *std::move(read);
    return std::nullopt;
  }
  [[nodiscard]] auto Get() -> T& { return value_; }

private:
  T value_ {};
};

template <HandleType T> class Argument<T> {
public:
  auto Read(const StackValue& value) -> MaybeMistake
  {
    auto mistake = ReadSelf(value);
    return mistake ? std::move(mistake) : FindFault(*thing_);
  }

  //! Reads the handle whose member is used.
  auto ReadSelf(const StackValue& value) -> MaybeMistake
  {
    thing_ = Handle<T>::Find(value);
    if (thing_ == nullptr) {
      return WrongType(value, fmt::format("a {}", Handle<T>::kName));
    }
    return std::nullopt;
  }
  [[nodiscard]] auto Get() -> T& { return *thing_; }

private:
  //! Luau has the thing. It is an argument, so it stays during the call.
  observer_ptr<T> thing_;
};

namespace detail {
  template <typename Given> struct ArgumentsFor;
  template <typename... Given> struct ArgumentsFor<std::tuple<Given...>> {
    using Type = std::tuple<Argument<Given>...>;
  };
} // namespace detail

template <const auto& kNames>
using ArgumentsOf = detail::ArgumentsFor<GivenTo<kNames>>::Type;

//=== The call ===----------------------------------------------------------//

namespace detail {

  //! Whether the function may be called in this phase. Only scripts that are
  //! not optimized are checked.
  template <const auto& kNames>
  auto CheckPhase(lua_State* state) -> MaybeMistake
  {
    using Permit = PermitOf<kNames>;
    // Most functions only ask, and may always do so.
    if constexpr (!std::ranges::all_of(kScriptPhases, Permit::Allows)) {
      const auto phase = GetPhaseToCheck(state);
      if (phase && !Permit::Allows(*phase)) {
        return NotAllowed(*phase, Permit::kAllowed);
      }
    }
    return std::nullopt;
  }

  //! Tells a mistake from a refusal.
  template <typename Answer, typename T>
  auto FromFailure(Result<T, api::Failure>&& returned)
    -> Result<Answer, api::Mistake>
  {
    if (returned) {
      if constexpr (std::is_void_v<T>) {
        return Ok(Answer {});
      } else {
        return Ok(Answer { Ok(*std::move(returned)) });
      }
    }
    auto failure = std::move(returned).error();
    if (auto* const mistake = std::get_if<api::Mistake>(&failure)) {
      return Err(std::move(*mistake));
    }
    return Ok(Answer { Err(std::get<api::Refusal>(std::move(failure))) });
  }

  //! Calls a function that may run.
  template <const auto& kNames>
  auto Call(lua_State* state, ArgumentsOf<kNames>& arguments)
    -> Result<AnswerOf<kNames>, api::Mistake>
  {
    using Answer = AnswerOf<kNames>;
    using Returned = SignatureOf<kNames>::Returned;
    return std::apply(
      [state](auto&... argument) -> Result<Answer, api::Mistake> {
        const auto permit = api::PermitIssuer::Issue<PermitOf<kNames>>(state);
        if constexpr (std::same_as<Answer, NoAnswer>) {
          kNames.kFunction(permit, argument.Get()...);
          return Ok(NoAnswer {});
        } else {
          auto returned = kNames.kFunction(permit, argument.Get()...);
          if constexpr (std::same_as<Returned, Answer>) {
            return Ok(std::move(returned));
          } else if constexpr (std::same_as<Returned,
                                 Result<Answer, api::Mistake>>) {
            return returned;
          } else {
            return FromFailure<Answer>(std::move(returned));
          }
        }
      },
      arguments);
  }

} // namespace detail

//! Calls a function whose arguments have been read.
/*!
 It checks the phase, unless scripts are optimized. Whether a thing is still
 there, and what it allows, is for the function to answer, and it has that from
 the engine.
*/
template <const auto& kNames>
auto CheckedCall(lua_State* state, ArgumentsOf<kNames>& arguments)
  -> Result<AnswerOf<kNames>, api::Mistake>
{
  if (auto mistake = detail::CheckPhase<kNames>(state)) {
    return Err(*std::move(mistake));
  }
  return detail::Call<kNames>(state, arguments);
}

//! The same for an assignment, which has no answer.
/*!
 What the scene can refuse has no assignment. So when the answer is no, the
 thing is gone. That happens in a correct game, and the script goes on.
*/
template <const auto& kSetter>
auto CheckedAssignment(lua_State* state, ArgumentsOf<kSetter>& arguments)
  -> MaybeMistake
{
  const auto answer = CheckedCall<kSetter>(state, arguments);
  return answer ? std::nullopt : MaybeMistake { answer.error() };
}

//=== The ways into it ===--------------------------------------------------//

// Each way has the name that a message begins with, how a script writes it, and
// `Run`, which leaves its result on the stack or returns the mistake.

namespace detail {

  constexpr int kSelf = 1;
  //! Luau calls `__newindex` with the handle, the name and the value.
  constexpr int kAssigned = 3;

  template <typename Self>
  auto PropertyName(const std::string_view name) -> std::string
  {
    return fmt::format("{}.{}", Handle<Self>::kName, name);
  }

} // namespace detail

//! A function, or a method: `node:detach_light()`.
template <const auto& kNames> struct FunctionCall {
  static constexpr auto kForm = CallForm::kFunction;

  static auto Name() -> std::string { return kNames.full_name; }

  static auto Run(lua_State* state) -> MaybeMistake
  {
    auto arguments = ArgumentsOf<kNames> {};
    if (auto mistake = ReadAll(state, arguments)) {
      return mistake;
    }
    const auto answer = CheckedCall<kNames>(state, arguments);
    if (!answer) {
      return answer.error();
    }
    Conversion<AnswerOf<kNames>>::Write(state, *answer);
    return std::nullopt;
  }

private:
  //! Whoever writes a point gives something else as `self`.
  static auto NeedsColon() -> api::Mistake
  {
    return {
      .subject = {},
      .message = fmt::format(
        "needs a colon: write ':{0}(...)' and not '.{0}(...)'", kNames.name),
    };
  }

  //! Reads the arguments in their order, up to the first that is wrong.
  static auto ReadAll(lua_State* state, ArgumentsOf<kNames>& arguments)
    -> MaybeMistake
  {
    auto mistake = MaybeMistake {};
    const auto read = [&](auto& argument, const std::string_view name,
                        const int position) -> bool {
      const auto value = StackValue { state, position };
      if constexpr (requires { argument.ReadSelf(value); }) {
        if (name == "self") {
          mistake = argument.ReadSelf(value) ? MaybeMistake { NeedsColon() }
                                             : std::nullopt;
          return !mistake.has_value();
        }
      }
      mistake = argument.Read(value);
      if (mistake && mistake->subject.empty()) {
        mistake->subject = name;
      }
      return !mistake.has_value();
    };
    std::apply(
      [&read](auto&... argument) -> void {
        auto index = std::size_t { 0 };
        const auto next = [&](auto& each) -> bool {
          const auto name = kNames.parameters.at(index++);
          return read(each, name, static_cast<int>(index));
        };
        static_cast<void>((next(argument) && ...));
      },
      arguments);
    return mistake;
  }
};

//! A property that is read: `light.kind`.
template <const auto& kGetter> struct PropertyRead {
  static constexpr auto kForm = CallForm::kRead;

  static auto Name() -> std::string { return kGetter.full_name; }

  static auto Run(lua_State* state) -> MaybeMistake
  {
    auto arguments = ArgumentsOf<kGetter> {};
    auto& [self] = arguments;
    if (auto mistake = self.ReadSelf(StackValue { state, detail::kSelf })) {
      return mistake;
    }
    const auto answer = CheckedCall<kGetter>(state, arguments);
    if (!answer) {
      return answer.error();
    }
    Conversion<AnswerOf<kGetter>>::Write(state, *answer);
    return std::nullopt;
  }
};

//! A property that is set: `node.name = "Crane"`.
template <const auto& kSetter> struct PropertyWrite {
  static constexpr auto kForm = CallForm::kAssignment;

  static auto Name() -> std::string { return kSetter.full_name; }

  static auto Run(lua_State* state) -> MaybeMistake
  {
    auto arguments = ArgumentsOf<kSetter> {};
    auto& [self, value] = arguments;
    if (auto mistake = self.ReadSelf(StackValue { state, detail::kSelf })) {
      return mistake;
    }
    if (auto mistake = value.Read(StackValue { state, detail::kAssigned })) {
      return mistake;
    }
    return CheckedAssignment<kSetter>(state, arguments);
  }
};

//! One setting that is read: `light.range`. No table is made of the others.
template <const auto& kGetter, std::size_t kIndex> struct SettingRead {
  using Settings = AnswerOf<kGetter>::value_type;
  using Setting = api::SettingAt<Settings, kIndex>;
  static constexpr auto kForm = CallForm::kRead;

  static auto Name() -> std::string
  {
    return detail::PropertyName<SelfOf<kGetter>>(Setting::kName);
  }

  static auto Run(lua_State* state) -> MaybeMistake
  {
    auto arguments = ArgumentsOf<kGetter> {};
    auto& [self] = arguments;
    if (auto mistake = self.ReadSelf(StackValue { state, detail::kSelf })) {
      return mistake;
    }
    const auto settings = CheckedCall<kGetter>(state, arguments);
    if (!settings) {
      return settings.error();
    }
    const bool is_there = settings->has_value()
      && Setting::Access(**settings, [state](const auto& value) -> void {
           using Value = std::remove_cvref_t<decltype(value)>;
           Conversion<Value>::Write(state, value);
         });
    if (!is_there) {
      lua_pushnil(state);
    }
    return std::nullopt;
  }
};

//! One setting that is set: `light.range = 12`. It is as if a table had named
//! only this one.
template <const auto& kSetter, std::size_t kIndex> struct SettingWrite {
  using Changes = std::tuple_element_t<1, GivenTo<kSetter>>;
  using Setting = api::SettingAt<typename Changes::Target, kIndex>;
  static constexpr auto kForm = CallForm::kAssignment;

  static auto Name() -> std::string
  {
    return detail::PropertyName<SelfOf<kSetter>>(Setting::kName);
  }

  static auto Run(lua_State* state) -> MaybeMistake
  {
    auto arguments = ArgumentsOf<kSetter> {};
    auto& [self, changes] = arguments;
    if (auto mistake = self.ReadSelf(StackValue { state, detail::kSelf })) {
      return mistake;
    }
    auto& change = changes.Get().template At<kIndex>();
    using Change = std::remove_reference_t<decltype(change)>::value_type;
    auto read
      = Conversion<Change>::Read(StackValue { state, detail::kAssigned });
    if (!read) {
      return std::move(read).error();
    }
    change = *std::move(read);
    return CheckedAssignment<kSetter>(state, arguments);
  }
};

namespace detail {
  template <typename Way> auto Try(lua_State* state) -> bool
  {
    CallObserver::Report(state, Way::Name, Way::kForm);
    const auto mistake = Way::Run(state);
    if (mistake) {
      PushMistake(state, Way::Name(), *mistake);
    }
    return !mistake.has_value();
  }
} // namespace detail

//! The function that Luau calls for a way that leaves a result.
template <typename Way>
inline constexpr LuaFunction kReturning = Raising<detail::Try<Way>, 1>;

//! How many values a function gives to the script. Only a refusal has a second
//! one, so only then they have to be counted.
template <const auto& kNames>
inline constexpr int kResultsOf = [] consteval -> int {
  if (std::same_as<AnswerOf<kNames>, NoAnswer>) {
    return 0;
  }
  return detail::kIsRefusable<AnswerOf<kNames>> ? kAllPushed : 1;
}();

//! The function that Luau calls for a function of the script API.
template <const auto& kNames>
inline constexpr LuaFunction kCalling
  = Raising<detail::Try<FunctionCall<kNames>>, kResultsOf<kNames>>;

//! The same for a function that takes its arguments from Luau itself.
template <const auto& kNames> auto CallingLuau(lua_State* state) -> int
{
  static constexpr auto kName = [] -> std::string { return kNames.full_name; };
  CallObserver::Report(state, kName, CallForm::kFunction);
  return kNames.kFunction(state);
}

//! The function that Luau calls for a way that leaves none.
template <typename Way>
inline constexpr LuaFunction kAssigning = Raising<detail::Try<Way>, 0>;

//=== What the generated checks ask ===-------------------------------------//

template <typename T>
inline constexpr bool IsSetting = Readable<T> && Writable<T>;

template <const auto& kNames, std::size_t kIndex>
inline constexpr bool IsParameter
  = Readable<std::tuple_element_t<kIndex, GivenTo<kNames>>>;

template <const auto& kNames>
inline constexpr bool IsAnswer = Writable<AnswerOf<kNames>>;

} // namespace oxygen::scripting::bindings::bridge
// NOLINTEND(readability-redundant-parentheses)
