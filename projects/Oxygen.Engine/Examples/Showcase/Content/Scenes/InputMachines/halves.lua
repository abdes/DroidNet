-- Chord: the two halves are one for as long as both keys are held, in any order.
local Halves = oxygen.script {
  params = {
    action = oxygen.param.asset { kind = "input_action",
      description = "What moves the machine" },
    shift = oxygen.param.asset { kind = "input_action", description = "The other key" },
    left = oxygen.param.node { description = "The half of the other key" },
    right = oxygen.param.node { description = "The half of the key" },
    glow = oxygen.param.asset { kind = "material", description = "One key is held" },
    whole = oxygen.param.asset { kind = "material", description = "Both are held" },
  },
}

local APART, TOGETHER = 0.6, 0.23
local input = oxygen.input

function Halves:on_start()
  self.gap, self.height = APART, self.params.left.local_position.z
  self.left = self.params.left:surfaces():all()[1]
  self.right = self.params.right:surfaces():all()[1]
  self.stone = self.left.material
end

function Halves:on_gameplay(dt)
  local params = self.params
  local is_whole = input.value(params.action) == true
  local has_shift = input.value(params.shift) == true
  self.gap += ((if is_whole then TOGETHER else APART) - self.gap) * (1.0 - math.exp(-12.0 * dt))
  params.left.local_position = vector.create(-self.gap, 0.0, self.height)
  params.right.local_position = vector.create(self.gap, 0.0, self.height)
  if is_whole ~= self.was_whole or has_shift ~= self.had_shift then
    self.was_whole, self.had_shift = is_whole, has_shift
    self.right.material = if is_whole then params.whole else self.stone
    self.left.material = if has_shift and not is_whole then params.glow else self.right.material
  end
end

return Halves
