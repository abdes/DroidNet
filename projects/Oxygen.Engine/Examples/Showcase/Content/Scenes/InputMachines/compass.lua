-- Two actions with the same keys. One adds them up, so that W and S cancel out. The
-- other one takes the strongest alone, so that the first of the two wins.
local Compass = oxygen.script {
  params = {
    summed = oxygen.param.asset { kind = "input_action", description = "Adds up" },
    strongest = oxygen.param.asset { kind = "input_action", description = "Takes one" },
    summed_dot = oxygen.param.node { description = "Shows the sum" },
    strongest_dot = oxygen.param.node { description = "Shows the strongest" },
  },
}

local REACH = 0.5

local function show(dot, action, dt)
  local value, place = oxygen.input.value(action), dot.local_position
  local wanted = if type(value) == "vector" then value else vector.zero
  local part = 1.0 - math.exp(-18.0 * dt)
  dot.local_position = vector.create(place.x + (REACH * wanted.x - place.x) * part,
    place.y + (REACH * wanted.y - place.y) * part, place.z)
end

function Compass:on_gameplay(dt)
  show(self.params.summed_dot, self.params.summed, dt)
  show(self.params.strongest_dot, self.params.strongest, dt)
end

return Compass
