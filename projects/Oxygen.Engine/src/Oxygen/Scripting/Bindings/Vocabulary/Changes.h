//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <tuple>

#include <fmt/format.h>

#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Settings.h>

namespace oxygen::scripting::api {

template <typename Settings> class Changes;

namespace detail {

  template <typename Value> struct ChangeOf {
    using Type = std::optional<Value>;
  };
  template <SettingsType Value> struct ChangeOf<Value> {
    using Type = std::optional<Changes<Value>>;
  };

  template <typename Collected> struct ChangesOf;
  template <typename... Settings> struct ChangesOf<std::tuple<Settings...>> {
    using Type
      = std::tuple<typename ChangeOf<typename Settings::Value>::Type...>;
  };

  //! Gives a setting its new value, or changes the settings inside it.
  template <typename Value>
  auto Take(Value& value, const Value& change) -> std::optional<Mistake>
  {
    value = change;
    return std::nullopt;
  }
  template <typename Value>
  auto Take(Value& value, const Changes<Value>& change)
    -> std::optional<Mistake>
  {
    return change.ApplyTo(value);
  }

} // namespace detail

//! The settings that a script has named, and only these.
/*!
 A struct inside the settings is changed in the same way: what the script does
 not name in it stays as it is.

 A header of the script API only declares functions that take it. The names of
 `Settings` are needed where it is used.
*/
template <typename Settings> class Changes {
  static_assert(detail::HasDistinctNames<Settings>(),
    "Two settings have the same name in a script. The one in the member that "
    "ScriptView puts beside the others needs another name");

public:
  using Target = Settings;

  //! The change of the setting with an index, or an empty optional.
  template <std::size_t kIndex> auto At(this auto& self) -> auto&
  {
    return std::get<kIndex>(self.changes_);
  }

  //! Sets in \p settings what the script has named.
  /*!
   A setting that the present kind does not have is a mistake. Then \p settings
   may be changed in part, so it has to be a copy.
  */
  [[nodiscard]] auto ApplyTo(Settings& settings) const -> std::optional<Mistake>
  {
    auto mistake = std::optional<Mistake> {};
    ForEachSetting<Settings>([&](const auto index) -> void {
      using Setting = SettingAt<Settings, index()>;
      const auto& change = this->template At<index()>();
      if (!change || mistake) {
        return;
      }
      const bool is_there = Setting::Access(settings,
        [&](auto& value) -> void { mistake = detail::Take(value, *change); });
      if (!is_there) {
        mistake = Mistake {
          .subject = Setting::kName,
          .message
          = fmt::format("is not a setting of {}", NameOfKind(settings)),
        };
      }
    });
    return mistake;
  }

private:
  detail::ChangesOf<SettingsOf<Settings>>::Type changes_;
};

} // namespace oxygen::scripting::api
