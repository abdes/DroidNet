-- Hold: the door opens when the key was held long enough, and shuts when it is let go.
-- Who lets go too early sees the gauge fall back.
local Door = oxygen.script {
  params = {
    action = oxygen.param.asset { kind = "input_action",
      description = "What moves the machine" },
    left = oxygen.param.node { description = "One wing" },
    right = oxygen.param.node { description = "The other wing" },
    gauge = oxygen.param.node { description = "How long it was held" },
  },
}

local SECONDS, WIDTH = 1.0, 0.4 -- as in the input file; how far a wing goes
local input = oxygen.input

function Door:on_start()
  self.held, self.open, self.is_open = 0.0, 0.0, false
  self.left_rest = self.params.left.local_position
  self.right_rest = self.params.right.local_position
  self.gauge_rest = self.params.gauge.local_position
  local edges = input.edges
  input.on_action(self.params.action, edges.triggered, function() self.is_open = true end)
  input.on_action(self.params.action, edges.completed, function() self.is_open = false end)
end

function Door:on_gameplay(dt)
  local params = self.params
  if input.value(params.action) == true then
    self.held = math.min(SECONDS, self.held + dt)
  else
    self.held = math.max(0.0, self.held - 5.0 * dt)
  end
  self.open += ((if self.is_open then WIDTH else 0.0) - self.open) * (1.0 - math.exp(-9.0 * dt))
  params.left.local_position = self.left_rest - vector.create(self.open, 0.0, 0.0)
  params.right.local_position = self.right_rest + vector.create(self.open, 0.0, 0.0)
  local part = self.held / SECONDS
  params.gauge.visible = part > 0.02
  params.gauge.local_scale = vector.create(math.max(0.01, part), 0.1, 0.1)
  params.gauge.local_position = self.gauge_rest - vector.create(0.5 * (1.0 - part), 0.0, 0.0)
end

return Door
