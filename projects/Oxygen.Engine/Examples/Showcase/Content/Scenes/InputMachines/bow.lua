-- Chain: first the bow is drawn, then the other key shoots. Each arrow needs its own
-- draw, and who shoots before the bow is drawn does nothing.
local Bow = oxygen.script {
  params = {
    draw = oxygen.param.asset { kind = "input_action",
      description = "Draws the bow, and must succeed first" },
    shoot = oxygen.param.asset { kind = "input_action",
      description = "Follows it, and lets the arrow go" },
    arrow = oxygen.param.node { description = "Flies to the target" },
    upper = oxygen.param.node { description = "The string above the hand" },
    lower = oxygen.param.node { description = "The string below the hand" },
    ready = oxygen.param.asset { kind = "material",
      description = "What the tip of the arrow wears while the bow is drawn" },
  },
}

local SECONDS = 0.6 -- As in the input file.
local TIP = vector.create(-0.18, 0.0, 0.42) -- Where the string is tied to the wood.
local DRAWN, HIT = -0.55, 0.36 -- Where the end of the arrow is.
local FLIGHT, SEEN = 0.12, 0.9
local input, turned = oxygen.input, oxygen.math.quat_from_euler_xyz

function Bow:on_start()
  self.pull, self.flown, self.is_drawn = 0.0, nil, false
  self.head = oxygen.scene:query("**/Head"):scope(self.params.arrow):first():surfaces():all()[1]
  self.head_wears = self.head.material
  input.on_action(self.params.draw, input.edges.triggered, function() self.is_drawn = true end)
  input.on_action(self.params.shoot, input.edges.triggered, function()
    self.from = self.params.arrow.local_position.x
    self.flown, self.was_let_go = 0.0, false
    self.pull, self.is_drawn = 0.0, false
  end)
end

-- A string goes from the wood to the end of the arrow.
local function tie(string, tip, pulled)
  local way = vector.create(pulled, 0.0, 0.0) - tip
  local length = vector.magnitude(way)
  string.local_position = tip + way * 0.5
  string.local_rotation = turned(0.0, math.atan2(way.x, way.z), 0.0)
  string.local_scale = vector.create(0.03, 0.03, length)
end

function Bow:on_gameplay(dt)
  local params = self.params
  local is_held = input.value(params.draw) == true
  if self.flown then
    -- The arrow stays in the target, until the bow is drawn anew.
    self.flown += dt
    self.was_let_go = self.was_let_go or not is_held
    if self.was_let_go and (is_held or self.flown > SEEN) then
      self.flown = nil
    end
  end
  if is_held and not self.flown then
    self.pull = math.min(1.0, self.pull + dt / SECONDS)
  else
    self.pull = math.max(0.0, self.pull - 6.0 * dt)
    self.is_drawn = false
  end

  local pulled = TIP.x + (DRAWN - TIP.x) * self.pull
  tie(params.upper, TIP, pulled)
  tie(params.lower, vector.create(TIP.x, 0.0, -TIP.z), pulled)
  local at = pulled
  if self.flown then
    at = self.from + (HIT - self.from) * math.min(1.0, self.flown / FLIGHT)
  end
  params.arrow.local_position = vector.create(at, 0.0, 0.0)
  self.head.material = if self.is_drawn then params.ready else self.head_wears
end

return Bow
