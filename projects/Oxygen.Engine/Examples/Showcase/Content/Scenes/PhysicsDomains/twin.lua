-- One of two scripts on the same node: one turns it, the other one lifts it.

local script = oxygen.script {
  params = {
    turns = oxygen.param.bool { default = true,
      description = "Turns the node. Otherwise moves it up and down" },
  },
}

local quat_from_euler_xyz = oxygen.math.quat_from_euler_xyz
local vec3 = oxygen.math.vec3

local time = 0.0
local start = nil

function script.on_gameplay(self, dt)
  time = time + dt
  if self.params.turns then
    self.node:rotate(quat_from_euler_xyz(0.0, 0.0, dt * 2.0))
    return
  end
  start = start or self.node:get_local_position()
  self.node:set_local_position(
    vec3(start.x, start.y, start.z + 0.5 * math.sin(time * 3.0)))
end

return script
