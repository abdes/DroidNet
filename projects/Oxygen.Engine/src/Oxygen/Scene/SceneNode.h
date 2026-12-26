//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Resource.h>
#include <Oxygen/Composition/Object.h>
#include <Oxygen/Composition/TypeQueries.h>
#include <Oxygen/Composition/Typed.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Resources.h>
#include <Oxygen/Core/SafeCall.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Data/SceneIds.h>
#include <Oxygen/Data/SurfaceId.h>
#include <Oxygen/Scene/Detail/WriteKey.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Light/LightCommon.h>
#include <Oxygen/Scene/SceneNodeImpl.h>
#include <Oxygen/Scene/Scripting/ScriptingComponent.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/RenderablePolicies.h>
#include <Oxygen/Scene/Types/Strong.h>
#include <Oxygen/Scene/api_export.h>

namespace oxygen::data {
class SceneAsset;
struct SceneChange;
class Mesh;
class GeometryAsset;
class MaterialAsset; // forward declaration for material override APIs
} // namespace oxygen::data

namespace oxygen::scene {

class SceneNode;
class SceneNodeImpl;

namespace detail {
  class NodeData;
  class TransformComponent;
  class RenderableComponent;
} // namespace detail

class Scene;
enum class AtmosphereLightSlot : std::uint8_t;

//! Lightweight handle to a scene graph node, providing safe API for scene
//! hierarchy, transformation, etc.
/*!
 Scene's hierarchy. All actual node data and relationships are stored in
 SceneNode is a non-owning handle/view that provides access to nodes in a
 SceneNodeImpl objects managed by the Scene's resource table.

 ### Key Characteristics

 - **Mutation Routing**: All scene hierarchy modifications (creation,
   destruction, re-parenting) must go through the Scene class.
 - **No-data policy**: SceneNode does not own the underlying data. SceneNodeImpl
   does, and this allows efficient processing of the data by the engine.

 ### Lazy Invalidation

 When a SceneNodeImpl is removed from the Scene, existing SceneNode handles are
 not immediately invalidated due to the complexity of tracking all copies.
 Instead, handles become invalid lazily when accessed. Operations on invalid
 handles will fail safely, and its validity can be verified using IsValid().

 @note SceneNode is the primary user-facing API for scene graph operations. Use
 Scene methods for creating, destroying, or re-parenting nodes.
*/
class SceneNode : public Object, public Resource<SceneNode, ResourceTypeList> {
  OXYGEN_TYPED(SceneNode)

public:
  using Flags = SceneNodeImpl::Flags;

  using OptionalRefToImpl
    = std::optional<std::reference_wrapper<SceneNodeImpl>>;
  using OptionalConstRefToImpl
    = std::optional<std::reference_wrapper<const SceneNodeImpl>>;

  //! Forward declaration for NodeFlags interface.
  //! @see SceneNode::NodeFlags for full documentation.
  class NodeFlags;
  //! Forward declaration for Transform interface.
  //! @see SceneNode::Transform for full documentation.
  class Transform;
  //! Forward declaration for Renderable interface.
  //! @see SceneNode::Renderable for full documentation.
  class Renderable;
  //! Forward declaration for Scripting interface.
  //! @see SceneNode::Scripting for full documentation.
  class Scripting;
  //! Forward declaration for Light interface, one for each kind of light.
  //! @see SceneNode::Light for full documentation.
  template <LightType T> class Light;
  //! Forward declaration for Instance interface.
  //! @see SceneNode::Instance for full documentation.
  class Instance;

  // It notes the changes that the interfaces of the node make.
  template <typename Derived> friend class SubInterfaceBase;

  // We make the Scene a friend, so it can invalidate a SceneNode when its
  // data is erased.
  friend class Scene;

  //! Default constructor. Creates an \b invalid SceneNode with an \b invalid
  //! handle, and not associated with any scene.
  OXGN_SCN_API SceneNode();

  //! Creates an \b invalid SceneNode, associated with the given \b valid scene,
  //! and an invalid handle.
  explicit OXGN_SCN_API SceneNode(std::weak_ptr<const Scene> scene_weak);

  //! Creates a SceneNode, associated with the given, \b valid scene and with
  //! the given \b valid \p handle.
  OXGN_SCN_API SceneNode(
    std::weak_ptr<const Scene> scene_weak, const NodeHandle& handle);

  ~SceneNode() override = default;

  OXYGEN_DEFAULT_COPYABLE(SceneNode)
  OXYGEN_DEFAULT_MOVABLE(SceneNode)

  //=== Scene Hierarchy ===---------------------------------------------------//

  OXGN_SCN_NDAPI auto IsAlive() const noexcept -> bool;

  OXGN_SCN_NDAPI auto GetParent() noexcept -> std::optional<SceneNode>;

  //! Gets the first child of this node in the scene hierarchy.
  OXGN_SCN_NDAPI auto GetFirstChild() noexcept -> std::optional<SceneNode>;
  OXGN_SCN_NDAPI auto GetNextSibling() noexcept -> std::optional<SceneNode>;
  OXGN_SCN_NDAPI auto GetPrevSibling() noexcept -> std::optional<SceneNode>;
  OXGN_SCN_NDAPI auto HasParent() noexcept -> bool;
  OXGN_SCN_NDAPI auto HasChildren() noexcept -> bool;
  OXGN_SCN_NDAPI auto IsRoot() noexcept -> bool;

  //=== NodeHandle Access ===-------------------------------------------------//

  // NOLINTNEXTLINE(*-derived-method-shadowing-base-method)
  [[nodiscard]] auto GetHandle() const noexcept -> const NodeHandle&
  {
    return static_cast<const NodeHandle&>(Resource::GetHandle());
  }

  //=== SceneNodeImpl Access ===----------------------------------------------//

  //! Gets a mutable reference to the underlying SceneNodeImpl object if it
  //! exists.
  OXGN_SCN_NDAPI auto GetImpl() noexcept -> OptionalRefToImpl;

  //=== Scene Node Flags Access ===-------------------------------------------//

  //! Gets a NodeFlags interface for safe operations on the flags.
  OXGN_SCN_NDAPI auto GetFlags() & noexcept -> NodeFlags;
  OXGN_SCN_NDAPI auto GetFlags() const& noexcept -> NodeFlags;
  //! A NodeFlags refers to its node, so it cannot come from a temporary.
  [[nodiscard]] auto GetFlags() && -> NodeFlags = delete;
  [[nodiscard]] auto GetFlags() const&& -> NodeFlags = delete;

  //=== Transform Access ===--------------------------------------------------//

  //! Gets a Transform interface for safe transform operations.
  OXGN_SCN_NDAPI auto GetTransform() & noexcept -> Transform;
  OXGN_SCN_NDAPI auto GetTransform() const& noexcept -> Transform;
  //! A Transform refers to its node, so it cannot come from a temporary.
  [[nodiscard]] auto GetTransform() && -> Transform = delete;
  [[nodiscard]] auto GetTransform() const&& -> Transform = delete;

  //=== Renderable Access ===-------------------------------------------------//

  //! Gets a Renderable interface for safe renderable operations (geometry,
  //! LOD, submeshes, overrides, bounds).
  OXGN_SCN_NDAPI auto GetRenderable() & noexcept -> Renderable;
  OXGN_SCN_NDAPI auto GetRenderable() const& noexcept -> Renderable;
  //! A Renderable refers to its node, so it cannot come from a temporary.
  [[nodiscard]] auto GetRenderable() && -> Renderable = delete;
  [[nodiscard]] auto GetRenderable() const&& -> Renderable = delete;

  //=== Scripting Access ===--------------------------------------------------//

  //! Gets a Scripting interface for safe script operations.
  OXGN_SCN_NDAPI auto GetScripting() & noexcept -> Scripting;
  OXGN_SCN_NDAPI auto GetScripting() const& noexcept -> Scripting;
  //! A Scripting refers to its node, so it cannot come from a temporary.
  [[nodiscard]] auto GetScripting() && -> Scripting = delete;
  [[nodiscard]] auto GetScripting() const&& -> Scripting = delete;

  //=== Instance Access ===---------------------------------------------------//

  //! Gets an Instance interface: the scene this node instances, if it is an
  //! instance root.
  OXGN_SCN_NDAPI auto GetInstance() & noexcept -> Instance;
  OXGN_SCN_NDAPI auto GetInstance() const& noexcept -> Instance;
  //! An Instance refers to its node, so it cannot come from a temporary.
  [[nodiscard]] auto GetInstance() && -> Instance = delete;
  [[nodiscard]] auto GetInstance() const&& -> Instance = delete;

  //=== Camera Attachment ===-------------------------------------------------//

  //! Attaches a camera component to this SceneNode. If a camera already exists,
  //! this will fail.
  OXGN_SCN_API auto AttachCamera(std::unique_ptr<Component> camera) noexcept
    -> bool;

  //! Detaches the camera component from this SceneNode, if present.
  OXGN_SCN_API auto DetachCamera() noexcept -> bool;

  //! Replaces the current camera component with a new one. If no camera exists,
  //! this acts as attach.
  OXGN_SCN_API auto ReplaceCamera(std::unique_ptr<Component> camera) noexcept
    -> bool;

  //! Checks if this SceneNode has an attached camera component.
  OXGN_SCN_NDAPI auto HasCamera() noexcept -> bool;

  //=== Scripting Attachment ===----------------------------------------------//

  //! Attaches a scripting component to this SceneNode. If one already exists,
  //! this will fail.
  OXGN_SCN_API auto AttachScripting() noexcept -> bool;

  //! Detaches the scripting component from this SceneNode, if present.
  OXGN_SCN_API auto DetachScripting() noexcept -> bool;

  //! Checks if this SceneNode has an attached scripting component.
  OXGN_SCN_NDAPI auto HasScripting() const noexcept -> bool;

  //! Gets the attached camera as the specified type T (PerspectiveCamera or
  //! OrthographicCamera).
  /*!
   Returns the attached camera component as the specified type T if present and
   of the correct type. Throws std::runtime_error if the attached camera exists
   but is not of type T.

   @tparam T The camera type to cast to (PerspectiveCamera or
   OrthographicCamera).
   @return An optional reference to the attached camera as type T, or
   std::nullopt if no camera is attached or the requested type does not match
   the actual camera type.

   ### Usage Examples
   ```cpp
   auto cam = node.GetCameraAs<PerspectiveCamera>();
   if (cam) {
     // Use cam->get() as PerspectiveCamera
   }
   ```

   @see GetCamera, AttachCamera, DetachCamera
  */
  template <IsTyped T>
  auto GetCameraAs() noexcept -> std::optional<std::reference_wrapper<T>>
  {
    const auto camera_opt = GetCamera();
    if (!camera_opt) {
      return std::nullopt;
    }
    const auto camera = As<T>(camera_opt->get());
    return camera ? std::optional { std::ref(*camera) } : std::nullopt;
  }

  //=== Light Attachment ===--------------------------------------------------//

  //! Gets the interface that gives the node a light of this kind, or changes
  //! the one that it has.
  template <LightType T> [[nodiscard]] auto GetLight() & noexcept -> Light<T>
  {
    return Light<T>(*this);
  }
  template <LightType T>
  [[nodiscard]] auto GetLight() const& noexcept -> Light<T>
  {
    // NOLINTNEXTLINE(*-pro-type-const-cast)
    return Light<T>(const_cast<SceneNode&>(*this));
  }
  //! A Light refers to its node, so it cannot come from a temporary.
  template <LightType T> auto GetLight() && -> Light<T> = delete;
  template <LightType T> auto GetLight() const&& -> Light<T> = delete;

  //! Takes its light from the node, of whatever kind it is.
  OXGN_SCN_API auto DetachLight() noexcept -> bool;

  //! Checks if this SceneNode has an attached light component.
  OXGN_SCN_NDAPI auto HasLight() noexcept -> bool;

  //! Gets the attached light as the specified type T, to read it.
  /*!
   Returns the attached light component as the specified type T if present and
   of the correct type.

   @tparam T The light type to cast to (DirectionalLight, PointLight, or
   SpotLight).
   @return An optional reference to the attached light as type T, or
   std::nullopt if no light is attached or the requested type does not match
   the actual light type.

   ### Usage Examples
   ```cpp
   auto light = node.GetLightAs<PointLight>();
   if (light) {
     // Use light->get() as PointLight
   }
   ```

   @see GetLight, DetachLight
  */
  template <LightType T>
  [[nodiscard]] auto GetLightAs() const noexcept
    -> std::optional<std::reference_wrapper<const T>>
  {
    const auto light_opt = GetLightComponent();
    if (!light_opt) {
      return std::nullopt;
    }
    const auto light = As<T>(light_opt->get());
    return light ? std::optional { std::cref(*light) } : std::nullopt;
  }

  //=== Name Access ===-------------------------------------------------------//

  //! Gets the name of this SceneNode, or an empty string if invalid.
  OXGN_SCN_NDAPI auto GetName() const noexcept -> std::string;

  //! Sets the name of this SceneNode. Returns true if successful.
  OXGN_SCN_NDAPI auto SetName(const std::string& name) noexcept -> bool;

private:
  // We need this to allow Scene to lazily invalidate the node even when it is
  // const.
  auto Invalidate() const -> void
  {
    // NOLINTNEXTLINE(*-pro-type-const-cast)
    const_cast<SceneNode*>(this)->Resource::Invalidate();
  }

  //! Gets the attached camera component if present.
  OXGN_SCN_NDAPI auto GetCamera() noexcept
    -> std::optional<std::reference_wrapper<Component>>;

  //! Gets the attached light component if present.
  OXGN_SCN_NDAPI auto GetLightComponent() const noexcept
    -> std::optional<std::reference_wrapper<const Component>>;

  //! Notes a change for the next update of the scene, and a new place also for
  //! those who watch the scene.
  auto NoteChange(
    SceneNodeImpl& impl, detail::FlagsChange change) const noexcept -> void;
  auto NoteChange(
    SceneNodeImpl& impl, detail::PlaceChange change) const noexcept -> void;
  auto NoteChange(SceneNodeImpl& impl, detail::LookChange change) const noexcept
    -> void;
  auto NoteChange(
    SceneNodeImpl& impl, detail::LightChange change) const noexcept -> void;
  auto NoteChange(SceneNodeImpl& impl,
    const detail::SlotChange& change) const noexcept -> void;
  auto NoteChange(
    SceneNodeImpl& /*impl*/, detail::NotNoted /*change*/) const noexcept -> void
  {
  }

  //! Says why an edit was refused, in the log and to who asked for it.
  //! Returns false.
  auto Refuse(EditError why, EditError* error) const noexcept -> bool;

  // Logging for SafeCall errors
  auto LogSafeCallError(const char* reason) const noexcept -> void;

  std::weak_ptr<const Scene> scene_weak_;

  //=== Validation Helpers ===------------------------------------------------//

  // SafeCallState struct to hold validated pointers and eliminate redundant
  // lookups
  struct SafeCallState {
    const Scene* scene { nullptr };
    SceneNode* node = nullptr;
    SceneNodeImpl* node_impl = nullptr;
  };

  // Void-return overload
  template <typename Self, typename Validator, typename Func>
    requires std::is_void_v<std::invoke_result_t<Func, SafeCallState&>>
  auto SafeCall(Self* self, Validator validator, Func&& func) const noexcept
    -> void
  {
    SafeCallState state {};
    (void)oxygen::SafeCall(
      *self,
      [&](auto&& /*self_ref*/) -> std::optional<std::string> {
        return validator(state);
      },
      [func = std::forward<Func>(func), &state](
        auto&& /*self_ref*/) mutable noexcept -> auto { func(state); });
  }

  // Non-void-return overload
  template <typename Self, typename Validator, typename Func>
    requires(!std::is_void_v<std::invoke_result_t<Func, SafeCallState&>>)
  auto SafeCall(Self* self, Validator validator, Func&& func) const noexcept
    -> std::invoke_result_t<Func, SafeCallState&>
  {
    using ReturnT = std::invoke_result_t<Func, SafeCallState&>;
    SafeCallState state {};
    auto result = oxygen::SafeCall(
      *self,
      [&](auto&& /*self_ref*/) -> std::optional<std::string> {
        return validator(state);
      },
      [func = std::forward<Func>(func), &state](
        auto&& /*self_ref*/) mutable noexcept -> auto { return func(state); });

    if (result.has_value()) {
      return std::move(*result);
    }
    return ReturnT {};
  }

  template <typename Validator, typename Func>
  auto SafeCall(Validator&& validator, Func&& func) const noexcept
  {
    return SafeCall(
      this, std::forward<Validator>(validator), std::forward<Func>(func));
  }

  template <typename Validator, typename Func>
  auto SafeCall(Validator&& validator, Func&& func) noexcept
  {
    return SafeCall(
      this, std::forward<Validator>(validator), std::forward<Func>(func));
  }

  // Validators for SafeCall operations
  class BaseNodeValidator;
  friend class BaseNodeValidator; // for access to the scene
  class NodeIsValidValidator;
  class NodeIsValidAndInSceneValidator;

  [[nodiscard]] auto NodeIsValid() const -> NodeIsValidValidator;
  [[nodiscard]] auto NodeIsValidAndInScene() const
    -> NodeIsValidAndInSceneValidator;
};

OXGN_SCN_NDAPI auto to_string(const SceneNode& node) noexcept -> std::string;

//==============================================================================
// Base class for SceneNode sub-interfaces
//==============================================================================

template <typename Derived> class SubInterfaceBase {
private:
  explicit SubInterfaceBase(SceneNode& node) noexcept
    : node_(&node)
  {
  }

protected:
  // Access to owning node for derived classes
  SceneNode* node_ { nullptr }; // NOLINT(*-non-private-member-*)

  // Void-return overload
  template <typename Self, typename Validator, typename Func>
    requires std::is_void_v<std::invoke_result_t<Func,
      typename std::remove_pointer_t<Self>::SafeCallState&>>
  auto SafeCall(Self* self, Validator validator, Func&& func) const noexcept
    -> void
  {
    using DerivedT = std::remove_pointer_t<Self>;
    using State = DerivedT::SafeCallState;
    State state {};

    (void)oxygen::SafeCall(
      *self->node_,
      [&](auto&& /*self_ref*/) -> std::optional<std::string> {
        return validator(state);
      },
      [func = std::forward<Func>(func), &state](
        auto&& /*self_ref*/) mutable noexcept -> auto { func(state); });
  }

  // Non-void-return overload
  template <typename Self, typename Validator, typename Func>
    requires(!std::is_void_v<std::invoke_result_t<Func,
        typename std::remove_pointer_t<Self>::SafeCallState&>>)
  auto SafeCall(Self* self, Validator validator, Func&& func) const noexcept
    -> std::invoke_result_t<Func,
      typename std::remove_pointer_t<Self>::SafeCallState&>
  {
    using DerivedT = std::remove_pointer_t<Self>;
    using State = DerivedT::SafeCallState;
    using ReturnT = std::invoke_result_t<Func, State&>;
    State state {};

    auto result = oxygen::SafeCall(
      *self->node_,
      [&](auto&& /*self_ref*/) -> std::optional<std::string> {
        return validator(state);
      },
      [func = std::forward<Func>(func), &state](
        auto&& /*self_ref*/) mutable noexcept -> auto { return func(state); });

    if (result.has_value()) {
      return std::move(*result);
    }
    return ReturnT {};
  }

  template <typename Validator, typename Func>
  auto SafeCall(Validator validator, Func&& func) const noexcept
  {
    return SafeCall(static_cast<const Derived*>(this), std::move(validator),
      std::forward<Func>(func));
  }

  template <typename Validator, typename Func>
  auto SafeCall(Validator validator, Func&& func) noexcept
  {
    return SafeCall(static_cast<Derived*>(this), std::move(validator),
      std::forward<Func>(func));
  }

  //! Changes the component of the interface. This is the only way to do it.
  /*!
   Calls `edit`, a function of the component that asks for a `detail::WriteKey`,
   and notes the change that it returns. An interface cannot make a key itself,
   so none of its functions can forget to note what it did.

   @param error Receives why it was refused; may be null.
   @return False when the node is not valid any more, or the component refused.
  */
  template <typename Validator, typename Edited, typename Edit,
    typename... Args>
  auto TryWrite(Validator validator, EditError* const error,
    Edit Edited::* const edit, Args&&... args) noexcept -> bool
  {
    using State = Derived::SafeCallState;
    if (error != nullptr) {
      *error = {};
    }
    const auto validate = [&](State& state) -> std::optional<std::string> {
      auto why = validator(state);
      if (why && error != nullptr) {
        *error = { .field = "node", .message = *why };
      }
      return why;
    };
    return SafeCall(validate, [&](const State& state) -> bool {
      const auto result = (state.GetComponent().*edit)(
        detail::WriteKey {}, std::forward<Args>(args)...);
      if (const auto& refusal = result.Refusal()) {
        return node_->Refuse(*refusal, error);
      }
      if (const auto& change = result.GetChange()) {
        node_->NoteChange(*state.node_impl, *change);
      }
      return true;
    });
  }

  //! The same for who does not ask why it was refused.
  template <typename Validator, typename Edited, typename Edit,
    typename... Args>
  auto Write(Validator validator, Edit Edited::* const edit,
    Args&&... args) noexcept -> bool
  {
    return TryWrite(
      std::move(validator), nullptr, edit, std::forward<Args>(args)...);
  }

  //! Gives the node a component, and notes the change that it names.
  template <detail::IsNoted T, typename... Args>
  auto AttachComponent(SceneNodeImpl& impl, Args&&... args) -> void
  {
    impl.AddComponent<T>(detail::WriteKey {}, std::forward<Args>(args)...);
    node_->NoteChange(impl, typename T::Change {});
  }

  //! Takes a component from the node, and notes the change that it names.
  template <detail::IsNoted T> auto DetachComponent(SceneNodeImpl& impl) -> void
  {
    impl.RemoveComponent<T>(detail::WriteKey {});
    node_->NoteChange(impl, typename T::Change {});
  }

  //! Exchanges a component of the node, and notes the change that the new one
  //! names.
  template <detail::IsNoted Old, detail::IsNoted New, typename... Args>
  auto ReplaceComponent(SceneNodeImpl& impl, Args&&... args) -> void
  {
    impl.ReplaceComponent<Old, New>(
      detail::WriteKey {}, std::forward<Args>(args)...);
    node_->NoteChange(impl, typename New::Change {});
  }

  friend Derived;
};

//==============================================================================
// SceneNode::NodeFlags Declaration
//==============================================================================

//! The flags of a node: what is shown, casts shadows, follows its parent.
/*!
 A change is noted by the scene, and becomes effective with its next update,
 for the node and for those below it that inherit the flag.

 ```cpp
 node.GetFlags().SetLocalValue(SceneNodeFlags::kVisible, false);
 ```
*/
class SceneNode::NodeFlags : public SubInterfaceBase<SceneNode::NodeFlags> {
public:
  explicit NodeFlags(SceneNode& node) noexcept
    : SubInterfaceBase(node)
  {
  }

  //! Gets a copy of all the flags.
  OXGN_SCN_NDAPI auto Get() const noexcept -> std::optional<Flags>;

  //! Gives the node its own value, whatever the parent has.
  OXGN_SCN_API auto SetLocalValue(SceneNodeFlags flag, bool value) noexcept
    -> bool;

  //! Makes the flag follow the parent, or no longer.
  OXGN_SCN_API auto SetInherited(SceneNodeFlags flag, bool inherited) noexcept
    -> bool;

  //! Replaces all the flags, as when a node is loaded.
  OXGN_SCN_API auto Replace(const Flags& flags) noexcept -> bool;

  struct SafeCallState {
    const Scene* scene { nullptr };
    SceneNode* node = nullptr;
    SceneNodeImpl* node_impl = nullptr;

    [[nodiscard]] auto GetComponent() const -> detail::NodeData&;
  };
};

//==============================================================================
// SceneNode::Transform Implementation
//==============================================================================

/*!
 Scene-aware Transform interface providing safe access to node transformations.

 SceneNode::Transform is a lightweight wrapper that provides convenient,
 type-safe access to a node's TransformComponent while respecting the scene's
 caching mechanisms and hierarchy. Unlike direct component access, Transform
 operations are scene-aware and provide additional convenience methods for
 common transform operations.

 ### Key Design Principles

 - **Respect Caching**: Does not force immediate world matrix computation;
   respects the existing dirty marking and caching system
 - **Scene-Aware**: Provides operations that understand scene hierarchy and
   coordinate space conversions
 - **Error Resilient**: Gracefully handles missing components and invalid nodes
   using the SafeCall pattern
 - **Value Semantics**: Lightweight wrapper suitable for temporary usage
 - **Future-Proof**: Designed to accommodate animation, physics, and advanced
   transform operations

 ### Usage Examples

 ```cpp
 auto node = scene->CreateNode("MyNode");
 auto transform = node.GetTransform();

 // Basic transform operations
 transform.SetLocalPosition({ 1, 2, 3 });
 transform.SetLocalRotation(
   glm::angleAxis(glm::radians(45.0f), glm::vec3(0, 1, 0)));
 transform.SetLocalScale({ 2, 2, 2 });
 // Scene-aware operations
 transform.LookAt({ 0, 0, 0 }); // Point toward origin

 // Safe access to world transforms (computed lazily during scene updates)
 if (auto worldPos = transform.GetWorldPosition()) {
   // Use world position...
 }
 ```

 Thread Safety: Transform operations are not thread-safe. All transform
 operations should be performed on the main thread or properly synchronized.

 Performance: Transform creates minimal overhead as it's a simple reference
 wrapper. Most operations forward directly to TransformComponent methods.

 @note This class is designed as a nested class of SceneNode to provide strong
 encapsulation while maintaining clean public APIs.
*/
class SceneNode::Transform : public SubInterfaceBase<SceneNode::Transform> {
public:
  // Bring SafeCall from base into scope
  using SubInterfaceBase::SafeCall;

  //! Constructs a Transform interface for the given SceneNode.
  /*!
   Creates a Transform interface that operates on the specified SceneNode. This
   allows safe access to the node's TransformComponent and provides convenient
   methods for local and world transformations.

   @param node Reference to the SceneNode this Transform will operate on.

   @note The node reference must remain valid for the lifetime of this
   Transform.
  */
  explicit Transform(SceneNode& node) noexcept
    : SubInterfaceBase(node)
  {
  }

  //=== Local Transform Operations (Forward to TransformComponent) ===--------//

  //! Sets all local transformation components atomically.
  OXGN_SCN_API auto SetLocalTransform(const Vec3& position,
    const Quat& rotation, const Vec3& scale) noexcept -> bool;

  //! Sets the local position (translation component).
  OXGN_SCN_API auto SetLocalPosition(const Vec3& position) noexcept -> bool;

  //! Sets the local rotation (rotation component).
  OXGN_SCN_API auto SetLocalRotation(const Quat& rotation) noexcept -> bool;

  //! Sets the local scale (scale component).
  OXGN_SCN_API auto SetLocalScale(const Vec3& scale) noexcept -> bool;

  //=== Local Transform Getters ===-------------------------------------------//

  //! Gets the local position (translation component).
  OXGN_SCN_NDAPI auto GetLocalPosition() const noexcept -> std::optional<Vec3>;

  //! Gets the local rotation (rotation component).
  OXGN_SCN_NDAPI auto GetLocalRotation() const noexcept -> std::optional<Quat>;

  //! Gets the local scale (scale component).
  OXGN_SCN_NDAPI auto GetLocalScale() const noexcept -> std::optional<Vec3>;

  //=== Transform Operations ===----------------------------------------------//

  //! Applies a translation (movement) to the current position.
  OXGN_SCN_API auto Translate(const Vec3& offset, bool local = true) noexcept
    -> bool;

  //! Applies a rotation to the current orientation.
  OXGN_SCN_API auto Rotate(const Quat& rotation, bool local = true) noexcept
    -> bool;

  //! Applies a scaling factor to the current scale.
  OXGN_SCN_API auto Scale(const Vec3& scale_factor) noexcept -> bool;

  //=== World Transform Access (Respects Caching) ===-------------------------//

  //! Gets the world transformation matrix.
  OXGN_SCN_NDAPI auto GetWorldMatrix() const noexcept -> std::optional<Mat4>;

  //! Extracts the world-space position from the cached world transformation
  //! matrix.
  OXGN_SCN_NDAPI auto GetWorldPosition() const noexcept -> std::optional<Vec3>;

  //! Extracts the world-space rotation from the cached world transformation
  //! matrix.
  OXGN_SCN_NDAPI auto GetWorldRotation() const noexcept -> std::optional<Quat>;

  //! Extracts the world-space scale from the cached world transformation
  //! matrix.
  OXGN_SCN_NDAPI auto GetWorldScale() const noexcept -> std::optional<Vec3>;

  //=== Scene-Aware Transform Operations ===----------------------------------//

  //! Orients the node to look at a target position.
  OXGN_SCN_API auto LookAt(const Vec3& target_position,
    const Vec3& up_direction = ::oxygen::space::move::Up) noexcept -> bool;

private:
  //=== Validation Helpers ===------------------------------------------------//

  // SafeCallState struct to hold validated pointers and eliminate redundant
  // lookups
public:
  struct SafeCallState {
    SceneNode* node = nullptr;
    SceneNodeImpl* node_impl = nullptr;
    detail::TransformComponent* transform_component = nullptr;

    [[nodiscard]] auto GetComponent() const -> detail::TransformComponent&
    {
      return *transform_component;
    }
  };

  // Logging for SafeCall errors
  OXGN_SCN_API auto LogSafeCallError(const char* reason) const noexcept -> void;

  // Validators for SafeCall operations
  class BaseTransformValidator;
  class BasicTransformValidator;
  class CleanTransformValidator;

  // Factory methods for different validators
  [[nodiscard]] auto BasicValidator() const -> BasicTransformValidator;
  [[nodiscard]] auto CleanValidator() const -> CleanTransformValidator;
};

//==============================================================================
// SceneNode::Renderable Declaration
//==============================================================================

/*!
 Scene-aware Renderable interface providing safe access to geometry, LOD,
 submesh visibility and material overrides, and derived bounds.

 SceneNode::Renderable is a lightweight wrapper that gives convenient,
 type-safe access to a node's RenderableComponent, mirroring the Transform
 pattern. All operations validate node/component state using SafeCall and
 never throw; failures return false or empty optionals.

 ### Highlights

 - Encapsulated: keeps SceneNode API small; no component types leak.
 - Safe: resilient to invalid nodes or missing components.
 - Cohesive: groups geometry/LOD/submesh/bounds utilities in one place.

 Thread-safety: same as SceneNode; not thread-safe by default.
*/
class SceneNode::Renderable : public SubInterfaceBase<SceneNode::Renderable> {
public:
  // Bring SafeCall from base into scope
  using SubInterfaceBase<SceneNode::Renderable>::SafeCall;
  using GeometryAssetPtr = std::shared_ptr<const data::GeometryAsset>;
  using MaterialAssetPtr = std::shared_ptr<const data::MaterialAsset>;

  //! Constructs a Renderable interface for the given SceneNode.
  explicit Renderable(SceneNode& node) noexcept
    : SubInterfaceBase(node)
  {
  }

  //=== Geometry API ===-----------------------------------------------------//
  //! Detaches the RenderableComponent if present.
  OXGN_SCN_API auto Detach() noexcept -> bool;

  //! Sets/attaches geometry to the node's Renderable component.
  OXGN_SCN_API void SetGeometry(GeometryAssetPtr geometry);

  //! Gets attached geometry; returns empty shared_ptr if none.
  OXGN_SCN_NDAPI auto GetGeometry() const noexcept -> GeometryAssetPtr;

  //! Returns true if the node has a RenderableComponent.
  OXGN_SCN_NDAPI auto HasGeometry() const noexcept -> bool;

  //=== LOD policy and selection ============================================//

  OXGN_SCN_NDAPI auto UsesFixedPolicy() const noexcept -> bool;
  OXGN_SCN_NDAPI auto UsesDistancePolicy() const noexcept -> bool;
  OXGN_SCN_NDAPI auto UsesScreenSpaceErrorPolicy() const noexcept -> bool;

  //! The LOD policy in effect; empty without a RenderableComponent.
  OXGN_SCN_NDAPI auto GetLodPolicy() const noexcept -> std::optional<LodPolicy>;
  //! Selects LODs with `policy` instead of the geometry's default.
  OXGN_SCN_API void SetLodPolicyOverride(LodPolicy policy);
  //! Returns to the geometry's default LOD policy.
  OXGN_SCN_API void ClearLodPolicyOverride();
  OXGN_SCN_NDAPI auto HasLodPolicyOverride() const noexcept -> bool;

  //! The LOD that every view shows. Empty when each view chooses its own.
  OXGN_SCN_NDAPI auto GetFixedLod() const noexcept
    -> std::optional<data::LodIndex>;
  OXGN_SCN_NDAPI auto EffectiveLodCount() const noexcept -> std::size_t;

  //=== Bounds ===============================================================//

  //! Aggregated world bounding sphere (center.xyz, radius.w).
  OXGN_SCN_NDAPI auto GetWorldBoundingSphere() const noexcept -> ::oxygen::Vec4;

  //! Hook to notify the component that world transform changed.
  OXGN_SCN_API void OnWorldTransformUpdated(const Mat4& world);
  //! World AABB of a submesh of the fixed LOD, or of the finest one when each
  //! view chooses.
  OXGN_SCN_NDAPI auto GetWorldSubMeshBoundingBox(
    data::SubmeshIndex submesh) const noexcept
    -> std::optional<std::pair<Vec3, Vec3>>;

  //=== Surface overrides (mirror RenderableComponent) =======================//

  OXGN_SCN_NDAPI auto SetMaterialOverride(
    data::SurfaceId surface, MaterialAssetPtr material) noexcept -> bool;
  OXGN_SCN_NDAPI auto ClearMaterialOverride(data::SurfaceId surface) noexcept
    -> bool;
  OXGN_SCN_NDAPI auto SetVisibilityOverride(
    data::SurfaceId surface, bool visible) noexcept -> bool;
  OXGN_SCN_NDAPI auto ClearVisibilityOverride(data::SurfaceId surface) noexcept
    -> bool;
  OXGN_SCN_NDAPI auto SetCastsShadowsOverride(
    data::SurfaceId surface, bool casts_shadows) noexcept -> bool;
  OXGN_SCN_NDAPI auto ClearCastsShadowsOverride(
    data::SurfaceId surface) noexcept -> bool;

  OXGN_SCN_NDAPI auto IsSubmeshVisible(
    data::LodIndex lod, data::SubmeshIndex submesh) const noexcept -> bool;
  OXGN_SCN_NDAPI auto SubmeshCastsShadows(
    data::LodIndex lod, data::SubmeshIndex submesh) const noexcept -> bool;
  OXGN_SCN_NDAPI auto ResolveSubmeshMaterial(data::LodIndex lod,
    data::SubmeshIndex submesh) const noexcept -> MaterialAssetPtr;

  struct SafeCallState {
    SceneNode* node = nullptr;
    const Scene* scene = nullptr;
    SceneNodeImpl* node_impl = nullptr;
    detail::RenderableComponent* renderable = nullptr;

    [[nodiscard]] auto GetComponent() const -> detail::RenderableComponent&
    {
      return *renderable;
    }
  };

  // Logging for SafeCall errors
  OXGN_SCN_API auto LogSafeCallError(const char* reason) const noexcept -> void;

  // Validators for SafeCall operations
  class BaseRenderableValidator;
  class NodeInSceneValidator;
  class RequiresRenderableValidator;

  [[nodiscard]] auto NodeInScene() const -> NodeInSceneValidator;
  [[nodiscard]] auto RequiresRenderable() const -> RequiresRenderableValidator;
};

//==============================================================================
// SceneNode::Scripting Declaration
//==============================================================================

/*!
  Scene-aware Scripting interface providing safe access to script slots and
  runtime parameter overrides.

  SceneNode::Scripting is a lightweight wrapper that gives convenient,
  type-safe access to a node's ScriptingComponent. It leverages C++20
  features like std::span and range-based iteration for efficient access.
*/
class SceneNode::Scripting : public SubInterfaceBase<SceneNode::Scripting> {
public:
  // Bring SafeCall from base into scope
  using SubInterfaceBase<SceneNode::Scripting>::SafeCall;

  // Use the Slot structure from ScriptingComponent for consistency
  using Slot = ScriptingComponent::Slot;
  using EffectiveParametersView
    = ScriptingComponent::Slot::EffectiveParametersView;

  //! Constructs a Scripting interface for the given SceneNode.
  explicit Scripting(SceneNode& node) noexcept
    : SubInterfaceBase(node)
  {
  }

  //=== Slot API ===----------------------------------------------------------//

  //! Adds a new script slot to this node, with the execution order of its
  //! instance (lower runs earlier).
  //! Invalidates previously obtained slot references and spans.
  OXGN_SCN_API auto AddSlot(std::shared_ptr<const data::ScriptAsset> asset,
    int32_t execution_order = 0) noexcept -> bool;

  //! Removes a script slot.
  //! Invalidates previously obtained slot references and spans.
  OXGN_SCN_API auto RemoveSlot(const Slot& slot) noexcept -> bool;

  //! Returns a read-only span of all active script slots.
  //! Returns an empty span if the node is invalid or has no scripting.
  OXGN_SCN_NDAPI auto Slots() const noexcept -> std::span<const Slot>;

  //=== Parameter API ===-----------------------------------------------------//

  //! Sets a runtime parameter override for a specific script slot.
  //! The slot reference must come from this object's current Slots() view.
  OXGN_SCN_API auto SetParameter(const Slot& slot, std::string_view name,
    data::ScriptParam value) noexcept -> bool;

  //! Removes a slot's override of a parameter; see
  //! ScriptingComponent::RemoveParameter().
  OXGN_SCN_API auto RemoveParameter(
    const Slot& slot, std::string_view name) noexcept -> bool;

  //! Gives a slot a new version of its script asset; see
  //! ScriptingComponent::ReplaceSlotAsset().
  OXGN_SCN_API auto ReplaceSlotAsset(const Slot& slot,
    std::shared_ptr<const data::ScriptAsset> asset) noexcept -> bool;

  //! Binds a node parameter of a slot to a node of the same scene.
  OXGN_SCN_API auto BindNodeParameter(const Slot& slot, std::string_view name,
    const SceneNode& target) noexcept -> bool;

  //! Tries to get a parameter value, checking overrides first then falling
  //! back to defaults.
  //! The slot reference must come from this object's current Slots() view.
  OXGN_SCN_NDAPI auto TryGetParameter(
    const Slot& slot, std::string_view name) const noexcept
    -> std::optional<std::reference_wrapper<const data::ScriptParam>>;

  //! Gets a parameter value, checking overrides first then falling back to
  //! defaults.
  //! Throws std::out_of_range when not found.
  OXGN_SCN_NDAPI auto GetParameter(
    const Slot& slot, std::string_view name) const -> const data::ScriptParam&;

  //! Returns effective parameters for the given slot.
  OXGN_SCN_NDAPI auto Parameters(const Slot& slot) const noexcept
    -> EffectiveParametersView;

  //! Marks a slot as ready and installs the resolved executable.
  OXGN_SCN_API auto MarkSlotReady(const Slot& slot,
    std::shared_ptr<const scripting::ScriptExecutable> executable) noexcept
    -> bool;

  //! Marks a slot as compilation-failed and disables execution.
  OXGN_SCN_API auto MarkSlotCompilationFailed(
    const Slot& slot, std::string diagnostic_message) noexcept -> bool;

  struct SafeCallState {
    SceneNode* node = nullptr;
    const Scene* scene = nullptr;
    SceneNodeImpl* node_impl = nullptr;
    ScriptingComponent* scripting = nullptr;

    [[nodiscard]] auto GetComponent() const -> ScriptingComponent&
    {
      return *scripting;
    }
  };

private:
  friend class SceneNode; // to give a node scripts, and to take them

  auto Attach() noexcept -> bool;
  auto Detach() noexcept -> bool;

  // Logging for SafeCall errors
  OXGN_SCN_API auto LogSafeCallError(const char* reason) const noexcept -> void;

  // Validators for SafeCall operations
  class RequiresScriptingValidator;
  [[nodiscard]] auto RequiresScripting() const -> RequiresScriptingValidator;
};

//==============================================================================
// SceneNode::Light Declaration
//==============================================================================

//! The light of a node, for one kind of light: it is given, exchanged and
//! changed here, and nowhere else.
/*!
 Values that are only right together, such as the two angles of a spot light,
 are set together. When the light refuses a value it stays as it was, and
 `error` says why. A light is read with `SceneNode::GetLightAs`.

 ```cpp
 auto lamp = node.GetLight<PointLight>();
 lamp.Attach({ .range = 5.0F });
 lamp.SetColor({ 1.0F, 0.6F, 0.2F });
 ```
*/
template <LightType T>
class SceneNode::Light : public SubInterfaceBase<SceneNode::Light<T>> {
  using Base = SubInterfaceBase<SceneNode::Light<T>>;

public:
  using Settings = T::Settings;

  explicit Light(SceneNode& node) noexcept
    : Base(node)
  {
  }

  //! Gives the node this light. Refused when it has one, of whatever kind.
  OXGN_SCN_API auto Attach(
    const Settings& settings = {}, EditError* error = nullptr) noexcept -> bool;

  //! Gives the node this light, in the place of the one that it has, if any.
  OXGN_SCN_API auto Replace(
    const Settings& settings, EditError* error = nullptr) noexcept -> bool;

  //! Changes the settings of the light that the node has.
  OXGN_SCN_API auto Set(
    const Settings& settings, EditError* error = nullptr) noexcept -> bool;

  //=== What all kinds have ===-----------------------------------------------//

  auto SetAffectsWorld(
    const bool affects_world, EditError* error = nullptr) noexcept -> bool
  {
    return SetCommon(
      &CommonLightProperties::affects_world, affects_world, error);
  }
  auto SetColor(const Vec3& rgb, EditError* error = nullptr) noexcept -> bool
  {
    return SetCommon(&CommonLightProperties::color_rgb, rgb, error);
  }
  auto SetMobility(
    const LightMobility mobility, EditError* error = nullptr) noexcept -> bool
  {
    return SetCommon(&CommonLightProperties::mobility, mobility, error);
  }
  auto SetCastsShadows(
    const bool casts_shadows, EditError* error = nullptr) noexcept -> bool
  {
    return SetCommon(
      &CommonLightProperties::casts_shadows, casts_shadows, error);
  }
  auto SetShadow(
    const ShadowSettings& shadow, EditError* error = nullptr) noexcept -> bool
  {
    return SetCommon(&CommonLightProperties::shadow, shadow, error);
  }
  auto SetExposureCompensationEv(
    const float stops, EditError* error = nullptr) noexcept -> bool
  {
    return SetCommon(
      &CommonLightProperties::exposure_compensation_ev, stops, error);
  }

  //=== Point and spot lights ===---------------------------------------------//

  auto SetRange(const float range, EditError* error = nullptr) noexcept -> bool
    requires(!std::same_as<T, DirectionalLight>)
  {
    return Change([&](Settings& to) -> void { to.range = range; }, error);
  }
  auto SetSourceRadius(const float radius, EditError* error = nullptr) noexcept
    -> bool
    requires(!std::same_as<T, DirectionalLight>)
  {
    return Change(
      [&](Settings& to) -> void { to.source_radius = radius; }, error);
  }
  auto SetLuminousFluxLm(const float flux, EditError* error = nullptr) noexcept
    -> bool
    requires(!std::same_as<T, DirectionalLight>)
  {
    return Change(
      [&](Settings& to) -> void { to.luminous_flux_lm = flux; }, error);
  }

  //! Both angles together: the inner one is never wider than the outer one.
  // A pair in the wrong order is refused.
  // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
  auto SetConeAnglesRadians(const float inner, const float outer,
    EditError* error = nullptr) noexcept -> bool
    requires std::same_as<T, SpotLight>
  {
    return Change(
      [&](Settings& to) -> void {
        to.inner_cone_angle_radians = inner;
        to.outer_cone_angle_radians = outer;
      },
      error);
  }

  //=== Directional lights ===------------------------------------------------//

  auto SetIntensityLux(const float lux, EditError* error = nullptr) noexcept
    -> bool
    requires std::same_as<T, DirectionalLight>
  {
    return Change([&](Settings& to) -> void { to.intensity_lux = lux; }, error);
  }
  auto SetAngularSizeRadians(
    const float angle, EditError* error = nullptr) noexcept -> bool
    requires std::same_as<T, DirectionalLight>
  {
    return Change(
      [&](Settings& to) -> void { to.angular_size_radians = angle; }, error);
  }
  //! Makes it a light of the sky. Refused when another light is that one.
  auto SetAtmosphereLightSlot(
    const AtmosphereLightSlot slot, EditError* error = nullptr) noexcept -> bool
    requires std::same_as<T, DirectionalLight>
  {
    return Change(
      [&](Settings& to) -> void { to.atmosphere_light_slot = slot; }, error);
  }
  auto SetUsePerPixelAtmosphereTransmittance(
    const bool enabled, EditError* error = nullptr) noexcept -> bool
    requires std::same_as<T, DirectionalLight>
  {
    return Change(
      [&](Settings& to) -> void {
        to.use_per_pixel_atmosphere_transmittance = enabled;
      },
      error);
  }
  auto SetAtmosphereDiskLuminanceScale(
    const Vec3& scale_rgb, EditError* error = nullptr) noexcept -> bool
    requires std::same_as<T, DirectionalLight>
  {
    return Change(
      [&](Settings& to) -> void {
        to.atmosphere_disk_luminance_scale = scale_rgb;
      },
      error);
  }
  auto SetCascadedShadows(const CascadedShadowSettings& cascades,
    EditError* error = nullptr) noexcept -> bool
    requires std::same_as<T, DirectionalLight>
  {
    return Change(
      [&](Settings& to) -> void { to.cascaded_shadows = cascades; }, error);
  }

  struct SafeCallState {
    SceneNodeImpl* node_impl = nullptr;

    [[nodiscard]] auto GetComponent() const -> T&
    {
      return node_impl->GetComponent<T>();
    }
  };

private:
  friend class SceneNode; // to take a light of any kind

  auto Detach() noexcept -> bool;

  //! Whether no other light of the scene has the slot that these settings ask
  //! for.
  auto CanHaveSlot(const Settings& settings, EditError* error) const noexcept
    -> bool;

  template <typename Edit>
  auto Change(const Edit& edit, EditError* const error) noexcept -> bool
  {
    auto settings = Settings {};
    if (const auto light = this->node_->template GetLightAs<T>()) {
      settings = light->get().GetSettings();
    }
    edit(settings);
    return Set(settings, error);
  }

  template <typename V>
  auto SetCommon(V CommonLightProperties::* const value, const V& to,
    EditError* const error) noexcept -> bool
  {
    return Change(
      [&](Settings& settings) -> void { settings.common.*value = to; }, error);
  }
};

//==============================================================================
// SceneNode::Instance
//==============================================================================

//! The scene an instance root instances (its `SceneInstanceComponent`).
class SceneNode::Instance {
public:
  explicit Instance(SceneNode& node) noexcept
    : node_(&node)
  {
  }

  //! True when the node is an instance root.
  OXGN_SCN_NDAPI auto IsInstanceRoot() const noexcept -> bool;

  //! The instanced scene; null when the node is not an instance root.
  OXGN_SCN_NDAPI auto Source() const noexcept
    -> std::shared_ptr<const data::SceneAsset>;

  //! The instancing scene's changes below the root.
  OXGN_SCN_NDAPI auto Changes() const noexcept
    -> std::span<const data::SceneChange>;

  //! The node `path` names below the root: one node ID per nesting level,
  //! shallowest first, each level found through its instance root.
  OXGN_SCN_NDAPI auto Find(std::span<const data::NodeId> path) const
    -> std::optional<SceneNode>;

private:
  observer_ptr<SceneNode> node_;
};

} // namespace oxygen::scene
