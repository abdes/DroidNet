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
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/SafeCall.h>
#include <Oxygen/Scene/Environment/EnvironmentSystem.h>
#include <Oxygen/Scene/Environment/SceneEnvironment.h>
#include <Oxygen/Scene/Scene.h>

namespace oxygen::scene {

/*!
 Runs an operation of the scene after its validation.

 @param validator Checks the preconditions, and fills in the state. Returns
 std::nullopt on success, or an error message.
 @param func Works with the state. It may throw.

 @return What \p func returned. When the validation failed or an exception
 occurred, that is logged, and the result is a default one.

 @see oxygen::SafeCallWithState
*/
template <typename Validator, typename Func>
auto Scene::SafeCall(Validator&& validator, Func&& func) const noexcept
{
  return SafeCallWithState<SafeCallState>(
    *this, std::forward<Validator>(validator), std::forward<Func>(func));
}

/*!
 Base class for Scene node validation logic in SafeCall operations.

 This abstract base class provides common functionality for validating SceneNode
 operations before they are executed. It encapsulates the target scene and node,
 provides protected access methods for derived validators, and manages error
 state accumulation.

 Derived classes should implement the validation logic specific to their
 operation type (e.g., node creation, destruction, re-parenting) by overriding
 the call operator and using the provided validation helper methods.

 @note This class is designed to work with the SafeCall infrastructure and
 maintains error state that can be retrieved after validation fails.
*/
class Scene::BaseNodeValidator {
public:
  BaseNodeValidator(const Scene* target_scene, SceneNode& target_node) noexcept
    : scene_(target_scene)
    , node_(&target_node)
  {
  }

protected:
  //! Returns the target scene pointer for validation operations.
  [[nodiscard]] auto GetScene() const noexcept
    -> oxygen::observer_ptr<const Scene>
  {
    return scene_;
  }

  //! Returns the target node reference for validation operations.
  [[nodiscard]] auto GetNode() const noexcept -> SceneNode& { return *node_; }

  //! Returns and moves the current validation error result.
  [[nodiscard]] auto GetResult() noexcept { return std::move(result_); }

  //! Validates that the target scene exists and is not null.
  auto EnsureScene() -> bool;

  //! Validates that the target scene owns the target node.
  auto EnsureSceneOwnsNode() -> bool;

  //! Validates that the target node has no child nodes.
  auto EnsureNodeHasNoChildren() -> bool;

  //! Validates that the target node is in a valid state.
  auto CheckNodeIsValid() -> bool;

  //! Populates the SafeCallState with the node implementation pointer.
  auto PopulateStateWithNodeImpl(SafeCallState& state) -> bool;

private:
  std::optional<std::string> result_;
  oxygen::observer_ptr<const Scene> scene_;
  SceneNode* node_;
};

//! A validator that checks if a SceneNode is valid and belongs to the \p scene.
class Scene::NodeIsValidAndInSceneValidator : public BaseNodeValidator {
public:
  explicit NodeIsValidAndInSceneValidator(
    const Scene* target_scene, SceneNode& target_node) noexcept
    : BaseNodeValidator(target_scene, target_node)
  {
  }

  auto operator()(SafeCallState& state) -> std::optional<std::string>
  {
    state.node = (&GetNode());
    if (CheckNodeIsValid() && EnsureScene() && EnsureSceneOwnsNode()
      && PopulateStateWithNodeImpl(state)) [[likely]] {
      // All validations passed
      return std::nullopt;
    }
    return GetResult();
  }
};

//! A validator that checks if a SceneNode is valid and belongs to the \p scene.
class Scene::LeafNodeCanBeDestroyedValidator : public BaseNodeValidator {
public:
  explicit LeafNodeCanBeDestroyedValidator(
    const Scene* target_scene, SceneNode& target_node) noexcept
    : BaseNodeValidator(target_scene, target_node)
  {
  }

  auto operator()(SafeCallState& state) -> std::optional<std::string>
  {
    state.node = &GetNode();
    if (EnsureScene() && EnsureSceneOwnsNode()
      && PopulateStateWithNodeImpl(state) && EnsureNodeHasNoChildren())
      [[likely]] {
      // All validations passed
      return std::nullopt;
    }
    return GetResult();
  }
};

//=== Environment ===---------------------------------------------------------//

//! Works with one system of the environment.
template <EnvironmentSystemType T> struct Scene::ComponentCallState {
  SceneEnvironment* environment { nullptr };

  //! What has the components.
  [[nodiscard]] auto GetHolder() const -> SceneEnvironment&
  {
    return *environment;
  }
  [[nodiscard]] auto GetComponent() const -> T&
  {
    return environment->GetComponent<T>();
  }
};

//! Asks nothing: every scene has room for systems.
class Scene::EnvironmentIsThere {
public:
  explicit EnvironmentIsThere(SceneEnvironment& environment) noexcept
    : environment_(&environment)
  {
  }

  template <typename State>
  auto operator()(State& state) const -> std::optional<std::string>
  {
    state.environment = environment_;
    return std::nullopt;
  }

private:
  SceneEnvironment* environment_;
};

//! Asks that the environment has this system.
template <EnvironmentSystemType T>
class Scene::EnvironmentHas : public EnvironmentIsThere {
public:
  using EnvironmentIsThere::EnvironmentIsThere;

  template <typename State>
  auto operator()(State& state) const -> std::optional<std::string>
  {
    static_cast<void>(EnvironmentIsThere::operator()(state));
    if (!state.environment->template HasSystem<T>()) {
      return fmt::format("the scene has no {}", T::ClassTypeNamePretty());
    }
    return std::nullopt;
  }
};

template <EnvironmentSystemType T>
auto Scene::MustHave() const -> EnvironmentHas<T>
{
  return EnvironmentHas<T> { *environment_ };
}

} // namespace oxygen::scene
