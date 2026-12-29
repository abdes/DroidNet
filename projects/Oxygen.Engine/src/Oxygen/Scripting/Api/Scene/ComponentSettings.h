//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>
#include <utility>
#include <variant>

#include <fmt/format.h>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Changes.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Refusal.h>

//! \file
//! For what a node has one of, in one of several kinds: its light, its camera.
//! `Component` is the interface that the node gives for one kind, such as
//! `node.GetLight<SpotLight>()`.

namespace oxygen::scripting::api::scene {

//! Settings that make no sense are a mistake. The rest depends on the scene:
//! the node is gone, it has one already, or another light has the place in the
//! sky. Only the field tells them apart (#282).
inline auto FailureOf(const oxygen::scene::EditError& why) -> Failure
{
  const bool is_refusal = why.conflicting_node.IsValid() || why.field == "node"
    || why.field == "type";
  if (is_refusal) {
    return Refusal {};
  }
  return Mistake {
    .subject = why.field,
    .message = fmt::format("is refused: {}", why.message),
  };
}

//! Gives it to the node. What a script does not name has its usual value.
template <typename Component>
auto AttachWith(Component component,
  const std::optional<typename Component::Settings>& settings)
  -> Result<void, Failure>
{
  auto why = oxygen::scene::EditError {};
  if (!component.Attach(
        settings.value_or(typename Component::Settings {}), &why)) {
    return Err(FailureOf(why));
  }
  return {};
}

template <typename Component>
auto SetWith(Component component, const typename Component::Settings& settings)
  -> Result<void, Failure>
{
  auto why = oxygen::scene::EditError {};
  if (!component.Set(settings, &why)) {
    return Err(FailureOf(why));
  }
  return {};
}

//! The settings of the kind that the node has, or nothing.
template <typename AnySettings, typename... Component>
auto PresentSettings(const Component&... component)
  -> std::optional<AnySettings>
{
  auto present = std::optional<AnySettings> {};
  const auto look = [&present](const auto& each) -> bool {
    if (const auto settings = each.GetSettings()) {
      present = *settings;
    }
    return present.has_value();
  };
  static_cast<void>((look(component) || ...));
  return present;
}

//! Applies what a script has named to the present settings, and hands them to
//! the `set` for their kind.
template <typename AnySettings, typename Set>
auto SetChanged(std::optional<AnySettings> settings,
  const Changes<AnySettings>& changes, const Set& set) -> Result<void, Failure>
{
  if (!settings) {
    return Err(Refusal {});
  }
  if (auto mistake = changes.ApplyTo(*settings)) {
    return Err(*std::move(mistake));
  }
  return std::visit(set, *settings);
}

} // namespace oxygen::scripting::api::scene
