//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

#include <fmt/format.h>
#include <lua.h>

#include <Oxygen/Scripting/Bindings/Bridge/Call.h>
#include <Oxygen/Scripting/Bindings/Bridge/Conversion.h>
#include <Oxygen/Scripting/Bindings/Bridge/DescriptionBuilder.h>
#include <Oxygen/Scripting/Bindings/Bridge/Handle.h>
#include <Oxygen/Scripting/Bindings/Bridge/TypeDefinitions.h>
#include <Oxygen/Scripting/Bindings/Contracts/BindingDescription.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Settings.h>

//! \file
//! Makes the rows of the binding registry from the names of a header.

// clang-tidy removes the names of template parameters that are references: it
// takes the parentheses that it finds around their values for its own.
// NOLINTBEGIN(readability-redundant-parentheses)
namespace oxygen::scripting::bindings::bridge {

namespace detail {

  //! `(name: type, …) -> type`. The registry adds the `self` of a method.
  template <const auto& kNames>
  auto SignatureText(TypeDefinitions& types, const bool has_self) -> std::string
  {
    auto parameters = std::string {};
    [&]<std::size_t... kIndex>(std::index_sequence<kIndex...>) -> void {
      const auto add = [&]<typename T>(const std::type_identity<T> /*type*/,
                         const std::string_view name) -> void {
        if (has_self || name != "self") {
          parameters += fmt::format("{}{}: {}", parameters.empty() ? "" : ", ",
            name, Conversion<T>::Describe(types, Origin::kScript));
        }
      };
      (add(std::type_identity<std::tuple_element_t<kIndex, GivenTo<kNames>>> {},
         kNames.parameters.at(kIndex)),
        ...);
    }(std::make_index_sequence<std::tuple_size_v<GivenTo<kNames>>> {});
    return fmt::format("({}) -> {}", parameters,
      Conversion<AnswerOf<kNames>>::Describe(types, Origin::kEngine));
  }

  //! What a script can set a property to.
  template <const auto& kSetter>
  auto WrittenTypeOf(TypeDefinitions& types) -> std::string
  {
    using Given = std::tuple_element_t<1, GivenTo<kSetter>>;
    return Conversion<Given>::Describe(types, Origin::kScript);
  }

  // One function for each kind of thing that a header offers.

  template <const auto& kNames>
  auto Add(DescriptionBuilder& builder, api::Function<kNames> /*function*/)
    -> void
  {
    const auto row = BindingFunction {
      .name = kNames.name,
      .function = kCalling<kNames>,
      .signature = builder.Keep(SignatureText<kNames>(builder.Types(), false)),
      .comment = kNames.comment,
    };
    if constexpr (IsMethod<kNames>()) {
      builder.AddMethod(ClassOf<SelfOf<kNames>>(), row);
    } else {
      builder.AddFunction(row);
    }
  }

  template <const auto& kNames>
  auto Add(DescriptionBuilder& builder, api::LuauFunction<kNames> /*function*/)
    -> void
  {
    builder.AddFunction({
      .name = kNames.name,
      .function = CallingLuau<kNames>,
      .signature = kNames.type,
      .comment = kNames.comment,
    });
  }

  template <const auto& kNames, typename Operand>
  auto Add(DescriptionBuilder& builder,
    const api::Operator<kNames, Operand> operation) -> void
  {
    auto row = BindingFunction { .name = operation.name };
    if constexpr (requires { kNames.type; }) {
      row.function = CallingLuau<kNames>;
      row.signature = kNames.type;
    } else {
      row.function = kCalling<kNames>;
      row.signature
        = builder.Keep(SignatureText<kNames>(builder.Types(), true));
    }
    row.comment = kNames.comment;
    builder.AddOperator(ClassOf<Operand>(), row);
  }

  template <const auto& kNames>
  auto Add(DescriptionBuilder& builder, api::Constant<kNames> /*constant*/)
    -> void
  {
    using Value = std::remove_cvref_t<decltype(*kNames.kConstant)>;
    builder.AddField({
      .name = kNames.name,
      .type = builder.Keep(
        Conversion<Value>::Describe(builder.Types(), Origin::kEngine)),
      .comment = kNames.comment,
      .read = [](lua_State* state) -> int {
        Conversion<Value>::Write(state, *kNames.kConstant);
        return 1;
      },
    });
  }

  template <const auto& kLuauType>
  auto Add(DescriptionBuilder& builder, api::TypeAlias<kLuauType> /*type*/)
    -> void
  {
    builder.Types().Add(
      kLuauType.name, [] -> std::string { return kLuauType.definition; });
  }

  template <const auto& kGetter, const auto&... kSetter>
  auto Add(DescriptionBuilder& builder,
    api::Property<kGetter, kSetter...> /*property*/) -> void
  {
    auto type = Conversion<AnswerOf<kGetter>>::Describe(
      builder.Types(), Origin::kEngine);
    auto row = BindingField {
      .name = kGetter.name,
      .type = builder.Keep(std::move(type)),
      .comment = kGetter.comment,
      .read = kReturning<PropertyRead<kGetter>>,
    };
    ((row.write = kAssigning<PropertyWrite<kSetter>>,
       row.written_type
       = builder.Keep(WrittenTypeOf<kSetter>(builder.Types()))),
      ...);
    builder.AddProperty(ClassOf<SelfOf<kGetter>>(), row);
  }

  template <const auto& kSetter>
  auto Add(DescriptionBuilder& builder,
    api::WriteOnlyProperty<kSetter> /*property*/) -> void
  {
    const auto type = builder.Keep(WrittenTypeOf<kSetter>(builder.Types()));
    builder.AddProperty(ClassOf<SelfOf<kSetter>>(),
      {
        .name = kSetter.name,
        .type = type,
        .comment = kSetter.comment,
        .write = kAssigning<PropertyWrite<kSetter>>,
      });
  }

  template <const auto& kGetter, const auto& kSetter>
  auto Add(DescriptionBuilder& builder,
    api::SettingProperties<kGetter, kSetter> /*settings*/) -> void
  {
    using Settings = AnswerOf<kGetter>::value_type;
    api::ForEachSetting<Settings>([&](const auto index) -> void {
      using Setting = api::SettingAt<Settings, index()>;
      using Value = Setting::Value;
      auto row = BindingField {
        .name = Setting::kName,
        .type = builder.Keep(
          Conversion<Value>::Describe(builder.Types(), Origin::kEngine)),
        .comment = Setting::kComment,
        .read = kReturning<SettingRead<kGetter, index()>>,
      };
      if constexpr (Setting::kIsRefusable) {
        row.comment = builder.Keep(
          fmt::format("{} The scene can refuse it, so `{}` changes it.",
            Setting::kComment, kSetter.name));
      } else {
        // A script may set only a part of a table.
        row.written_type = builder.Keep(
          Conversion<Value>::Describe(builder.Types(), Origin::kScript));
        row.write = kAssigning<SettingWrite<kSetter, index()>>;
      }
      builder.AddProperty(ClassOf<SelfOf<kGetter>>(), row);
    });
    Add(builder, api::Function<kSetter> {});
  }

} // namespace detail

//! The rows of one header of the script API. They are made once, and stay.
template <typename Header>
auto Describe() -> std::span<const BindingNamespaceDescription>
{
  static const auto kDescription = [] -> Description {
    auto builder = DescriptionBuilder {};
    std::apply(
      [&builder](
        const auto... member) -> void { (detail::Add(builder, member), ...); },
      Header::kMembers);
    return std::move(builder).Build(Header::kPath);
  }();
  return kDescription.Rows();
}

} // namespace oxygen::scripting::bindings::bridge
// NOLINTEND(readability-redundant-parentheses)
