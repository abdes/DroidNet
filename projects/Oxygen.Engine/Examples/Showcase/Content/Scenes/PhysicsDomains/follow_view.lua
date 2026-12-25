-- Turns the node that carries a camera. The node hangs on what the camera
-- follows, and the camera hangs behind it, so turning the node takes the camera
-- around. Its keys are those of the context that is active while following.
--
-- This shows what a game has to write today, and is no example to follow. The
-- engine is to take it over: design/proposals/player-character.

local script = oxygen.script {
  params = {
    camera = oxygen.param.node { description = "The camera behind this node" },
    look = oxygen.param.asset { kind = "input_action",
      description = "Action that looks around" },
    zoom = oxygen.param.asset { kind = "input_action",
      description = "Action that comes closer, or goes away" },
    turns = oxygen.param.bool { default = true,
      description = "Goes around on its own. Otherwise what it hangs on turns" },
    distance = oxygen.param.float { default = 7.0,
      description = "Distance at the start, in metres" },
  },
}

local input = oxygen.input
local oxygen_math = oxygen.math
local quat_from_euler_xyz = oxygen_math.quat_from_euler_xyz
local vec3 = oxygen_math.vec3

local SENSITIVITY = 0.004
local LOWEST, HIGHEST = 0.05, 1.3
local NEAREST, FARTHEST = 2.0, 20.0

local yaw = 0.0
local pitch = 0.35
local distance = 0.0

-- In every frame, since the shell of the examples moves the active camera too: when
-- a camera becomes the active one, and with a mouse button that was held before.
local function place(self)
  self.node:set_local_rotation(oxygen_math.quat_mul(
    quat_from_euler_xyz(0.0, 0.0, yaw), quat_from_euler_xyz(pitch, 0.0, 0.0)))
  self.params.camera:set_local_position(vec3(0.0, distance, 0.0))
  self.params.camera:set_local_rotation(quat_from_euler_xyz(0.0, 0.0, 0.0))
end

function script.on_start(self)
  distance = self.params.distance
  place(self)
end

function script.on_gameplay(self, _dt)
  local look = input.value(self.params.look)
  local zoom = input.value(self.params.zoom)
  if look ~= nil then
    if self.params.turns then
      yaw = yaw - look.x * SENSITIVITY
    end
    pitch = math.clamp(pitch + look.y * SENSITIVITY, LOWEST, HIGHEST)
  end
  if zoom ~= nil then
    distance = math.clamp(distance - zoom, NEAREST, FARTHEST)
  end
  place(self)
end

return script
