//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <memory>
#include <span>
#include <utility>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Sha256.h>
#include <Oxygen/Core/Scripting/ScriptExecutable.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/PakFormat_scripting.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Scene/Camera/Perspective.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Scripting/ScriptingComponent.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/RuntimeScriptSlotId.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::data::AssetKey;
using oxygen::data::ScriptAsset;
using oxygen::data::pak::scripting::ScriptAssetDesc;
using oxygen::scene::DirectionalLight;
using oxygen::scene::ISceneObserver;
using oxygen::scene::NodeHandle;
using oxygen::scene::PerspectiveCamera;
using oxygen::scene::Scene;
using oxygen::scene::SceneMutationMask;
using oxygen::scene::ScriptingComponent;
using oxygen::scripting::ScriptExecutable;

auto MakeScriptAsset() -> std::shared_ptr<const ScriptAsset>
{
  ScriptAssetDesc desc {};
  return std::make_shared<ScriptAsset>(AssetKey {}, desc);
}

class HashExecutable final : public ScriptExecutable {
public:
  //! An executable whose content hash is the SHA-256 of `id`.
  explicit HashExecutable(const uint64_t id) noexcept
    : hash_(oxygen::base::ComputeSha256(std::as_bytes(std::span(&id, 1U))))
  {
  }

  auto Run() const noexcept -> void override { }

  [[nodiscard]] auto ContentHash() const noexcept
    -> oxygen::base::Sha256Digest override
  {
    return hash_;
  }

private:
  oxygen::base::Sha256Digest hash_ {};
};

struct ScriptSlotEvent final {
  NodeHandle node_handle;
  oxygen::scene::RuntimeScriptSlotId slot_id;
};

class TestSceneObserver final : public ISceneObserver {
public:
  auto OnScriptSlotActivated(const NodeHandle& node_handle,
    const oxygen::scene::RuntimeScriptSlotId slot_id,
    const ScriptingComponent::Slot& /*slot*/) noexcept -> void override
  {
    activated.push_back(ScriptSlotEvent {
      .node_handle = node_handle,
      .slot_id = slot_id,
    });
  }

  auto OnScriptSlotChanged(const NodeHandle& node_handle,
    const oxygen::scene::RuntimeScriptSlotId slot_id,
    const ScriptingComponent::Slot& /*slot*/) noexcept -> void override
  {
    changed.push_back(ScriptSlotEvent {
      .node_handle = node_handle,
      .slot_id = slot_id,
    });
  }

  auto OnScriptSlotDeactivated(const NodeHandle& node_handle,
    const oxygen::scene::RuntimeScriptSlotId slot_id) noexcept -> void override
  {
    deactivated.push_back(ScriptSlotEvent {
      .node_handle = node_handle,
      .slot_id = slot_id,
    });
  }

  auto OnLightChanged(const NodeHandle& node_handle) noexcept -> void override
  {
    light_changed.push_back(node_handle);
  }

  auto OnCameraChanged(const NodeHandle& node_handle) noexcept -> void override
  {
    camera_changed.push_back(node_handle);
  }

  std::vector<ScriptSlotEvent> activated;
  std::vector<ScriptSlotEvent> changed;
  std::vector<ScriptSlotEvent> deactivated;
  std::vector<NodeHandle> light_changed;
  std::vector<NodeHandle> camera_changed;
};

auto BuildSceneWithScriptSlot()
  -> std::pair<std::shared_ptr<Scene>, oxygen::scene::SceneNode>
{
  auto scene = std::make_shared<Scene>("observer-sync-test");
  auto node = scene->CreateNode("script-node");
  if (!node.IsValid()) {
    return { {}, {} };
  }
  if (!node.AttachScripting()) {
    return { {}, {} };
  }

  auto scripting = node.GetScripting();
  if (!scripting.AddSlot(MakeScriptAsset())) {
    return { {}, {} };
  }
  const auto slots = scripting.Slots();
  if (slots.empty()) {
    return { {}, {} };
  }
  return { std::move(scene), node };
}

NOLINT_TEST(
  SceneMutationObserverSyncTest, FirstSyncActivatesAndSecondSyncIsStable)
{
  auto [scene, node] = BuildSceneWithScriptSlot();
  ASSERT_NE(scene, nullptr);
  ASSERT_TRUE(node.IsValid());

  TestSceneObserver observer;
  ASSERT_TRUE(scene->RegisterObserver(oxygen::observer_ptr { &observer }));

  auto scripting = node.GetScripting();
  const auto slots = scripting.Slots();
  ASSERT_EQ(slots.size(), 1U);
  ASSERT_TRUE(scripting.MarkSlotReady(
    slots.front(), std::make_shared<const HashExecutable>(1001)));

  scene->SyncObservers();
  ASSERT_EQ(observer.activated.size(), 1U);
  EXPECT_TRUE(observer.changed.empty());
  EXPECT_TRUE(observer.deactivated.empty());
  const auto counters_after_first_sync = scene->GetMutationDispatchCounters();
  EXPECT_EQ(counters_after_first_sync.sync_calls, 1U);
  EXPECT_EQ(counters_after_first_sync.frames_with_mutations, 1U);
  EXPECT_EQ(counters_after_first_sync.drained_records, 1U);
  EXPECT_EQ(counters_after_first_sync.script_records_dispatched, 1U);
  EXPECT_EQ(counters_after_first_sync.light_records_coalesced_in, 0U);
  EXPECT_EQ(counters_after_first_sync.light_records_dispatched, 0U);
  EXPECT_EQ(counters_after_first_sync.camera_records_coalesced_in, 0U);
  EXPECT_EQ(counters_after_first_sync.camera_records_dispatched, 0U);

  scene->SyncObservers();
  EXPECT_EQ(observer.activated.size(), 1U);
  EXPECT_TRUE(observer.changed.empty());
  EXPECT_TRUE(observer.deactivated.empty());
  const auto counters_after_second_sync = scene->GetMutationDispatchCounters();
  EXPECT_EQ(counters_after_second_sync.sync_calls, 2U);
  EXPECT_EQ(counters_after_second_sync.frames_with_mutations, 1U);
  EXPECT_EQ(counters_after_second_sync.drained_records, 1U);
  EXPECT_EQ(counters_after_second_sync.script_records_dispatched, 1U);
  EXPECT_TRUE(observer.light_changed.empty());
  EXPECT_TRUE(observer.camera_changed.empty());
}

//! The scripts of a clone report to its scene, under the clone's own handle.
NOLINT_TEST(SceneMutationObserverSyncTest, ClonedScriptReportsItsOwnChanges)
{
  auto [scene, node] = BuildSceneWithScriptSlot();
  ASSERT_NE(scene, nullptr);
  TestSceneObserver observer;
  ASSERT_TRUE(scene->RegisterObserver(oxygen::observer_ptr { &observer }));
  auto clone = scene->CreateNodeFrom(node, "clone");
  ASSERT_HAS_VALUE(clone);

  auto scripting = clone->GetScripting();
  ASSERT_EQ(scripting.Slots().size(), 1U);
  ASSERT_TRUE(scripting.MarkSlotReady(
    scripting.Slots().front(), std::make_shared<const HashExecutable>(1001)));
  scene->SyncObservers();
  ASSERT_EQ(observer.activated.size(), 1U);
  EXPECT_EQ(observer.activated.front().node_handle, clone->GetHandle());

  ASSERT_TRUE(scripting.MarkSlotReady(
    scripting.Slots().front(), std::make_shared<const HashExecutable>(2002)));
  scene->SyncObservers();
  ASSERT_EQ(observer.changed.size(), 1U);
  EXPECT_EQ(observer.changed.front().node_handle, clone->GetHandle());

  const auto handle = clone->GetHandle();
  ASSERT_TRUE(scene->DestroyNode(*clone));
  scene->SyncObservers();
  ASSERT_EQ(observer.deactivated.size(), 1U);
  EXPECT_EQ(observer.deactivated.front().node_handle, handle);
}

//! A script that is ready when its node is cloned is active in the clone, also
//! below the root of a cloned hierarchy and in another scene.
NOLINT_TEST(SceneMutationObserverSyncTest, CloneOfReadyScriptIsActivated)
{
  auto [scene, node] = BuildSceneWithScriptSlot();
  ASSERT_NE(scene, nullptr);
  auto scripting = node.GetScripting();
  ASSERT_TRUE(scripting.MarkSlotReady(
    scripting.Slots().front(), std::make_shared<const HashExecutable>(1001)));
  auto root = scene->CreateNode("root");
  ASSERT_TRUE(scene->ReparentNode(node, root));

  const auto target = std::make_shared<Scene>("clone-target");
  TestSceneObserver observer;
  ASSERT_TRUE(target->RegisterObserver(oxygen::observer_ptr { &observer }));

  auto cloned_root = target->CreateHierarchyFrom(root, "cloned-root");
  const auto cloned_node = cloned_root.GetFirstChild();
  ASSERT_HAS_VALUE(cloned_node);
  target->SyncObservers();
  ASSERT_EQ(observer.activated.size(), 1U);
  EXPECT_EQ(observer.activated.front().node_handle, cloned_node->GetHandle());
}

//! Observers hear of the light and the camera of a clone.
NOLINT_TEST(SceneMutationObserverSyncTest, ClonedLightAndCameraAreReported)
{
  const auto scene = std::make_shared<Scene>("clone-sync");
  auto light = scene->CreateNode("light");
  auto camera = scene->CreateNode("camera");
  ASSERT_TRUE(light.GetLight<DirectionalLight>().Attach());
  ASSERT_TRUE(camera.AttachCamera(std::make_unique<PerspectiveCamera>()));
  TestSceneObserver observer;
  ASSERT_TRUE(scene->RegisterObserver(oxygen::observer_ptr { &observer }));

  const auto light_clone = scene->CreateNodeFrom(light, "light clone");
  const auto camera_clone = scene->CreateNodeFrom(camera, "camera clone");
  ASSERT_HAS_VALUE(light_clone);
  ASSERT_HAS_VALUE(camera_clone);
  scene->SyncObservers();
  ASSERT_EQ(observer.light_changed.size(), 1U);
  EXPECT_EQ(observer.light_changed.front(), light_clone->GetHandle());
  ASSERT_EQ(observer.camera_changed.size(), 1U);
  EXPECT_EQ(observer.camera_changed.front(), camera_clone->GetHandle());
}

NOLINT_TEST(SceneMutationObserverSyncTest, ChangedExecutableEmitsChangedEvent)
{
  auto [scene, node] = BuildSceneWithScriptSlot();
  ASSERT_NE(scene, nullptr);
  ASSERT_TRUE(node.IsValid());

  TestSceneObserver observer;
  ASSERT_TRUE(scene->RegisterObserver(oxygen::observer_ptr { &observer }));

  auto scripting = node.GetScripting();
  const auto slots = scripting.Slots();
  ASSERT_EQ(slots.size(), 1U);
  ASSERT_TRUE(scripting.MarkSlotReady(
    slots.front(), std::make_shared<const HashExecutable>(1001)));
  scene->SyncObservers();

  const auto new_executable = std::make_shared<const HashExecutable>(2002);
  ASSERT_TRUE(scripting.MarkSlotReady(slots.front(), new_executable));

  scene->SyncObservers();
  ASSERT_EQ(observer.changed.size(), 1U);
  EXPECT_EQ(observer.changed.front().node_handle, node.GetHandle());
  EXPECT_EQ(observer.changed.front().slot_id, scripting.Slots().front().Id());

  // The same code again is no change, and no code at all is refused.
  EXPECT_TRUE(scripting.MarkSlotReady(slots.front(), new_executable));
  EXPECT_FALSE(scripting.MarkSlotReady(slots.front(), nullptr));
  scene->SyncObservers();
  EXPECT_EQ(observer.changed.size(), 1U);
}

NOLINT_TEST(SceneMutationObserverSyncTest,
  QueuedActivationDoesNotHideReplacementAfterRegistration)
{
  auto [scene, node] = BuildSceneWithScriptSlot();
  ASSERT_NE(scene, nullptr);
  auto scripting = node.GetScripting();
  const auto slots = scripting.Slots();
  ASSERT_EQ(slots.size(), 1U);
  ASSERT_TRUE(scripting.MarkSlotReady(
    slots.front(), std::make_shared<const HashExecutable>(1001)));

  TestSceneObserver observer;
  ASSERT_TRUE(scene->RegisterObserver(oxygen::observer_ptr { &observer }));
  const auto replacement = std::make_shared<const HashExecutable>(2002);
  ASSERT_TRUE(scripting.MarkSlotReady(slots.front(), replacement));
  scene->SyncObservers();
  EXPECT_TRUE(observer.activated.empty());
  ASSERT_EQ(observer.changed.size(), 1U);
  EXPECT_EQ(observer.changed.front().node_handle, node.GetHandle());

  // Publishing the same executable again does not create another mutation.
  ASSERT_TRUE(scripting.MarkSlotReady(slots.front(), replacement));
  scene->SyncObservers();
  EXPECT_EQ(observer.changed.size(), 1U);
}

NOLINT_TEST(SceneMutationObserverSyncTest, RemovedSlotEmitsDeactivatedEvent)
{
  auto [scene, node] = BuildSceneWithScriptSlot();
  ASSERT_NE(scene, nullptr);
  ASSERT_TRUE(node.IsValid());

  TestSceneObserver observer;
  ASSERT_TRUE(scene->RegisterObserver(oxygen::observer_ptr { &observer }));

  auto scripting = node.GetScripting();
  const auto slots = scripting.Slots();
  ASSERT_EQ(slots.size(), 1U);
  ASSERT_TRUE(scripting.MarkSlotReady(
    slots.front(), std::make_shared<const HashExecutable>(1001)));
  scene->SyncObservers();

  const auto removed_id = slots.front().Id();
  ASSERT_TRUE(scripting.RemoveSlot(slots.front()));

  scene->SyncObservers();
  ASSERT_EQ(observer.deactivated.size(), 1U);
  EXPECT_EQ(observer.deactivated.front().node_handle, node.GetHandle());
  EXPECT_EQ(observer.deactivated.front().slot_id, removed_id);
}

//! Who begins to observe reads from the scene which slots are active. It must
//! hear when one of them stops, also before the scene has reported it as
//! active.
NOLINT_TEST(
  SceneMutationObserverSyncTest, SlotRemovedBeforeTheFirstSyncIsReported)
{
  auto [scene, node] = BuildSceneWithScriptSlot();
  ASSERT_NE(scene, nullptr);
  auto scripting = node.GetScripting();
  ASSERT_TRUE(scripting.MarkSlotReady(
    scripting.Slots().front(), std::make_shared<const HashExecutable>(1001)));
  TestSceneObserver observer;
  ASSERT_TRUE(scene->RegisterObserver(oxygen::observer_ptr { &observer }));
  const auto removed_id = scripting.Slots().front().Id();

  ASSERT_TRUE(scripting.RemoveSlot(scripting.Slots().front()));
  scene->SyncObservers();

  EXPECT_TRUE(observer.activated.empty());
  ASSERT_EQ(observer.deactivated.size(), 1U);
  EXPECT_EQ(observer.deactivated.front().slot_id, removed_id);
}

//! Removing a slot moves the ones behind it up. Their events still name them.
NOLINT_TEST(SceneMutationObserverSyncTest, SlotBehindARemovedOneKeepsItsName)
{
  auto [scene, node] = BuildSceneWithScriptSlot();
  ASSERT_NE(scene, nullptr);
  auto scripting = node.GetScripting();
  ASSERT_TRUE(scripting.AddSlot(MakeScriptAsset()));
  for (const auto& slot : scripting.Slots()) {
    ASSERT_TRUE(scripting.MarkSlotReady(
      slot, std::make_shared<const HashExecutable>(1001)));
  }
  TestSceneObserver observer;
  scene->SyncObservers();
  ASSERT_TRUE(scene->RegisterObserver(oxygen::observer_ptr { &observer }));
  const auto first_id = scripting.Slots().front().Id();
  const auto second_id = scripting.Slots().back().Id();

  ASSERT_TRUE(scripting.RemoveSlot(scripting.Slots().front()));
  ASSERT_TRUE(scripting.MarkSlotReady(
    scripting.Slots().front(), std::make_shared<const HashExecutable>(2002)));
  scene->SyncObservers();

  ASSERT_EQ(observer.deactivated.size(), 1U);
  EXPECT_EQ(observer.deactivated.front().slot_id, first_id);
  ASSERT_EQ(observer.changed.size(), 1U);
  EXPECT_EQ(observer.changed.front().slot_id, second_id);
}

NOLINT_TEST(
  SceneMutationObserverSyncTest, LightObserverReceivesFutureMutationsOnly)
{
  auto scene = std::make_shared<Scene>("observer-sync-light-test");
  auto node = scene->CreateNode("light-node");
  ASSERT_TRUE(node.IsValid());
  ASSERT_TRUE(node.GetLight<DirectionalLight>().Attach());
  scene->SyncObservers();
  const auto counters_without_observer = scene->GetMutationDispatchCounters();
  // The scene-owned light resolver is already subscribed.
  EXPECT_EQ(counters_without_observer.sync_calls, 1U);
  EXPECT_EQ(counters_without_observer.drained_records, 1U);

  TestSceneObserver observer;
  ASSERT_TRUE(scene->RegisterObserver(
    oxygen::observer_ptr { &observer }, SceneMutationMask::kLightChanged));

  scene->SyncObservers();
  EXPECT_TRUE(observer.light_changed.empty());

  ASSERT_TRUE(
    node.GetLight<DirectionalLight>().Replace({ .intensity_lux = 42.0F }));
  scene->SyncObservers();
  ASSERT_EQ(observer.light_changed.size(), 1U);
  EXPECT_EQ(observer.light_changed.front(), node.GetHandle());
  EXPECT_TRUE(observer.activated.empty());
  EXPECT_TRUE(observer.changed.empty());
  EXPECT_TRUE(observer.deactivated.empty());
  EXPECT_TRUE(observer.camera_changed.empty());
}

NOLINT_TEST(
  SceneMutationObserverSyncTest, CameraObserverReceivesFutureMutationsOnly)
{
  auto scene = std::make_shared<Scene>("observer-sync-camera-test");
  auto node = scene->CreateNode("camera-node");
  ASSERT_TRUE(node.IsValid());
  ASSERT_TRUE(node.AttachCamera(std::make_unique<PerspectiveCamera>()));
  scene->SyncObservers();
  const auto counters_without_observer = scene->GetMutationDispatchCounters();
  // The scene-owned light resolver is already subscribed.
  EXPECT_EQ(counters_without_observer.sync_calls, 1U);
  EXPECT_EQ(counters_without_observer.drained_records, 1U);

  TestSceneObserver observer;
  ASSERT_TRUE(scene->RegisterObserver(
    oxygen::observer_ptr { &observer }, SceneMutationMask::kCameraChanged));

  scene->SyncObservers();
  EXPECT_TRUE(observer.camera_changed.empty());

  ASSERT_TRUE(node.ReplaceCamera(std::make_unique<PerspectiveCamera>()));
  scene->SyncObservers();
  ASSERT_EQ(observer.camera_changed.size(), 1U);
  EXPECT_EQ(observer.camera_changed.front(), node.GetHandle());
  EXPECT_TRUE(observer.activated.empty());
  EXPECT_TRUE(observer.changed.empty());
  EXPECT_TRUE(observer.deactivated.empty());
  EXPECT_TRUE(observer.light_changed.empty());
}

} // namespace
