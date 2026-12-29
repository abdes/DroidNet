//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include <fmt/format.h>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/SceneQuery.h>
#include <Oxygen/Scripting/Api/Scene/Queries.h>
#include <Oxygen/Scripting/Api/Scene/SameNode.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/OrNil.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

namespace oxygen::scripting::api::scene {

namespace {

  //! Asks the scene that runs, and gives back what `ask` has found. `nothing`
  //! when there is no scene, or no place to look below.
  template <typename Found, typename Ask>
  auto AskScene(const Asking& now, const SceneQuery& query, Found nothing,
    const Ask& ask) -> Result<Found, Mistake>
  {
    const auto scene = now.Scene();
    if (scene == nullptr) {
      return Ok(std::move(nothing));
    }
    auto search = scene->Query();
    if (auto places = query.Places()) {
      // A script can keep a query for longer than a node lives.
      std::erase_if(*places,
        [](const SceneNode& place) -> bool { return !place.IsAlive(); });
      if (places->empty()) {
        return Ok(std::move(nothing));
      }
      search.AddToTraversalScope(*places);
    }
    auto found = std::move(nothing);
    const auto result = ask(search, found);
    if (result.error_message) {
      return Err(Mistake {
        .subject = query.Pattern(),
        .message = fmt::format("is no pattern: {}", *result.error_message),
      });
    }
    return Ok(std::move(found));
  }

} // namespace

auto SceneQuery::Below(const std::optional<SceneNode>& place) const
  -> SceneQuery
{
  auto narrower = *this;
  if (!narrower.places_) {
    narrower.places_.emplace();
  }
  if (place) {
    narrower.places_->push_back(*place);
  }
  return narrower;
}

auto SceneQuery::operator==(const SceneQuery& other) const -> bool
{
  return pattern_ == other.pattern_
    && places_.has_value() == other.places_.has_value()
    && (!places_ || std::ranges::equal(*places_, *other.places_, AreSameNode));
}

auto Scope(const Asking& /*now*/, const SceneQuery& self,
  const OrNil<SceneNode>& node) -> SceneQuery
{
  return self.Below(node.value);
}

auto First(const Asking& now, const SceneQuery& self)
  -> Result<std::optional<SceneNode>, Mistake>
{
  return AskScene(now, self, std::optional<SceneNode> {},
    [&self](const auto& search, auto& found) {
      return search.FindFirstByPath(found, self.Pattern());
    });
}

auto All(const Asking& now, const SceneQuery& self)
  -> Result<std::vector<SceneNode>, Mistake>
{
  return AskScene(now, self, std::vector<SceneNode> {},
    [&self](const auto& search, auto& found) {
      return search.CollectByPath(found, self.Pattern());
    });
}

auto Count(const Asking& now, const SceneQuery& self)
  -> Result<std::uint32_t, Mistake>
{
  return AskScene(
    now, self, std::uint32_t { 0 }, [&self](const auto& search, auto& found) {
      auto result = search.CountByPath(self.Pattern());
      found = static_cast<std::uint32_t>(result.nodes_matched);
      return result;
    });
}

auto Any(const Asking& now, const SceneQuery& self) -> Result<bool, Mistake>
{
  const auto first = First(now, self);
  if (!first) {
    return Err(first.error());
  }
  return Ok(first->has_value());
}

} // namespace oxygen::scripting::api::scene
