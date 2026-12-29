-- Tap: a quick press switches the lamp. A slow one is canceled, and shakes it.
local Bulb = oxygen.script {
  params = {
    action = oxygen.param.asset { kind = "input_action",
      description = "What moves the machine" },
    bulb = oxygen.param.node { description = "What shines" },
    shine = oxygen.param.node { description = "Its light" },
    glow = oxygen.param.asset { kind = "material", description = "How it looks when it is lit" },
  },
}

local input = oxygen.input

function Bulb:on_start()
  self.is_lit, self.shake, self.rest = false, 0.0, self.node.local_position
  local surface = self.params.bulb:surfaces():all()[1]
  local dark = surface.material
  input.on_action(self.params.action, input.edges.triggered, function()
    self.is_lit = not self.is_lit
    self.params.shine.visible = self.is_lit
    surface.material = if self.is_lit then self.params.glow else dark
  end)
  input.on_action(self.params.action, input.edges.canceled, function() self.shake = 0.5 end)
end

function Bulb:on_gameplay(dt)
  self.shake = math.max(0.0, self.shake - dt)
  self.node.local_position = self.rest
    + vector.create(0.12 * self.shake * math.sin(70.0 * self.shake), 0.0, 0.0)
end

return Bulb
