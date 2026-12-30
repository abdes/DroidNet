//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <memory>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/OxCo/Run.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scripting/Module/ScriptingModule.h>
#include <Oxygen/Scripting/test/ScriptApiTest.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::scripting::test {

class SceneNodeBindingsTest : public ScriptApiTest { };

//! The place of a node is written and read as a property. What a method moves
//! can be read back at once.
NOLINT_TEST_F(SceneNodeBindingsTest, IsPlacedSeenFromItsParent)
{
  RunScript(R"lua(
function on_gameplay()
  local vec3, omath = vector.create, oxygen.math
  local crate = oxygen.scene:query("Lantern"):first()
  local quarter = omath.quat_from_euler_xyz(0, 0, math.rad(90))
  crate.name = "Crate"
  crate.local_position = vec3(1, 2, 3)
  crate.local_rotation = quarter
  crate.local_scale = vec3(2, 2, 2)
  assert(crate.name == "Crate" and crate.local_position == vec3(1, 2, 3))
  assert(crate.local_rotation == quarter and crate.local_scale == vec3(2, 2, 2))

  -- Along its own axes, or along those of its parent.
  assert(crate:translate(vec3(1, 0, 0)))
  assert(omath.near_equal(crate.local_position, vec3(1, 3, 3)))
  assert(crate:translate(vec3(1, 0, 0), false))
  assert(omath.near_equal(crate.local_position, vec3(2, 3, 3)))

  assert(crate:scale_by(vec3(1, 2, 3)) and crate.local_scale == vec3(2, 4, 6))
  assert(crate:rotate(quarter))
  assert(omath.near_equal(crate.local_rotation * vec3(1, 0, 0), vec3(-1, 0, 0)))
  assert(crate:set_local_transform(vec3(0, 0, 1), quarter, vector.one))
  assert(crate.local_position == vec3(0, 0, 1) and crate.local_scale == vector.one)
end
)lua",
    RunIn::kGameplay);
}

//! A crate that is taken off the ship stays where it is, also when nobody has
//! it any more.
NOLINT_TEST_F(SceneNodeBindingsTest, HangsElsewhere)
{
  RunScript(R"lua(
function on_scene_mutation()
  local vec3 = vector.create
  local function create(...) return oxygen.scene:create(...) end
  local ship, crate = create("Ship"), create("Crate")
  ship.local_position = vec3(10, 0, 0)
  crate.local_position = vec3(12, 0, 0)

  assert(crate:set_parent(ship))
  assert(crate.parent == ship and crate.local_position == vec3(2, 0, 0))
  assert(crate:set_parent(nil))
  assert(crate.parent == nil and crate.local_position == vec3(12, 0, 0))
  assert(crate:set_parent(ship, false) and crate.local_position == vec3(12, 0, 0))
  assert(crate:set_parent(nil, false) and crate.local_position == vec3(12, 0, 0))

  assert(crate:set_parent(ship))
  local is_done, why = ship:set_parent(crate)
  assert(is_done == false and why == "NOT IMPLEMENTED YET #282")
  assert(ship.parent == nil and crate.parent == ship)
  assert(select("#", crate:set_parent(nil)) == 1, "no reason when it is done")

  refuses("SceneNode: 'parent' can only be read", function() crate.parent = ship end)
  refuses("SceneNode:set_parent: 'parent' must be given: a SceneNode, or nil",
    function() crate:set_parent() end)
end
)lua",
    RunIn::kSceneMutation);
}

//! A ship takes along all that hangs on it, but not what was taken off before.
NOLINT_TEST_F(SceneNodeBindingsTest, DestroysANodeWithAllBelowIt)
{
  RunScript(R"lua(
function on_scene_mutation()
  local function create(...) return oxygen.scene:create(...) end
  local ship = create("Ship")
  local crate, barrel = create("Crate", { parent = ship }), create("Barrel", { parent = ship })
  local label = create("Label", { parent = crate })

  assert(barrel:set_parent(nil))
  assert(oxygen.scene:destroy(ship))
  assert(not ship:is_alive() and not crate:is_alive() and not label:is_alive())
  assert(barrel:is_alive())
  assert(oxygen.scene:destroy(ship) == false and oxygen.scene:destroy(crate) == false)
end
)lua",
    RunIn::kSceneMutation);
}

//! That something is gone happens in a correct game, so no script stops for it.
//! What is gone has nothing any more, and nothing changes it.
NOLINT_TEST_F(SceneNodeBindingsTest, GoesOnWhenANodeIsGone)
{
  RunScript(R"lua(
function on_scene_mutation()
  local function create(...) return oxygen.scene:create(...) end
  local ship, crate, barrel = create("Ship"), create("Crate"), create("Barrel")
  assert(type(crate.runtime_id.scene_id) == "number" and type(crate.runtime_id.node_index) == "number")
  assert(crate:is_alive() and oxygen.scene:destroy(crate) and oxygen.scene:destroy(barrel))
  assert(not crate:is_alive())

  crate.local_position = vector.one
  crate.name = "Box"
  assert(crate.name == nil and crate.parent == nil)
  assert(crate.local_position == nil and crate.world_position == nil)
  assert(crate:translate(vector.one) == false)

  assert(oxygen.scene:destroy(crate) == false)
  local is_done, why = crate:set_parent(nil)
  assert(is_done == false and why == "NOT IMPLEMENTED YET #282")
  is_done, why = ship:set_parent(crate)
  assert(is_done == false and why == "NOT IMPLEMENTED YET #282" and ship.parent == nil)

  assert(crate.runtime_id == nil)
  assert(crate ~= barrel and tostring(crate) == "SceneNode, gone")

  -- A mistake is one, whether the node is there or not.
  refuses("must be a vector", function() crate.local_position = 5 end)
end
)lua",
    RunIn::kSceneMutation);
}

//! A mistake says what is wrong, and changes nothing.
NOLINT_TEST_F(SceneNodeBindingsTest, RefusesMistakes)
{
  RunScript(R"lua(
function on_scene_mutation()
  local crate = oxygen.scene:create("Crate")
  local function set(name, value)
    return function() crate[name] = value end
  end
  refuses("SceneNode.local_position: must be a vector, and not number", set("local_position", 5))
  refuses("SceneNode.local_position: must be finite", set("local_position", vector.create(0 / 0, 0, 0)))
  refuses("SceneNode.local_rotation: must be a Quat, and not vector", set("local_rotation", vector.one))
  refuses("SceneNode.name: must be a string, and not nil", set("name", nil))
  refuses("SceneNode: 'world_position' can only be read", set("world_position", vector.one))
  refuses("SceneNode: 'local_positon' is not a member of it. Did you mean 'local_position'?",
    set("local_positon", vector.one))
  refuses("SceneNode: 'get_name' is not a member of it", function() crate:get_name() end)
  refuses("SceneNode: 'name' is a property, and cannot be called", function() crate:name() end)
  refuses("SceneNode: '__index' is not a member of it", function() crate:__index() end)
  refuses("SceneNode:set_parent: 'parent' must be a SceneNode, and not string",
    function() crate:set_parent("Ship") end)
  refuses("SceneNode:translate: 'local_space' must be true or false",
    function() crate:translate(vector.one, "local") end)
  assert(crate.local_position == vector.zero and crate.parent == nil)
end
)lua",
    RunIn::kSceneMutation);
}

//! A node can be moved in gameplay, but the tree changes only in the scene
//! mutations of the tick and of the frame.
NOLINT_TEST_F(SceneNodeBindingsTest, ChangesTheTreeOnlyInSceneMutation)
{
  RunScript(R"lua(
function on_gameplay()
  local lantern = oxygen.scene:query("Lantern"):first()
  lantern.local_position = vector.one
  refuses("SceneNode:set_parent: not allowed in gameplay, only in "
    .. "fixed_scene_mutation, scene_mutation",
    function() lantern:set_parent(nil) end)
  refuses("Scene:destroy: not allowed in gameplay, only in "
    .. "fixed_scene_mutation, scene_mutation",
    function() oxygen.scene:destroy(lantern) end)
  assert(lantern:is_alive())
end
)lua",
    RunIn::kGameplay);
  RunScript(R"lua(
function on_frame_start()
  local lantern = oxygen.scene:query("Lantern"):first()
  assert(lantern.name == "Lantern" and lantern.local_position == vector.zero)
  refuses("SceneNode.local_position: not allowed in frame_start",
    function() lantern.local_position = vector.one end)
end
)lua",
    RunIn::kFrameStart);
}

//! A script keeps what it knows about a node in a table, whoever has given it
//! the node.
NOLINT_TEST_F(SceneNodeBindingsTest, NodesAreKeysOfTables)
{
  RunScript(R"lua(
function on_scene_mutation()
  local scene = oxygen.scene
  local crate = scene:create("Crate")
  local lid = scene:create("Lid", { parent = crate })
  crate:attach_point_light()
  crate:attach_perspective_camera()
  local known = { [crate] = "crate", [crate.light] = "light", [crate.camera] = "camera" }
  assert(known[scene:query("Crate"):first()] == "crate")
  assert(known[lid.parent] == "crate")
  assert(known[lid] == nil, "it is another node")
  assert(known[lid.parent.light] == "light" and known[lid.parent.camera] == "camera")
  assert(rawequal(crate, lid.parent))
end
)lua",
    RunIn::kSceneMutation);
}

//! A new node can take the place of one that is gone, and is another one.
NOLINT_TEST_F(SceneNodeBindingsTest, NodeThatIsGoneIsNoKeyOfAnother)
{
  RunScript(R"lua(
function on_scene_mutation()
  local old = oxygen.scene:create("Crate")
  local known = { [old] = "old" }
  assert(oxygen.scene:destroy(old))
  for index = 1, 10 do
    local crate = oxygen.scene:create("Crate" .. index)
    assert(crate:is_alive() and known[crate] == nil and crate ~= old)
  end
  assert(known[old] == "old", "a script can still clean up")
  known[old] = nil
  assert(next(known) == nil)
end
)lua",
    RunIn::kSceneMutation);
}

#ifdef NDEBUG
//! A script can keep a node for longer than its scene is shown. A release goes
//! on; a debug build of the engine ends, as for any other mistake.
NOLINT_TEST_F(SceneNodeBindingsTest, NodeOfAnotherSceneIsRefused)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));
  const auto loaded = module.ExecuteScript(ScriptExecutionRequest {
    .source_text = ScriptSourceText { R"lua(
function on_scene_mutation()
  local crate = oxygen.scene:query("Crate"):first()
  if kept == nil then
    kept = crate
    question = oxygen.scene:query("**"):scope(crate)
    return
  end
  assert(kept ~= crate)
  assert(oxygen.scene:destroy(kept) == false)
  assert(oxygen.scene:create("Lid", { parent = kept }) == nil)
  assert(kept:set_parent(nil) == false and crate:set_parent(kept) == false)
  assert(oxygen.scene:set_active_camera(kept) == false)
  assert(question:count() == 0 and question:first() == nil)
  assert(crate:is_alive() and crate.parent == nil)
  done = true
end
)lua" },
    .chunk_name = ScriptChunkName { "another_scene" },
  });
  ASSERT_TRUE(loaded.ok) << loaded.message;

  const auto first = std::make_shared<scene::Scene>("first");
  const auto second = std::make_shared<scene::Scene>("second");
  for (const auto& scene : { first, second }) {
    ASSERT_TRUE(scene->CreateNode("Crate").IsAlive());
    auto context = engine::FrameContext {};
    context.SetScene(observer_ptr { scene.get() });
    auto loop = co::testing::TestEventLoop {};
    co::Run(loop, module.OnSceneMutation(observer_ptr { &context }));
    ASSERT_FALSE(context.HasErrors()) << context.GetErrors().front().message;
  }

  EXPECT_EQ(first->GetRootNodes().size(), 1U) << "the other scene is unharmed";
  const auto done = module.ExecuteScript(ScriptExecutionRequest {
    .source_text = ScriptSourceText { "assert(done)" },
    .chunk_name = ScriptChunkName { "another_scene_done" },
  });
  EXPECT_TRUE(done.ok) << done.message;
}
#endif

//! A new scene can have the number of one that is over. What a script has kept
//! never becomes a node of it.
NOLINT_TEST_F(SceneNodeBindingsTest, NodeOfASceneThatIsOverIsNoneOfTheNext)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));
  const auto loaded = module.ExecuteScript(ScriptExecutionRequest {
    .source_text = ScriptSourceText { R"lua(
kept = {}
function on_scene_mutation()
  local crate = oxygen.scene:query("Crate"):first()
  assert(crate:is_alive() and kept[crate] == nil)
  for old in kept do
    assert(not old:is_alive() and old ~= crate)
  end
  kept[crate] = true
end
)lua" },
    .chunk_name = ScriptChunkName { "scenes" },
  });
  ASSERT_TRUE(loaded.ok) << loaded.message;

  // More than there are numbers for scenes.
  for (auto count = std::uint32_t { 1 }; count <= 300; ++count) {
    const auto scene = std::make_shared<scene::Scene>("harbour");
    ASSERT_TRUE(scene->CreateNode("Crate").IsAlive());
    auto context = engine::FrameContext {};
    context.SetFrameSequenceNumber(frame::SequenceNumber { count }, Tag::Get());
    context.SetScene(observer_ptr { scene.get() });
    auto loop = co::testing::TestEventLoop {};
    co::Run(loop, module.OnSceneMutation(observer_ptr { &context }));
    ASSERT_FALSE(context.HasErrors())
      << count << ": " << context.GetErrors().front().message;
  }
}

} // namespace oxygen::scripting::test
