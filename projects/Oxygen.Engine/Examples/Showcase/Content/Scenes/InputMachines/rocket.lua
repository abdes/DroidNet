-- Hold and release: it flies when the key is let go, and higher the longer it was held.
local Rocket = oxygen.script {
  params = {
    action = oxygen.param.asset { kind = "input_action",
      description = "What moves the machine" },
    rocket = oxygen.param.node { description = "What flies" },
    fire = oxygen.param.node { description = "Is seen on the way up" },
    gauge = oxygen.param.node { description = "How far it is charged" },
  },
}

local FULL, SLOWEST, FASTEST, GRAVITY = 1.6, 3.2, 8.6, 10.0
local input = oxygen.input

function Rocket:on_start()
  self.charge, self.height, self.speed = 0.0, 0.0, 0.0
  self.rest, self.gauge_rest = self.params.rocket.local_position, self.params.gauge.local_position
  input.on_action(self.params.action, input.edges.triggered, function()
    self.speed = SLOWEST + (FASTEST - SLOWEST) * self.charge
  end)
end

function Rocket:on_gameplay(dt)
  local params = self.params
  local is_charging = input.value(params.action) == true
  if is_charging then
    self.charge = math.min(1.0, self.charge + dt / FULL)
  elseif not self.was_charging then
    -- Not in the first frame: its listener is called after this, and needs the charge.
    self.charge = math.max(0.0, self.charge - 4.0 * dt)
  end
  self.was_charging = is_charging
  self.height = math.max(0.0, self.height + self.speed * dt)
  self.speed = if self.height > 0.0 then self.speed - GRAVITY * dt else 0.0
  params.rocket.local_position = self.rest + vector.create(0.0, 0.0, self.height)
  params.fire.visible = self.speed > 0.0
  params.gauge.visible = self.charge > 0.02
  params.gauge.local_scale = vector.create(0.12, 0.12, math.max(0.01, self.charge))
  params.gauge.local_position = self.gauge_rest
    - vector.create(0.0, 0.0, 0.5 * (1.0 - self.charge))
end

return Rocket
