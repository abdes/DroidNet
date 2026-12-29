//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include <fmt/format.h>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Analysis/SimilarName.h>
#include <Oxygen/Scripting/Api/Content/ContentBindingsCommon.h>
#include <Oxygen/Scripting/Api/Input/Actions.h>
#include <Oxygen/Scripting/Api/Input/Contexts.h>
#include <Oxygen/Scripting/Api/Scene/ScriptValues.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>

namespace oxygen::scripting::api::scene {

using oxygen::scene::SceneNode;

namespace {

  template <typename T> using MaybeValue = std::optional<T>;

  //! The numbers of a list of this length, or of a vector if it has enough.
  template <std::size_t kCount>
  auto NumbersOf(const GivenValue& given) -> MaybeValue<std::vector<float>>
  {
    if (const auto* const list = std::get_if<std::vector<float>>(&given)) {
      return list->size() == kCount ? std::optional { *list } : std::nullopt;
    }
    const auto* const vector = std::get_if<Vec3>(&given);
    if (vector == nullptr || kCount > 3U) {
      return std::nullopt;
    }
    auto numbers = std::vector { vector->x, vector->y, vector->z };
    numbers.resize(kCount);
    return numbers;
  }

  auto AssetOf(const GivenValue& given, const data::AssetType kind)
    -> MaybeValue<data::ScriptAssetParam>
  {
    auto asset = data::ScriptAssetParam { .key = {}, .asset_type = kind };
    if (const auto* const action = std::get_if<input::InputAction>(&given);
      action != nullptr && kind == data::AssetType::kInputAction) {
      asset.key = action->Key();
      return asset;
    }
    if (const auto* const context = std::get_if<input::InputContext>(&given);
      context != nullptr && kind == data::AssetType::kInputMappingContext) {
      asset.key = context->Key();
      return asset;
    }
    const auto* const text = std::get_if<std::string>(&given);
    const auto key
      = text != nullptr ? bindings::TryParseAssetGuid(*text) : std::nullopt;
    if (!key) {
      return std::nullopt;
    }
    asset.key = *key;
    return asset;
  }

  //! What a parameter gets whose usual value is of type T, and what it takes.
  template <typename T> struct Taking;

  template <> struct Taking<bool> {
    static constexpr auto kKind = "true or false";
    static auto From(const GivenValue& given, bool /*usual*/)
      -> MaybeValue<bool>
    {
      const auto* const value = std::get_if<bool>(&given);
      return value != nullptr ? std::optional { *value } : std::nullopt;
    }
  };
  template <> struct Taking<std::int32_t> {
    static constexpr auto kKind = "a whole number";
    static auto From(const GivenValue& given, std::int32_t /*usual*/)
      -> MaybeValue<std::int32_t>
    {
      using Limits = std::numeric_limits<std::int32_t>;
      const auto* const number = std::get_if<double>(&given);
      const auto fits = number != nullptr && std::trunc(*number) == *number
        && *number >= Limits::min() && *number <= Limits::max();
      return fits ? std::optional { static_cast<std::int32_t>(*number) }
                  : std::nullopt;
    }
  };
  template <> struct Taking<float> {
    static constexpr auto kKind = "a number";
    static auto From(const GivenValue& given, float /*usual*/)
      -> MaybeValue<float>
    {
      const auto* const number = std::get_if<double>(&given);
      return number != nullptr ? std::optional { static_cast<float>(*number) }
                               : std::nullopt;
    }
  };
  template <> struct Taking<std::string> {
    static constexpr auto kKind = "a string";
    static auto From(const GivenValue& given, const std::string& /*usual*/)
      -> MaybeValue<std::string>
    {
      const auto* const text = std::get_if<std::string>(&given);
      return text != nullptr ? std::optional { *text } : std::nullopt;
    }
  };
  template <> struct Taking<Vec2> {
    static constexpr auto kKind = "a vector, or a list of 2 numbers";
    static auto From(const GivenValue& given, const Vec2& /*usual*/)
      -> MaybeValue<Vec2>
    {
      return NumbersOf<2U>(given).transform(
        [](const auto& n) -> Vec2 { return { n.at(0U), n.at(1U) }; });
    }
  };
  template <> struct Taking<Vec3> {
    static constexpr auto kKind = "a vector";
    static auto From(const GivenValue& given, const Vec3& /*usual*/)
      -> MaybeValue<Vec3>
    {
      return NumbersOf<3U>(given).transform(
        [](const auto& n) -> Vec3 { return { n.at(0U), n.at(1U), n.at(2U) }; });
    }
  };
  template <> struct Taking<Vec4> {
    static constexpr auto kKind = "a list of 4 numbers";
    static auto From(const GivenValue& given, const Vec4& /*usual*/)
      -> MaybeValue<Vec4>
    {
      return NumbersOf<4U>(given).transform([](const auto& n) -> Vec4 {
        return { n.at(0U), n.at(1U), n.at(2U), n.at(3U) };
      });
    }
  };
  template <> struct Taking<data::ScriptAssetParam> {
    static constexpr auto kKind = "an asset of the kind that it declares";
    static auto From(const GivenValue& given,
      const data::ScriptAssetParam& usual) -> MaybeValue<data::ScriptAssetParam>
    {
      return AssetOf(given, usual.asset_type);
    }
  };

  //! A node that is gone, or of another scene, is no node.
  auto IsBeside(const SceneNode& node, const SceneNode& owner) -> bool
  {
    return node.GetHandle().GetSceneId() == owner.GetHandle().GetSceneId()
      && node.IsAlive();
  }

  auto MustBe(const std::string_view kind) -> Mistake
  {
    return { .subject = {}, .message = fmt::format("must be {}", kind) };
  }

  // NOLINTNEXTLINE(bugprone-easily-swappable-parameters): both are texts.
  auto NotDeclared(const std::string_view name, const std::string_view what,
    const std::vector<std::string_view>& declared) -> Mistake
  {
    const auto meant = FindSimilarName(name, declared);
    return {
      .subject = {},
      .message = fmt::format("is not {}{}", what,
        meant.empty() ? "" : fmt::format(". Did you mean '{}'?", meant)),
    };
  }

} // namespace

auto ToSlotValue(const data::ScriptAsset& script, const std::string_view name,
  const GivenValue& given, const SceneNode& owner) -> Result<SlotValue, Mistake>
{
  const auto declared = script.TryGetParameter(name);
  if (!declared) {
    auto names = std::vector<std::string_view> {};
    for (const auto entry : script.Parameters()) {
      names.push_back(entry.key);
    }
    return Err(NotDeclared(name, "a parameter of the script", names));
  }
  return Fit(declared->get(), given, owner);
}

auto ToMessageValues(const data::ScriptMessage& declared,
  const GivenParams& given, const SceneNode& owner)
  -> Result<MessageValues, Mistake>
{
  const auto within = [](const std::string& name, Mistake mistake) -> Mistake {
    mistake.subject = mistake.subject.empty()
      ? "values." + name
      : "values." + name + "." + mistake.subject;
    return mistake;
  };
  for (const auto& [name, _] : given.Entries()) {
    if (std::ranges::contains(
          declared.values, name, &data::ScriptMessageValue::name)) {
      continue;
    }
    auto names = std::vector<std::string_view> {};
    for (const auto& value : declared.values) {
      names.push_back(value.name);
    }
    return Err(within(name,
      NotDeclared(name, fmt::format("a value of '{}'", declared.name), names)));
  }
  auto values = MessageValues {};
  values.reserve(declared.values.size());
  for (const auto& value : declared.values) {
    const auto entry = std::ranges::find(
      given.Entries(), value.name, &GivenParams::Entry::first);
    if (entry == given.Entries().end()) {
      if (!value.has_default) {
        return Err(within(value.name,
          {
            .subject = {},
            .message = fmt::format("must be given with '{}'", declared.name),
          }));
      }
      values.emplace_back(
        value.name, SlotValue { .value = value.usual, .node = {} });
      continue;
    }
    auto fitting = Fit(value.usual, entry->second, owner);
    if (!fitting) {
      return Err(within(value.name, std::move(fitting).error()));
    }
    values.emplace_back(value.name, *std::move(fitting));
  }
  return Ok(std::move(values));
}

auto Fit(const data::ScriptParam& declared, const GivenValue& given,
  const SceneNode& owner) -> Result<SlotValue, Mistake>
{
  return std::visit(
    [&]<typename T>(const T& usual) -> Result<SlotValue, Mistake> {
      if constexpr (std::is_same_v<T, data::ScriptNodeParam>) {
        const auto* const node = std::get_if<SceneNode>(&given);
        if (node == nullptr) {
          return Err(MustBe("a SceneNode"));
        }
        if (!IsBeside(*node, owner)) {
          return Ok(
            SlotValue { .value = data::ScriptNodeParam {}, .node = {} });
        }
        // The slot is bound to the node. The number only says that there is
        // one.
        return Ok(SlotValue {
          .value = data::ScriptNodeParam { .node_index = 0U },
          .node = *node,
        });
      } else {
        auto value = Taking<T>::From(given, usual);
        if (!value) {
          return Err(MustBe(Taking<T>::kKind));
        }
        return Ok(SlotValue { .value = *std::move(value), .node = {} });
      }
    },
    declared);
}

auto Assign(SceneNode& node, const SceneNode::Scripting::Slot& slot,
  const std::string_view name, const SlotValue& value) -> void
{
  auto scripting = node.GetScripting();
  if (value.node) {
    scripting.BindNodeParameter(slot, name, *value.node);
  }
  scripting.SetParameter(slot, name, value.value);
}

} // namespace oxygen::scripting::api::scene
