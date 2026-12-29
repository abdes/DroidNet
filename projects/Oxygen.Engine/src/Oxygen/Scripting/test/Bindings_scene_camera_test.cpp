//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include "ScriptApiTest.h"

#include <Oxygen/Testing/GTest.h>

namespace oxygen::scripting::test {

namespace {

  class SceneCameraBindingsTest : public ScriptApiTest { };

  NOLINT_TEST_F(SceneCameraBindingsTest, GivesANodeACamera)
  {
    RunScript(R"lua(
function on_scene_mutation()
  local node = oxygen.scene:create("Eye")
  assert(node.camera == nil)

  local camera = node:attach_perspective_camera({ fov_y = 0.5, exposure = { iso = 400 } })
  assert(camera == node.camera and camera.kind == "perspective")
  assert(tostring(node) == "SceneNode(Eye)" and tostring(camera) == "Camera(Eye)")
  assert(camera.fov_y == 0.5 and camera.near_plane > 0, "what is not named has its usual value")
  assert(camera.exposure.iso == 400 and camera.exposure.aperture_f > 0)
  assert(camera.aspect_mode == "auto" and camera.viewport == nil)
  assert(camera.left == nil, "only an orthographic one has it")

  local second, why = node:attach_orthographic_camera()
  assert(second == nil and why == "NOT IMPLEMENTED YET #282")
  assert(node:detach_camera() and node.camera == nil and not node:detach_camera())

  camera = node:attach_orthographic_camera({ left = -4, right = 4 })
  assert(camera.kind == "orthographic" and camera.left == -4 and camera.fov_y == nil)
end
)lua",
      RunIn::kSceneMutation);
  }

  //! A setting is a field. `set` changes several together, and all of them or
  //! none.
  NOLINT_TEST_F(SceneCameraBindingsTest, ChangesSettings)
  {
    RunScript(R"lua(
function on_gameplay()
  local camera = oxygen.scene:query("Lantern"):first():attach_perspective_camera()
  camera.fov_y = 0.75
  camera.aspect_mode = "fixed"
  camera.aspect_ratio = 2
  camera.exposure = { iso = 800 }
  assert(camera.fov_y == 0.75 and camera.aspect_mode == "fixed" and camera.aspect_ratio == 2)
  assert(camera.exposure.iso == 800 and camera.exposure.shutter_rate > 0)

  camera.viewport = { top_left_x = 10, width = 320, height = 200 }
  assert(camera.viewport.width == 320 and camera.viewport.top_left_y == 0)
  camera.viewport = nil
  assert(camera.viewport == nil, "the whole picture again")

  assert(camera:set({ near_plane = 2000, far_plane = 5000 }))
  refuses("'far_plane' is refused: The far plane must be beyond the near plane",
    function() camera:set({ fov_y = 1, far_plane = 1 }) end)
  assert(camera.near_plane == 2000 and camera.far_plane == 5000 and camera.fov_y == 0.75)
end
)lua",
      RunIn::kGameplay);
  }

  NOLINT_TEST_F(SceneCameraBindingsTest, RefusesMistakes)
  {
    RunScript(R"lua(
function on_scene_mutation()
  local node = oxygen.scene:create("Eye")
  local camera = node:attach_perspective_camera()
  refuses("Camera.fov_y: must be a number", function() camera.fov_y = "wide" end)
  refuses("'aspect_mode'", function() camera:set({ aspect_mode = "invalid" }) end)
  refuses("Did you mean 'fov_y'?", function() camera:set({ fov_x = 1 }) end)
  refuses("'left'", function() camera.left = 1 end)
  refuses("'min_depth' is not a setting", function() camera.viewport = { min_depth = 0 } end)
  refuses("'camera_get_fov_y_radians' is not a member of it",
    function() node:camera_get_fov_y_radians() end)
end
)lua",
      RunIn::kSceneMutation);
  }

  //! Nobody has to ask before each line whether the camera is still there.
  NOLINT_TEST_F(SceneCameraBindingsTest, GoesOnWhenTheCameraIsGone)
  {
    RunScript(R"lua(
function on_scene_mutation()
  local node = oxygen.scene:create("Eye")
  local camera = node:attach_perspective_camera()
  assert(oxygen.scene:set_active_camera(node))
  assert(oxygen.scene.active_camera.camera == camera)

  assert(node:detach_camera())
  camera.fov_y = 1
  assert(camera.fov_y == nil and camera.kind == nil and camera:set({ fov_y = 1 }) == false)

  assert(oxygen.scene:destroy(node))
  camera.fov_y = 1
  assert(camera.kind == nil and node.camera == nil)
end
)lua",
      RunIn::kSceneMutation);
  }

} // namespace

} // namespace oxygen::scripting::test
