//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/OrNil.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

namespace oxygen::scripting::api::scene {

using oxygen::scene::SceneNode;

//! What a script looks for, and where. It holds no answer: each question looks
//! at the scene as it is then.
class SceneQuery {
public:
  explicit SceneQuery(std::string pattern)
    : pattern_(std::move(pattern))
  {
  }

  [[nodiscard]] auto Pattern() const -> const std::string& { return pattern_; }

  //! Below which nodes to look. None for the whole scene. An empty list is what
  //! remains when a script had no place to give.
  [[nodiscard]] auto Places() const
    -> const std::optional<std::vector<SceneNode>>&
  {
    return places_;
  }

  //! The same query, which looks below one more place.
  [[nodiscard]] auto Below(const std::optional<SceneNode>& place) const
    -> SceneQuery;

  auto operator==(const SceneQuery& other) const -> bool;

private:
  std::string pattern_;
  std::optional<std::vector<SceneNode>> places_;
};

//! The same query, but only below `node`. More calls add more places. A node
//! that is gone, or nil, has nothing below it.
auto Scope(const Asking& now, const SceneQuery& self,
  const OrNil<SceneNode>& node) -> SceneQuery;

//! The first match, or nil.
auto First(const Asking& now, const SceneQuery& self)
  -> Result<std::optional<SceneNode>, Mistake>;

//! All matches.
auto All(const Asking& now, const SceneQuery& self)
  -> Result<std::vector<SceneNode>, Mistake>;

//! How many matches there are.
auto Count(const Asking& now, const SceneQuery& self)
  -> Result<std::uint32_t, Mistake>;

//! Whether there is a match.
auto Any(const Asking& now, const SceneQuery& self) -> Result<bool, Mistake>;

} // namespace oxygen::scripting::api::scene
