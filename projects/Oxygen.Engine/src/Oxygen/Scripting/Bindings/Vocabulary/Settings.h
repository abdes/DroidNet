//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>

#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>

//! \file
//! Settings as a script sees them: one flat list, `SettingsOf`. Whoever reads,
//! writes or describes settings walks through it, and does not have to know how
//! the engine has arranged them.
//!
//! Each setting is a type of its own, and has no values but constants. So the
//! list is made without calling anything.

namespace oxygen::scripting::api {

namespace detail {

  template <typename T> inline constexpr bool kIsSettings = false;
  template <typename T>
    requires requires { Fields<T>::kAll; }
  inline constexpr bool kIsSettings<T> = true;
  template <typename... Kinds>
  inline constexpr bool kIsSettings<std::variant<Kinds...>>
    = (kIsSettings<Kinds> && ...);

  template <typename T> struct Collect;

  template <typename... Settings>
  consteval auto NamesOf(std::type_identity<std::tuple<Settings...>> /*list*/)
    -> std::array<std::string_view, sizeof...(Settings)>
  {
    return { std::string_view(Settings::kName)... };
  }

} // namespace detail

//! What a script writes as a table: a struct, or a `std::variant` of structs
//! for a thing of which there are several kinds.
template <typename T>
concept SettingsType = detail::kIsSettings<T>;

//! All settings of `T`, as the types of a tuple. Each has a `kName`, a
//! `kComment`, the type of its `Value`, `kIsRefusable`, and `Access`.
template <SettingsType T> using SettingsOf = detail::Collect<T>::Type;

template <SettingsType T, std::size_t kIndex>
using SettingAt = std::tuple_element_t<kIndex, SettingsOf<T>>;

template <SettingsType T>
inline constexpr std::size_t kSettingCount = std::tuple_size_v<SettingsOf<T>>;

//! The names of all settings of `T`, in the same order.
template <SettingsType T>
inline constexpr auto kSettingNames
  = detail::NamesOf(std::type_identity<SettingsOf<T>> {});

//! The index of a setting, or `kSettingCount` when there is none.
template <SettingsType T>
constexpr auto FindSetting(const std::string_view name) -> std::size_t
{
  const auto found = std::ranges::find(kSettingNames<T>, name);
  return static_cast<std::size_t>(
    std::ranges::distance(kSettingNames<T>.begin(), found));
}

//! Calls \p visit with the index of each setting, as a constant.
template <SettingsType T, typename Visit>
constexpr auto ForEachSetting(const Visit& visit) -> void
{
  [&]<std::size_t... kIndex>(std::index_sequence<kIndex...>) -> void {
    (visit(std::integral_constant<std::size_t, kIndex> {}), ...);
  }(std::make_index_sequence<kSettingCount<T>> {});
}

//! What the definitions and the messages call the type of \p settings. Of
//! several kinds, it is the one that they have now.
template <SettingsType T>
constexpr auto NameOfKind(const T& settings) -> std::string_view
{
  if constexpr (requires { Fields<T>::kName; }) {
    return Fields<T>::kName;
  } else {
    return std::visit(
      [](const auto& kind) -> std::string_view { return NameOfKind(kind); },
      settings);
  }
}

//=== Settings ===----------------------------------------------------------//

namespace detail {

  //! Whether the `ScriptView` of its struct names a field as refusable.
  template <typename FieldType> consteval auto IsRefusable() -> bool
  {
    using View = ScriptView<typename FieldType::Owner>;
    if constexpr (requires { View::kRefusable; }) {
      constexpr auto kIsIt = [](const auto member) -> bool {
        if constexpr (std::same_as<decltype(member),
                        const decltype(FieldType::kMember)>) {
          return member == FieldType::kMember;
        } else {
          return false;
        }
      };
      return std::apply(
        [&](const auto... member) -> bool { return (kIsIt(member) || ...); },
        View::kRefusable);
    } else {
      return false;
    }
  }

} // namespace detail

//! A field of a struct. `kOuter` leads to its struct, when this is a member of
//! another that has its fields beside its own.
template <typename FieldType, auto... kOuter> struct Setting {
private:
  static constexpr auto kField
    = std::get<FieldType>(Fields<typename FieldType::Owner>::kAll);

public:
  using Value = FieldType::Value;
  static constexpr const char* kName = kField.name;
  static constexpr std::string_view kComment = kField.comment;
  static constexpr bool kIsRefusable = detail::IsRefusable<FieldType>();

  //! Calls \p visit with the value, and says that there is one.
  template <typename Settings, typename Visit>
  static constexpr auto Access(Settings& settings, const Visit& visit) -> bool
  {
    visit((settings.*....*kOuter).*FieldType::kMember);
    return true;
  }
};

namespace detail {

  //! Whether a struct has a setting.
  template <SettingsType T>
  consteval auto Has(const std::string_view name) -> bool
  {
    return FindSetting<T>(name) < kSettingCount<T>;
  }

  //! Whether a struct has a setting that the scene can refuse.
  template <SettingsType T>
  consteval auto Refuses(const std::string_view name) -> bool
  {
    return [&]<typename... Settings>(
             std::type_identity<std::tuple<Settings...>> /*list*/) -> bool {
      return ((Settings::kIsRefusable && name == Settings::kName) || ...);
    }(std::type_identity<SettingsOf<T>> {});
  }

  template <typename Variant> struct KindsOf;
  template <typename... Kinds> struct KindsOf<std::variant<Kinds...>> {
    static consteval auto AnyRefuses(const std::string_view name) -> bool
    {
      return (Refuses<Kinds>(name) || ...);
    }
  };

} // namespace detail

//! A setting of a variant. `First` is that of the first kind that has it.
template <typename Variant, typename First> struct KindSetting {
  using Value = First::Value;
  static constexpr const char* kName = First::kName;
  static constexpr std::string_view kComment = First::kComment;
  static constexpr bool kIsRefusable
    = detail::KindsOf<Variant>::AnyRefuses(First::kName);

  //! Calls \p visit with the value. False when the present kind has none.
  template <typename Settings, typename Visit>
  static constexpr auto Access(Settings& settings, const Visit& visit) -> bool
  {
    return std::visit(
      [&visit](auto& kind) -> bool {
        using Kind = std::remove_cvref_t<decltype(kind)>;
        if constexpr (detail::Has<Kind>(First::kName)) {
          using Found = SettingAt<Kind, FindSetting<Kind>(First::kName)>;
          static_assert(std::same_as<typename Found::Value, Value>,
            "a setting has the same type in each kind that has it");
          return Found::Access(kind, visit);
        } else {
          return false;
        }
      },
      settings);
  }
};

//=== How the list is made ===----------------------------------------------//

namespace detail {

  template <typename... Lists>
  using Joined = decltype(std::tuple_cat(std::declval<Lists>()...));

  // The fields of a struct.

  template <auto...> struct Path { };

  //! Whether the fields of a member stand beside those of its struct.
  template <typename FieldType>
  concept StandsBeside = requires {
    requires std::same_as<Path<FieldType::kMember>,
      Path<ScriptView<typename FieldType::Owner>::kBeside>>;
  };

  template <typename List, auto... kOuter> struct FromFields;

  template <typename FieldType, auto... kOuter> struct FromField {
    using Type = std::tuple<Setting<FieldType, kOuter...>>;
  };
  template <StandsBeside FieldType, auto... kOuter>
  struct FromField<FieldType, kOuter...> {
    using Type = FromFields<decltype(Fields<typename FieldType::Value>::kAll),
      kOuter..., FieldType::kMember>::Type;
  };

  template <typename... FieldTypes, auto... kOuter>
  struct FromFields<const std::tuple<FieldTypes...>, kOuter...> {
    using Type = Joined<typename FromField<FieldTypes, kOuter...>::Type...>;
  };

  template <typename T> struct Collect {
    using Type = FromFields<decltype(Fields<T>::kAll)>::Type;
  };

  // The kinds of a variant, one after the other.

  template <typename Added, typename Known>
  inline constexpr bool kIsKnown = false;
  template <typename Added, typename... Known>
  inline constexpr bool kIsKnown<Added, std::tuple<Known...>>
    = ((std::string_view(Added::kName) == std::string_view(Known::kName))
      || ...);

  //! `Known`, and what the settings of one more kind add to it.
  template <typename Variant, typename Known, typename List> struct AddKind;
  template <typename Variant, typename Known, typename... Settings>
  struct AddKind<Variant, Known, std::tuple<Settings...>> {
    using Type = Joined<Known,
      std::conditional_t<kIsKnown<Settings, Known>, std::tuple<>,
        std::tuple<KindSetting<Variant, Settings>>>...>;
  };

  template <typename Variant, typename Known, typename... Kinds>
  struct FromKinds {
    using Type = Known;
  };
  template <typename Variant, typename Known, typename Kind, typename... Rest>
  struct FromKinds<Variant, Known, Kind, Rest...> {
    using Type = FromKinds<Variant,
      typename AddKind<Variant, Known, typename Collect<Kind>::Type>::Type,
      Rest...>::Type;
  };

  template <typename... Kinds> struct Collect<std::variant<Kinds...>> {
    using Type
      = FromKinds<std::variant<Kinds...>, std::tuple<>, Kinds...>::Type;
  };

  //! Whether each name that a script can write means one setting only.
  template <typename T> consteval auto HasDistinctNames() -> bool
  {
    return std::ranges::all_of(
      kSettingNames<T>, [](const std::string_view name) -> bool {
        return std::ranges::count(kSettingNames<T>, name) == 1;
      });
  }

} // namespace detail

} // namespace oxygen::scripting::api
