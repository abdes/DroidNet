-- The lamp of a machine. It says what has just become of the action, in the colours
-- that the InputSystem example uses too.
local Lamp = oxygen.script {
  params = {
    action = oxygen.param.asset { kind = "input_action",
      description = "What the lamp speaks of" },
    ongoing = oxygen.param.asset { kind = "material" },
    triggered = oxygen.param.asset { kind = "material" },
    completed = oxygen.param.asset { kind = "material" },
    canceled = oxygen.param.asset { kind = "material" },
  },
}

local SECONDS = 0.9
local input = oxygen.input

function Lamp:on_start()
  self.left, self.surface = 0.0, self.node:surfaces():all()[1]
  self.dark = self.surface.material
  local function show_when(edge)
    input.on_action(self.params.action, edge, function()
      self.shown, self.left = self.params[edge], SECONDS
    end)
  end
  show_when(input.edges.triggered)
  show_when(input.edges.completed)
  show_when(input.edges.canceled)
end

function Lamp:on_gameplay(dt)
  self.left -= dt
  local material = self.dark
  if self.left > 0.0 then
    material = self.shown
  elseif input.value(self.params.action) == true then
    material = self.params.ongoing
  end
  if material ~= self.material then
    self.material = material
    self.surface.material = material
  end
end

return Lamp
