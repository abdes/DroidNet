-- Down: the action triggers in each frame in which the key is held.
local Fan = oxygen.script {
  params = {
    action = oxygen.param.asset { kind = "input_action",
      description = "What moves the machine" },
    fan = oxygen.param.node { description = "What turns" },
  },
}

local FASTEST, INERTIA = 15.0, 2.5 -- radians in a second, and how fast it gets there

function Fan:on_start()
  self.angle, self.speed = 0.0, 0.0
end

function Fan:on_gameplay(dt)
  local wanted = if oxygen.input.value(self.params.action) == true then FASTEST else 0.0
  self.speed += (wanted - self.speed) * (1.0 - math.exp(-INERTIA * dt))
  self.angle = (self.angle + self.speed * dt) % (2.0 * math.pi)
  self.params.fan.local_rotation = oxygen.math.quat_from_euler_xyz(0.0, self.angle, 0.0)
end

return Fan
