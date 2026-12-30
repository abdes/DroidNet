//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include "ScriptApiTest.h"

#include <Oxygen/Base/Types/Geometry.h>
#include <Oxygen/Core/Types/Ray.h>
#include <Oxygen/Core/Types/ViewPort.h>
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

  //! What a click means in the scene. The picture is not at the corner of the
  //! window, and the script does not notice.
  NOLINT_TEST_F(SceneCameraBindingsTest, FindsThePlaceUnderTheMouse)
  {
    ShowPicture(ViewPort {
      .top_left_x = 10.0F,
      .top_left_y = 20.0F,
      .width = 200.0F,
      .height = 100.0F,
    });
    PlaceMouse({ .position = SubPixelPosition { .x = 110.0F, .y = 119.0F } });
    RunScript(R"lua(
function on_gameplay()
  local near = function(a, b) return vector.magnitude(a - b) < 0.05 end
  local camera = oxygen.scene:query("Lantern"):first():attach_perspective_camera({ fov_y = math.pi / 2 })
  assert(oxygen.input.mouse.position == vector.create(100, 99, 0))
  assert(oxygen.input.mouse.is_over_ui == false)

  local ray = camera:screen_point_to_ray(oxygen.input.mouse.position)
  local ground = ray:hit_plane(vector.create(0, 0, -2), vector.create(0, 0, 1))
  assert(near(ground, vector.create(0, -2.04, -2)))
  assert(near(camera:world_to_screen(ground), vector.create(100, 99, 2.04)))
  assert(ray:hit_plane(vector.create(0, 0, 2), vector.create(0, 0, 1)) == nil, "it goes down")

  local ahead = camera:screen_point_to_ray(vector.create(100, 50, 0))
  assert(near(ahead.direction, vector.create(0, -1, 0)))
  assert(near(ahead.origin, vector.create(0, -camera.near_plane, 0)))
  assert(ahead:hit_plane(vector.zero, vector.create(0, 0, 1)) == nil, "it runs beside it")
  assert(camera:world_to_screen(vector.create(0, 5, 0)) == nil, "it is behind")
  assert(camera:world_to_screen(vector.create(-9, -1, 0)).x > 200, "it is beside the picture")
end
)lua",
      RunIn::kGameplay);
  }

  //! The rays of an orthographic camera all go the same way.
  NOLINT_TEST_F(SceneCameraBindingsTest, SeesAPlanWithParallelRays)
  {
    ShowPicture(ViewPort { .width = 200.0F, .height = 100.0F });
    RunScript(R"lua(
function on_gameplay()
  local near = function(a, b) return vector.magnitude(a - b) < 0.001 end
  local camera = oxygen.scene:query("Lantern"):first():attach_orthographic_camera({
    left = -4, right = 4, bottom = -2, top = 2, near_plane = 1, far_plane = 10, aspect_mode = "fixed" })
  local ray = camera:screen_point_to_ray(vector.create(200, 0, 0))
  assert(near(ray.origin, vector.create(-4, -1, 2)))
  assert(near(ray.direction, vector.create(0, -1, 0)))
  assert(near(camera:world_to_screen(vector.create(-4, -5, 2)), vector.create(200, 0, 5)))
end
)lua",
      RunIn::kGameplay);
  }

  NOLINT_TEST_F(SceneCameraBindingsTest, HasNoPlaceOutsideThePicture)
  {
    ShowPicture(ViewPort {
      .top_left_x = 10.0F,
      .top_left_y = 20.0F,
      .width = 200.0F,
      .height = 100.0F,
    });
    PlaceMouse({ .position = SubPixelPosition { .x = 5.0F, .y = 50.0F } });
    RunScript(R"lua(
function on_gameplay()
  assert(oxygen.input.mouse.position == nil)
end
)lua",
      RunIn::kGameplay);
  }

  //! A chair in the hand goes on following the mouse behind a panel.
  NOLINT_TEST_F(SceneCameraBindingsTest, FollowsTheMouseOverAUi)
  {
    ShowPicture(ViewPort { .width = 200.0F, .height = 100.0F });
    PlaceMouse({
      .position = SubPixelPosition { .x = 30.0F, .y = 40.0F },
      .is_over_ui = true,
      .ray = Ray { .origin = { 1.0F, 2.0F, 3.0F } },
    });
    RunScript(R"lua(
function on_gameplay()
  assert(oxygen.input.mouse.position == vector.create(30, 40, 0))
  assert(oxygen.input.mouse.is_over_ui == true)
  assert(oxygen.input.mouse.ray.origin == vector.create(1, 2, 3))
end
)lua",
      RunIn::kGameplay);
  }

  NOLINT_TEST_F(SceneCameraBindingsTest, AnswersNilWithoutAPicture)
  {
    RunScript(R"lua(
function on_gameplay()
  local camera = oxygen.scene:query("Lantern"):first():attach_perspective_camera()
  assert(oxygen.input.mouse.position == nil and oxygen.input.mouse.ray == nil)
  assert(camera:screen_point_to_ray(vector.zero) == nil)
  assert(camera:world_to_screen(vector.create(0, -1, 0)) == nil)
end
)lua",
      RunIn::kGameplay);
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
