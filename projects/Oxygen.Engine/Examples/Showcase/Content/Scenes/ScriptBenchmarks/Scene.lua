local script = oxygen.script {
  params = {
    count = oxygen.param.float { default = 1, description = "Only to be read and set" },
  },
  state = { count = oxygen.param.float { description = "Only to be read and set" } },
  hears = { ping = { count = oxygen.param.float {} } },
  says = { pong = { count = oxygen.param.float {} } },
}

local benchmarks = {}
local lamp, dark, light, other, search, camera, box, paint, everything
local place, turn, step, one, still
local me, own

-- Adds `run(count)`, which does something `count` times. With `per_frame`, only so many
-- calls are made in each frame, because the frame has to clear away what they leave.
local function bench(name, run, per_frame)
  table.insert(benchmarks, { name = name, run = run, per_frame = per_frame })
end

function script.on_ping(_self, _ping) end

function script.on_start(self)
  me, own = self.script, self
  lamp = oxygen.scene:query("Lamp"):first()
  dark = oxygen.scene:query("Dark"):first()
  light = lamp.light
  camera = lamp:attach_perspective_camera()
  search = oxygen.scene:query("Dark")
  box = dark
  box.geometry = "cube"
  paint = oxygen.assets.create_debug_material()
  everything = box:surfaces()
  other = oxygen.scene:query("Lamp"):first()
  place = vector.create(1, 2, 3)
  turn = oxygen.math.quat_from_euler_xyz(0, 0, 0.1)
  step = vector.create(0, 0, 0)
  one = vector.create(1, 1, 1)
  still = oxygen.math.quat_from_euler_xyz(0, 0, 0)
  _G.benchmarks = _G.benchmarks or {}
  _G.benchmarks.Scene = benchmarks
end

-- The scene, nodes, lights and cameras so far. The rest follows as it is migrated.

bench("Scene.active_camera", function(count)
  for _ = 1, count do
    local _ = oxygen.scene.active_camera
  end
end)
bench("Scene:query(p):first()", function(count)
  for _ = 1, count do
    local _ = oxygen.scene:query("Dark"):first()
  end
end)
bench("SceneQuery:first()", function(count)
  for _ = 1, count do
    local _ = search:first()
  end
end)
bench("SceneQuery:count()", function(count)
  for _ = 1, count do
    local _ = search:count()
  end
end)
bench("SceneNode:is_alive()", function(count)
  for _ = 1, count do
    lamp:is_alive()
  end
end)
bench("SceneNode == SceneNode", function(count)
  for _ = 1, count do
    local _ = lamp == other
  end
end)
bench("SceneNode.name", function(count)
  for _ = 1, count do
    local _ = lamp.name
  end
end)
bench("SceneNode.parent", function(count)
  for _ = 1, count do
    local _ = lamp.parent
  end
end)
bench("SceneNode.local_position", function(count)
  for _ = 1, count do
    local _ = dark.local_position
  end
end)
bench("SceneNode.local_position = v", function(count)
  for _ = 1, count do
    dark.local_position = place
  end
end)
bench("SceneNode.local_rotation", function(count)
  for _ = 1, count do
    local _ = dark.local_rotation
  end
end)
bench("SceneNode.local_rotation = q", function(count)
  for _ = 1, count do
    dark.local_rotation = turn
  end
end)
bench("SceneNode.world_position", function(count)
  for _ = 1, count do
    local _ = dark.world_position
  end
end)
bench("SceneNode.local_scale", function(count)
  for _ = 1, count do
    local _ = dark.local_scale
  end
end)
bench("SceneNode.local_scale = v", function(count)
  for _ = 1, count do
    dark.local_scale = one
  end
end)
bench("SceneNode.world_rotation", function(count)
  for _ = 1, count do
    local _ = dark.world_rotation
  end
end)
bench("SceneNode.world_scale", function(count)
  for _ = 1, count do
    local _ = dark.world_scale
  end
end)
bench("SceneNode:set_local_transform(v, q, v)", function(count)
  for _ = 1, count do
    dark:set_local_transform(place, turn, one)
  end
end)
bench("SceneNode:teleport(v)", function(count)
  for _ = 1, count do
    dark:teleport(place)
  end
end)
bench("SceneNode:translate(v)", function(count)
  for _ = 1, count do
    dark:translate(step)
  end
end)
bench("SceneNode:translate(v, false)", function(count)
  for _ = 1, count do
    dark:translate(step, false)
  end
end)
bench("SceneNode:rotate(q)", function(count)
  for _ = 1, count do
    dark:rotate(still)
  end
end)
bench("SceneNode:scale_by(v)", function(count)
  for _ = 1, count do
    dark:scale_by(one)
  end
end)
bench("SceneNode:look_at(v)", function(count)
  for _ = 1, count do
    dark:look_at(place)
  end
end)
bench("SceneNode.geometry", function(count)
  for _ = 1, count do
    local _ = box.geometry
  end
end)
bench("SceneNode.geometry = form", function(count)
  for _ = 1, count do
    box.geometry = "cube"
  end
end)
bench("SceneNode.visible", function(count)
  for _ = 1, count do
    local _ = box.visible
  end
end)
bench("SceneNode.visible = b", function(count)
  for _ = 1, count do
    box.visible = true
  end
end)
bench("SceneNode.world_bounds", function(count)
  for _ = 1, count do
    local _ = box.world_bounds
  end
end)
bench("SceneNode:surfaces()", function(count)
  for _ = 1, count do
    local _ = box:surfaces()
  end
end)
bench("SurfaceSelection:all()", function(count)
  for _ = 1, count do
    local _ = everything:all()
  end
end)
bench("SurfaceSelection.material = m", function(count)
  for _ = 1, count do
    everything.material = paint
  end
end)
bench("SurfaceSelection.glow = v", function(count)
  for i = 1, count do
    everything.glow = one * (i % 2)
  end
end)
bench("SceneNode.outline = v", function(count)
  for i = 1, count do
    box.outline = if i % 2 == 0 then one else nil
  end
end)
bench("SceneNode:scripts()", function(count)
  for _ = 1, count do
    local _ = me.node:scripts()
  end
end)
bench("NodeScript.enabled", function(count)
  for _ = 1, count do
    local _ = me.enabled
  end
end)
bench("NodeScript.enabled = b", function(count)
  for _ = 1, count do
    me.enabled = true
  end
end)
bench("NodeScript.params.n", function(count)
  for _ = 1, count do
    local _ = me.params.count
  end
end)
bench("NodeScript.params.n = n", function(count)
  for i = 1, count do
    me.params.count = i
  end
end)
bench("add_script(), remove()", function(count)
  for _ = 1, count do
    dark:add_script(me.asset, { enabled = false }):remove()
  end
end)
bench("SceneNode.camera", function(count)
  for _ = 1, count do
    local _ = lamp.camera
  end
end)
bench("Camera.fov_y", function(count)
  for _ = 1, count do
    local _ = camera.fov_y
  end
end)
bench("Camera.fov_y = n", function(count)
  for _ = 1, count do
    camera.fov_y = 0.8
  end
end)
bench("Camera:screen_point_to_ray(v)", function(count)
  for _ = 1, count do
    local _ = camera:screen_point_to_ray(place)
  end
end)
bench("Camera:world_to_screen(v)", function(count)
  for _ = 1, count do
    local _ = camera:world_to_screen(place)
  end
end)
bench("Ray:hit_plane(v, v)", function(count)
  local ray = camera:screen_point_to_ray(place)
  assert(ray, "there is a picture")
  for _ = 1, count do
    local _ = ray:hit_plane(place, one)
  end
end)
bench("Camera:set({ two })", function(count)
  for _ = 1, count do
    camera:set({ near_plane = 0.5, far_plane = 500 })
  end
end)
bench("SceneNode.light", function(count)
  for _ = 1, count do
    local _ = lamp.light
  end
end)
bench("Light.kind", function(count)
  for _ = 1, count do
    local _ = light.kind
  end
end)
bench("Light.range", function(count)
  for _ = 1, count do
    local _ = light.range
  end
end)
bench("Light.shadow", function(count)
  for _ = 1, count do
    local _ = light.shadow
  end
end)
bench("Light.range = n", function(count)
  for _ = 1, count do
    light.range = 6
  end
end)
bench("Light.shadow = { one }", function(count)
  for _ = 1, count do
    light.shadow = { bias = 0.5 }
  end
end)
bench("Light:set({ two })", function(count)
  for _ = 1, count do
    light:set({ range = 6, luminous_flux_lm = 900 })
  end
end)
bench("Light:set({ six })", function(count)
  for _ = 1, count do
    light:set({
      affects_world = true,
      casts_shadows = true,
      range = 6,
      luminous_flux_lm = 900,
      inner_cone_angle_radians = 0.4,
      outer_cone_angle_radians = 0.6,
    })
  end
end)
bench("Light == Light", function(count)
  local same = lamp.light
  for _ = 1, count do
    local _ = light == same
  end
end)
bench("attach_point_light(), detach_light()", function(count)
  for _ = 1, count do
    dark:attach_point_light()
    dark:detach_light()
  end
end)
bench("SceneNode.state.n", function(count)
  local node = me.node
  for _ = 1, count do
    local _ = node.state.count
  end
end)
bench("self.state.n", function(count)
  for _ = 1, count do
    local _ = own.state.count
  end
end)
bench("self.state.n = n", function(count)
  for index = 1, count do
    own.state.count = index
  end
end)
bench("SceneNode:nearest_with(state)", function(count)
  local node = me.node
  for _ = 1, count do
    node:nearest_with("count")
  end
end)
bench("SceneNode:tell(message, values), heard", function(count)
  local node = me.node
  for _ = 1, count do
    node:tell("ping", { count = 1 })
  end
end, 2000)
bench("self:say(message, values)", function(count)
  for _ = 1, count do
    own:say("pong", { count = 1 })
  end
end, 2000)

return script
