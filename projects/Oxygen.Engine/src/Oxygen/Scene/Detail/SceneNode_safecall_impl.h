//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>
#include <string>
#include <utility>

#include <fmt/format.h>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/NoStd.h>
#include <Oxygen/Scene/Detail/WriteKey.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/SceneNodeImpl.h>

// The validators that `SceneNode` and its interfaces give to `SafeCall`. Only
// the sources of those need them.

namespace oxygen::scene {

//! What the validators of a node have in common.
class SceneNode::BaseNodeValidator {
public:
  explicit BaseNodeValidator(SceneNode& node) noexcept
    : node_(&node)
  {
  }

protected:
  [[nodiscard]] auto GetNode() const noexcept -> const SceneNode&
  {
    return *node_;
  }

  [[nodiscard]] auto GetResult() noexcept -> std::optional<std::string>
  {
    return std::move(result_);
  }

  template <typename State> auto CheckSceneNotExpired(State& state) -> bool
  {
    if (node_->scene_weak_.expired()) [[unlikely]] {
      result_ = fmt::format(
        "node({}) is invalid", nostd::to_string(GetNode().GetHandle()));
      return false;
    }
    state.scene = node_->scene_weak_.lock().get();
    result_.reset();
    return true;
  }

  template <typename State> auto CheckNodeIsValid(State& state) -> bool
  {
    if (!GetNode().IsValid()) [[unlikely]] {
      result_ = fmt::format(
        "node({}) is invalid", nostd::to_string(GetNode().GetHandle()));
      return false;
    }
    state.node = node_;
    result_.reset();
    return true;
  }

  template <typename State> auto PopulateStateWithNodeImpl(State& state) -> bool
  {
    // Then check if the node is still in the scene node table, and retrieve
    // its implementation object.
    DCHECK_NOTNULL_F(state.scene, "check first that the scene is there");
    const auto handle = node_->GetHandle();
    if (const auto impl = state.scene->FindToEdit(*node_); impl != nullptr) {
      state.node_impl = impl.get();
      result_.reset();
      return true;
    }
    result_
      = fmt::format("node({}) is no longer in scene", nostd::to_string(handle));
    return false;
  }

private:
  std::optional<std::string> result_;
  SceneNode* node_;
};

//! Asks that the node has a valid handle, and that its scene is there.
class SceneNode::NodeIsValidValidator : public BaseNodeValidator {

public:
  explicit NodeIsValidValidator(SceneNode& node) noexcept
    : BaseNodeValidator(node)
  {
  }

  template <typename State>
  auto operator()(State& state) -> std::optional<std::string>
  {
    if (CheckSceneNotExpired(state) && CheckNodeIsValid(state)) [[likely]] {
      return std::nullopt;
    }
    return GetResult();
  }
};

//! Asks also that the node is still in its scene.
class SceneNode::NodeIsValidAndInSceneValidator : public NodeIsValidValidator {
public:
  using NodeIsValidValidator::NodeIsValidValidator;

  template <typename State>
  auto operator()(State& state) -> std::optional<std::string>
  {
    if (auto result = NodeIsValidValidator::operator()(state)) {
      return result;
    }
    return PopulateStateWithNodeImpl(state) ? std::nullopt : GetResult();
  }
};

//! Asks also that the node has this component.
template <typename T>
class SceneNode::NodeHasValidator : public NodeIsValidAndInSceneValidator {
public:
  using NodeIsValidAndInSceneValidator::NodeIsValidAndInSceneValidator;

  template <typename State>
  auto operator()(State& state) -> std::optional<std::string>
  {
    if (auto result = NodeIsValidAndInSceneValidator::operator()(state)) {
      return result;
    }
    if (!state.node_impl->template HasComponent<T>()) {
      return fmt::format("node({}) has no {}",
        nostd::to_string(GetNode().GetHandle()), T::ClassTypeNamePretty());
    }
    return std::nullopt;
  }
};

template <typename T> auto SceneNode::NodeHas() const -> NodeHasValidator<T>
{
  // Cast away const to handle lazy invalidation (an internal detail).
  return NodeHasValidator<T> {
    const_cast<SceneNode&>(*this), // NOLINT(*-const-cast)
  };
}

template <typename Derived>
template <detail::IsNoted T>
auto SubInterfaceBase<Derived>::TryDetach() noexcept -> bool
{
  using State = Derived::SafeCallState;
  return SafeCall(
    node_->NodeIsValidAndInScene(), [&](const State& state) -> bool {
      if (!state.node_impl->template HasComponent<T>()) {
        return false;
      }
      DetachComponent<T>(*state.node_impl);
      return true;
    });
}

} // namespace oxygen::scene
