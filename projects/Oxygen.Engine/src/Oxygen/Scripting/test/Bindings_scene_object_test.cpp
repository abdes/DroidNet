//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include "ScriptApiTest.h"

#include <Oxygen/Testing/GTest.h>

namespace oxygen::scripting::test {

namespace {

  class SceneObjectTest : public ScriptApiTest { };

  //! The scene is a thing like a node: it has functions and fields, and a wrong
  //! name or a point instead of a colon stops the script.
  NOLINT_TEST_F(SceneObjectTest, IsAnObject)
  {
    RunScript(R"lua(
function on_scene_mutation()
  local scene = oxygen.scene
  assert(scene == oxygen.scene and tostring(scene) == "Scene")
  assert(#scene.environment:systems() == 0)

  refuses("Scene:destroy: needs a colon: write ':destroy(...)' and not '.destroy(...)'",
    function() scene.destroy(scene:create("Crate")) end)
  refuses("'find_one' is not a member of it", function() scene.find_one("Crate") end)
  refuses("'active_camera' can only be read", function() scene.active_camera = nil end)
  refuses("'name' must be", function() scene:create(vector.one) end)
end
)lua",
      RunIn::kSceneMutation);
  }

  NOLINT_TEST_F(SceneObjectTest, CreatesNodes)
  {
    RunScript(R"lua(
function on_scene_mutation()
  local scene = oxygen.scene
  local ship = scene:create("Ship")
  local crate = scene:create("Crate", { parent = ship })
  assert(ship.parent == nil and crate.parent == ship and crate.name == "Crate")

  assert(scene:destroy(ship))
  assert(scene:create("Barrel", { parent = ship }) == nil, "below a ship that is gone")
end
)lua",
      RunIn::kSceneMutation);
  }

  NOLINT_TEST_F(SceneObjectTest, ChangesTheTreeOnlyInSceneMutation)
  {
    RunScript(R"lua(
function on_gameplay()
  refuses("Scene:create: not allowed in gameplay, only in "
    .. "fixed_scene_mutation, scene_mutation",
    function() oxygen.scene:create("Crate") end)
  assert(oxygen.scene:query("**"):count() == 1, "it can be asked")
end
)lua",
      RunIn::kGameplay);
  }

  //! A node without a camera shows nothing, so the scene refuses it.
  NOLINT_TEST_F(SceneObjectTest, RefusesACameraThatIsNone)
  {
    RunScript(R"lua(
function on_scene_mutation()
  local scene = oxygen.scene
  assert(scene.active_camera == nil)
  local is_done, why = scene:set_active_camera(scene:create("Crate"))
  assert(is_done == false and why == "NOT IMPLEMENTED YET #282")

  local eye = scene:create("Eye")
  assert(eye:attach_perspective_camera({}))
  assert(scene:set_active_camera(eye) and scene.active_camera == eye)
end
)lua",
      RunIn::kSceneMutation);
  }

  //! A query is a question: it can be kept, and looks again each time.
  NOLINT_TEST_F(SceneObjectTest, FindsNodesByTheirPath)
  {
    RunScript(R"lua(
function on_scene_mutation()
  local scene = oxygen.scene
  local crates = scene:query("**/Crate")
  assert(crates:first() == nil and not crates:any())
  assert(crates:count() == 0 and #crates:all() == 0)

  local quay, ship = scene:create("Quay"), scene:create("Ship")
  local one, two = scene:create("Crate", { parent = quay }), scene:create("Crate", { parent = ship })
  assert(crates:any() and crates:count() == 2)
  local all = crates:all()
  assert(#all == 2 and all[1] ~= all[2] and crates:first() == all[1])
  assert(scene:query("Quay/Crate"):first() == one)
  assert(scene:query("Ship/Crate"):first() == two)
  assert(scene:query("*"):count() == 3, "the roots, with the lantern")

  -- A scope makes another query, and leaves the first as it was.
  local on_ship = crates:scope(ship)
  assert(on_ship:first() == two and on_ship:count() == 1)
  assert(on_ship:scope(quay):count() == 2 and crates:count() == 2)
  assert(crates:scope(nil):count() == 0, "no place, and not the whole scene")

  refuses("SceneQuery:scope: 'node' must be given: a SceneNode, or nil",
    function() crates:scope() end)
  for _, ask in { "first", "all", "count", "any" } do
    refuses("SceneQuery:" .. ask .. ": 'Crate\\' is no pattern", function()
      local query = scene:query("Crate\\")
      query[ask](query)
    end)
  end
end
)lua",
      RunIn::kSceneMutation);
  }

} // namespace

} // namespace oxygen::scripting::test
