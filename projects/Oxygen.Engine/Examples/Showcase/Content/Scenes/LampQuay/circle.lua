-- Turns its node around the vertical axis, so that what hangs from it circles.
local script = oxygen.script {
  params = {
    speed = oxygen.param.float { default = 0.8, min = 0, unit = "rad/s",
      description = "How fast it turns" },
  },
}

function script.on_gameplay(self, dt_seconds)
  local angle = self.params.speed * dt_seconds
  self.node:rotate(oxygen.math.quat_from_euler_xyz(0.0, 0.0, angle), true)
end

return script
