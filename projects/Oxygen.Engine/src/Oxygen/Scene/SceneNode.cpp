//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include <fmt/format.h>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/NoStd.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Resource.h>
#include <Oxygen/Base/ResourceHandle.h>
#include <Oxygen/Core/SafeCall.h>
#include <Oxygen/Core/Scripting/ScriptExecutable.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Scene/Camera/Orthographic.h>
#include <Oxygen/Scene/Camera/Perspective.h>
#include <Oxygen/Scene/Detail/NodeData.h>
#include <Oxygen/Scene/Detail/SceneNode_safecall_impl.h> // IWYU pragma: keep
#include <Oxygen/Scene/Detail/WriteKey.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Internal/ComponentKinds.h>
#include <Oxygen/Scene/Internal/IMutationCollector.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Light/SpotLight.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/SceneNodeImpl.h>
#include <Oxygen/Scene/Scripting/ScriptingComponent.h>
#include <Oxygen/Scene/Types/Flags.h>

using oxygen::scene::SceneNode;
using oxygen::scene::SceneNodeImpl;

using oxygen::scene::OrthographicCamera;
using oxygen::scene::PerspectiveCamera;

using oxygen::scene::DirectionalLight;
using oxygen::scene::PointLight;
using oxygen::scene::SpotLight;

// =============================================================================
// SceneNode Validator Implementations
// =============================================================================

auto SceneNode::SafeCallReport::LogSafeCallError(
  const char* const reason) const noexcept -> void
{
  static_assert(HasLogSafeCallError<SafeCallReport>);
  try {
    DLOG_F(ERROR, "Operation on SceneNode {} failed: {}",
      nostd::to_string(*node), reason);
    if (error != nullptr) {
      *error = { .field = "node", .message = reason };
    }
  } catch (...) {
    // If reporting fails, we can do nothing about it
    (void)0;
  }
}

auto SceneNode::NodeIsValid() const -> NodeIsValidValidator
{
  // Cast away const to handle lazy invalidation (an internal detail).
  return NodeIsValidValidator {
    const_cast<SceneNode&>(*this) // NOLINT(*-const-cast)
  };
}

auto SceneNode::NodeIsValidAndInScene() const -> NodeIsValidAndInSceneValidator
{
  // Cast away const to handle lazy invalidation (an internal detail).
  return NodeIsValidAndInSceneValidator {
    const_cast<SceneNode&>(*this) // NOLINT(*-const-cast)
  };
}

// =============================================================================
// SceneNode Implementations
// =============================================================================

/*!
 This constructor creates an invalid SceneNode that cannot be used for any
 operations. It is primarily intended as a placeholder node, and for use by
 std:: containers.
*/
SceneNode::SceneNode()
  : Resource(
      NodeHandle { NodeHandle::kInvalidIndex, NodeHandle::kInvalidSceneId })
{
}

/*!
 This constructor creates an invalid SceneNode that cannot be used for any
 operations. It is primarily intended as a placeholder node, and for use by
 std:: containers. It is still associated with the given scene, which must not
 be expired.

 @param scene_weak A weak pointer (not expired) to the Scene this node is
 associated with.
*/
SceneNode::SceneNode(std::weak_ptr<const Scene> scene_weak)
  : Resource(
      NodeHandle { NodeHandle::kInvalidIndex, scene_weak.lock()->GetId() })
  , scene_weak_(std::move(scene_weak))
{
}

/*!
  This constructor creates a SceneNode that is associated with the given scene
  and has a valid handle. The node is expected to be valid and in the scene.

  @param scene_weak A weak pointer (not expired) to the Scene this node is
  @param handle A valid NodeHandle for this SceneNode.
  associated with.
*/
SceneNode::SceneNode(
  std::weak_ptr<const Scene> scene_weak, const NodeHandle& handle)
  : Resource(handle)
  , scene_weak_(std::move(scene_weak))
{
  DCHECK_F(handle.IsValid(), "expecting a valid NodeHandle");
  DCHECK_F(!scene_weak_.expired(), "expecting a non-expired Scene");
}

auto oxygen::scene::to_string(const SceneNode& node) noexcept -> std::string
{
  if (!node.IsValid()) {
    return "SN(invalid)";
  }
#ifndef NDEBUG
  // In debug mode, include the name of the node if it exists
  return fmt::format(
    "SN({}, n='{}')", to_string_compact(node.GetHandle()), node.GetName());
#else // defined(NDEBUG)
  return fmt::format("SN({})", to_string_compact(node.GetHandle()));
#endif // defined(NDEBUG)
}

/*!
 @return The underlying SceneNodeImpl object, to read it, or std::nullopt if the
 node is invalid or expired.
*/
auto SceneNode::GetImpl() const noexcept -> OptionalConstRefToImpl
{
  if (const auto impl = FindImpl(); impl != nullptr) {
    return std::cref(*impl);
  }
  return std::nullopt;
}

auto SceneNode::FindImpl() const noexcept -> observer_ptr<SceneNodeImpl>
{
  return SafeCall(NodeIsValidAndInScene(),
    [](const SafeCallState& state) -> observer_ptr<SceneNodeImpl> {
      return observer_ptr { state.node_impl };
    });
}

auto SceneNode::GetLocalFog() & noexcept -> LocalFog { return LocalFog(*this); }

auto SceneNode::GetLocalFog() const& noexcept -> LocalFog
{
  // NOLINTNEXTLINE(*-pro-type-const-cast)
  return LocalFog(const_cast<SceneNode&>(*this));
}

auto SceneNode::GetFlags() & noexcept -> NodeFlags { return NodeFlags(*this); }

auto SceneNode::GetFlags() const& noexcept -> NodeFlags
{
  // NOLINTNEXTLINE(*-pro-type-const-cast)
  return NodeFlags(const_cast<SceneNode&>(*this));
}

/*!
 @return The flags as they are now, or std::nullopt if the node is no longer
 valid.
*/
auto SceneNode::NodeFlags::Get() const noexcept -> std::optional<Flags>
{
  return node_->Read<detail::NodeData>().transform(
    [](const auto& data) -> Flags { return data.get().GetFlags(); });
}

/*!
 @return True if the flag was set, false if the node is no longer valid.
*/
auto SceneNode::NodeFlags::SetLocalValue(
  const SceneNodeFlags flag, const bool value) noexcept -> bool
{
  return Write(node_->NodeIsValidAndInScene(), &detail::NodeData::SetLocalValue,
    flag, value);
}

/*!
 @return True if the flag was set, false if the node is no longer valid.
*/
auto SceneNode::NodeFlags::SetInherited(
  const SceneNodeFlags flag, const bool inherited) noexcept -> bool
{
  return Write(node_->NodeIsValidAndInScene(), &detail::NodeData::SetInherited,
    flag, inherited);
}

/*!
 The effective values among them count at once, without an update. The children
 take what they inherit from them with the next update.

 @return True if the flags were set, false if the node is no longer valid.
*/
auto SceneNode::NodeFlags::Replace(const Flags& flags) noexcept -> bool
{
  const auto replaced
    = Write(node_->NodeIsValidAndInScene(), &detail::NodeData::Replace, flags);
  for (auto child = node_->GetFirstChild(); child.has_value();
    child = child->GetNextSibling()) {
    auto flags_below = child->GetFlags();
    flags_below.Write(
      child->NodeIsValidAndInScene(), &detail::NodeData::InheritAnew);
  }
  return replaced;
}

auto SceneNode::IsAlive() const noexcept -> bool
{
  return IsValid() && !scene_weak_.expired()
    && scene_weak_.lock()->Contains(*this);
}

auto SceneNode::GetParent() noexcept -> std::optional<SceneNode>
{
  return SafeCall(NodeIsValidAndInScene(),
    [&](const SafeCallState& state) -> std::optional<SceneNode> {
      DCHECK_EQ_F(state.node, this);
      DCHECK_NOTNULL_F(state.scene);
      DCHECK_NOTNULL_F(state.node_impl);

      return state.scene->GetParentUnsafe(*this, state.node_impl);
    });
}

auto SceneNode::GetFirstChild() noexcept -> std::optional<SceneNode>
{
  return SafeCall(NodeIsValidAndInScene(),
    [&](const SafeCallState& state) -> std::optional<SceneNode> {
      DCHECK_EQ_F(state.node, this);
      DCHECK_NOTNULL_F(state.scene);
      DCHECK_NOTNULL_F(state.node_impl);

      return state.scene->GetFirstChildUnsafe(*this, state.node_impl);
    });
}

auto SceneNode::GetNextSibling() noexcept -> std::optional<SceneNode>
{
  return SafeCall(NodeIsValidAndInScene(),
    [&](const SafeCallState& state) -> std::optional<SceneNode> {
      DCHECK_EQ_F(state.node, this);
      DCHECK_NOTNULL_F(state.scene);
      DCHECK_NOTNULL_F(state.node_impl);

      return state.scene->GetNextSiblingUnsafe(*this, state.node_impl);
    });
}

auto SceneNode::GetPrevSibling() noexcept -> std::optional<SceneNode>
{
  return SafeCall(NodeIsValidAndInScene(),
    [&](const SafeCallState& state) -> std::optional<SceneNode> {
      DCHECK_EQ_F(state.node, this);
      DCHECK_NOTNULL_F(state.scene);
      DCHECK_NOTNULL_F(state.node_impl);

      return state.scene->GetPrevSiblingUnsafe(*this, state.node_impl);
    });
}

auto SceneNode::HasParent() noexcept -> bool
{
  return SafeCall(
    NodeIsValidAndInScene(), [&](const SafeCallState& state) -> bool {
      DCHECK_EQ_F(state.node, this);
      DCHECK_NOTNULL_F(state.scene);
      DCHECK_NOTNULL_F(state.node_impl);

      return state.scene->HasParentUnsafe(*this, state.node_impl);
    });
}

auto SceneNode::HasChildren() noexcept -> bool
{
  return SafeCall(
    NodeIsValidAndInScene(), [&](const SafeCallState& state) -> bool {
      DCHECK_EQ_F(state.node, this);
      DCHECK_NOTNULL_F(state.scene);
      DCHECK_NOTNULL_F(state.node_impl);

      return state.scene->HasChildrenUnsafe(*this, state.node_impl);
    });
}

auto SceneNode::IsRoot() noexcept -> bool { return !HasParent(); }

/*!
 The Transform interface provides convenient, type-safe access to the node's
 TransformComponent while respecting the scene's caching and dirty marking
 systems. Unlike direct component access, Transform operations are aware of
 scene hierarchy and provide additional convenience methods.

 @return Transform interface wrapper for this node's transform operations.
 @note If the node has no TransformComponent, operations will be no-ops.
*/

auto SceneNode::GetTransform() & noexcept -> Transform
{
  return Transform(*this);
}

/*!
 @copydoc SceneNode::GetTransform() const
*/
auto SceneNode::GetTransform() const& noexcept -> Transform
{
  return Transform(
    const_cast<SceneNode&>(*this)); // NOLINT(*-pro-type-const-cast)
}

/*! The Renderable interface provides safe access to geometry/submesh/LOD APIs
    without exposing component types. */
auto SceneNode::GetRenderable() & noexcept -> Renderable
{
  return Renderable(*this);
}

/*! @copydoc SceneNode::GetRenderable() */
auto SceneNode::GetRenderable() const& noexcept -> Renderable
{
  return Renderable(
    const_cast<SceneNode&>(*this)); // NOLINT(*-pro-type-const-cast)
}

/*! Gets the name of this SceneNode, or an empty string if invalid. */
auto SceneNode::GetName() const noexcept -> std::string
{
  // We do not use validators and SafeCall here, because that may trigger lazy
  // invalidation, would require a mutable SceneNode.
  const auto scene = scene_weak_.lock();
  if (!scene) [[unlikely]] {
    return "__not_in_scene__";
  }
  const auto impl_ref = scene->TryGetNodeImpl(GetHandle());
  if (impl_ref == nullptr) [[unlikely]] {
    return "__not_in_scene__";
  }
  return std::string { impl_ref->GetName() };
}

/*! Sets the name of this SceneNode. Returns true if successful. */
auto SceneNode::SetName(const std::string& name) noexcept -> bool
{
  return SafeCall(
    NodeIsValidAndInScene(), [&](const SafeCallState& state) -> bool {
      DCHECK_EQ_F(state.node, this);
      DCHECK_NOTNULL_F(state.scene);
      DCHECK_NOTNULL_F(state.node_impl);

      state.node_impl->SetName(name);
      return true;
    });
}

auto SceneNode::NoteChange(SceneNodeImpl& impl,
  const detail::FlagsChange /*change*/) const noexcept -> void
{
  if (const auto scene = std::const_pointer_cast<Scene>(scene_weak_.lock())) {
    scene->NoteChange(GetHandle(), impl);
  }
}

auto SceneNode::NoteChange(SceneNodeImpl& impl,
  const detail::LookChange /*change*/) const noexcept -> void
{
  if (const auto scene = std::const_pointer_cast<Scene>(scene_weak_.lock())) {
    scene->NoteChange(GetHandle(), impl);
  }
}

auto SceneNode::NoteChange(SceneNodeImpl& impl,
  const detail::PlaceChange /*change*/) const noexcept -> void
{
  const auto scene = std::const_pointer_cast<Scene>(scene_weak_.lock());
  if (!scene) {
    return;
  }
  scene->NoteMoved(GetHandle(), impl);
  if (const auto collector = scene->AsMutationCollector();
    collector != nullptr) {
    collector->CollectTransformChanged(GetHandle());
  }
}

auto SceneNode::NoteChange(SceneNodeImpl& /*impl*/,
  const detail::LightChange /*change*/) const noexcept -> void
{
  const auto scene = scene_weak_.lock();
  if (!scene) {
    return;
  }
  if (const auto collector = scene->AsMutationCollector();
    collector != nullptr) {
    collector->CollectLightChanged(GetHandle());
  }
}

auto SceneNode::NoteChange(SceneNodeImpl& /*impl*/,
  const detail::SlotChange& change) const noexcept -> void
{
  if (const auto scene = scene_weak_.lock()) {
    scene->NoteChange(GetHandle(), change);
  }
}

auto SceneNode::Refuse(EditError why, EditError* const error) const noexcept
  -> bool
{
  LOG_F(WARNING, "Edit of {} refused: {}: {}", nostd::to_string(*this),
    why.field, why.message);
  if (error != nullptr) {
    *error = std::move(why);
  }
  return false;
}

//=== Camera Attachment ===---------------------------------------------------//

/*!
 @return True if the node had a camera.
*/
auto SceneNode::DetachCamera() noexcept -> bool
{
  return Camera<PerspectiveCamera>(*this).Detach()
    || Camera<OrthographicCamera>(*this).Detach();
}

//! Whether the node has a camera, of whatever kind.
auto SceneNode::HasCamera() const noexcept -> bool
{
  const auto impl = FindImpl();
  return impl != nullptr && internal::CameraKinds::IsOn(*impl);
}

//=== Light Attachment ===----------------------------------------------------//

/*!
 @return True if the node had a light.
*/
auto SceneNode::DetachLight() noexcept -> bool
{
  return Light<DirectionalLight>(*this).Detach()
    || Light<PointLight>(*this).Detach() || Light<SpotLight>(*this).Detach();
}

/*!
 Checks if a light component is attached to this SceneNode.

 @return True if a light component (DirectionalLight, PointLight, or SpotLight)
 is attached; false otherwise or if the node is invalid.

 @see GetLight, GetLightAs, DetachLight
*/
auto SceneNode::HasLight() const noexcept -> bool
{
  const auto impl = FindImpl();
  return impl != nullptr && internal::LightKinds::IsOn(*impl);
}

//=== Scripting Access ===--------------------------------------------------//

auto SceneNode::GetScripting() & noexcept -> Scripting
{
  return Scripting(*this);
}

auto SceneNode::GetScripting() const& noexcept -> Scripting
{
  // NOLINTNEXTLINE(*-pro-type-const-cast)
  return Scripting(const_cast<SceneNode&>(*this));
}

//=== Scripting Attachment ===----------------------------------------------//

auto SceneNode::AttachScripting() noexcept -> bool
{
  return Scripting(*this).Attach();
}

auto SceneNode::DetachScripting() noexcept -> bool
{
  return Scripting(*this).Detach();
}

auto SceneNode::HasScripting() const noexcept -> bool
{
  return Read<ScriptingComponent>().has_value();
}

//==============================================================================
// SceneNode::Scripting Implementation
//==============================================================================

auto SceneNode::Scripting::Attach() noexcept -> bool
{
  return SafeCall(
    node_->NodeIsValidAndInScene(), [&](const SafeCallState& state) -> bool {
      if (state.node_impl->HasComponent<ScriptingComponent>()) {
        return false;
      }
      AttachComponent<ScriptingComponent>(*state.node_impl);
      return true;
    });
}

auto SceneNode::Scripting::Detach() noexcept -> bool
{
  return SafeCall(
    node_->NodeIsValidAndInScene(), [&](const SafeCallState& state) -> bool {
      if (!state.node_impl->HasComponent<ScriptingComponent>()) {
        return false;
      }
      node_->scene_weak_.lock()->NoteActiveSlots(node_->GetHandle(),
        *state.node_impl, detail::SlotChange::Kind::kStopped);
      DetachComponent<ScriptingComponent>(*state.node_impl);
      return true;
    });
}

auto SceneNode::Scripting::AddSlot(
  std::shared_ptr<const data::ScriptAsset> asset,
  const int32_t execution_order) noexcept -> bool
{
  return Write(node_->NodeHas<ScriptingComponent>(),
    &ScriptingComponent::AddSlot, std::move(asset), execution_order);
}

auto SceneNode::Scripting::RemoveSlot(const Slot& slot) noexcept -> bool
{
  return Write(node_->NodeHas<ScriptingComponent>(),
    &ScriptingComponent::RemoveSlot, slot);
}

auto SceneNode::Scripting::Slots() const noexcept -> std::span<const Slot>
{
  const auto scripts = node_->Read<ScriptingComponent>();
  return scripts ? scripts->get().Slots() : std::span<const Slot> {};
}

auto SceneNode::Scripting::SetParameter(const Slot& slot, std::string_view name,
  data::ScriptParam value) noexcept -> bool
{
  return Write(node_->NodeHas<ScriptingComponent>(),
    &ScriptingComponent::SetParameter, slot, name, std::move(value));
}

auto SceneNode::Scripting::RemoveParameter(
  const Slot& slot, const std::string_view name) noexcept -> bool
{
  return Write(node_->NodeHas<ScriptingComponent>(),
    &ScriptingComponent::RemoveParameter, slot, name);
}

auto SceneNode::Scripting::ReplaceSlotAsset(const Slot& slot,
  std::shared_ptr<const data::ScriptAsset> asset) noexcept -> bool
{
  return Write(node_->NodeHas<ScriptingComponent>(),
    &ScriptingComponent::ReplaceSlotAsset, slot, std::move(asset));
}

auto SceneNode::Scripting::BindNodeParameter(const Slot& slot,
  const std::string_view name, const SceneNode& target) noexcept -> bool
{
  return Write(node_->NodeHas<ScriptingComponent>(),
    &ScriptingComponent::BindNodeParameter, slot, name, target.GetHandle());
}

auto SceneNode::Scripting::TryGetParameter(
  const Slot& slot, std::string_view name) const noexcept
  -> std::optional<std::reference_wrapper<const data::ScriptParam>>
{
  const auto scripts = node_->Read<ScriptingComponent>();
  return scripts ? scripts->get().TryGetParameter(slot, name) : std::nullopt;
}

auto SceneNode::Scripting::GetParameter(
  const Slot& slot, std::string_view name) const -> const data::ScriptParam&
{
  if (const auto value = TryGetParameter(slot, name)) {
    return value->get();
  }
  throw std::out_of_range(
    "Scripting parameter '" + std::string(name) + "' was not found");
}

auto SceneNode::Scripting::Parameters(const Slot& slot) const noexcept
  -> EffectiveParametersView
{
  const auto scripts = node_->Read<ScriptingComponent>();
  return scripts ? scripts->get().Parameters(slot) : EffectiveParametersView {};
}

auto SceneNode::Scripting::MarkSlotReady(const Slot& slot,
  std::shared_ptr<const scripting::ScriptExecutable> executable) noexcept
  -> bool
{
  return Write(node_->NodeHas<ScriptingComponent>(),
    &ScriptingComponent::MarkSlotReady, slot, std::move(executable));
}

auto SceneNode::Scripting::MarkSlotCompilationFailed(
  const Slot& slot, std::string diagnostic_message) noexcept -> bool
{
  return Write(node_->NodeHas<ScriptingComponent>(),
    &ScriptingComponent::MarkSlotCompilationFailed, slot,
    std::move(diagnostic_message));
}
