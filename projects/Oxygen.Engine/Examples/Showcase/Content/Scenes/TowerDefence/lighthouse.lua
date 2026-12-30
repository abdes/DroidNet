-- The lamp of the lighthouse goes round. It turns red for a moment when a bot
-- arrives, and stays red when the lighthouse is lost.

local Lighthouse = oxygen.script {
  params = {
    beam = oxygen.param.node { description = "Carries the lamp, and turns" },
    shafts = oxygen.param.node { description = "The light that is seen in the mist" },
    light = oxygen.param.asset { kind = "material",
      description = "What the shafts wear" },
    alarm = oxygen.param.asset { kind = "material",
      description = "What the lamp wears while it is red" },
    alarm_light = oxygen.param.asset { kind = "material",
      description = "What the shafts wear while it is red" },
  },
}

local turned = oxygen.math.quat_from_euler_xyz

local RADIANS_PER_SECOND = 0.55
local ALARM_SECONDS = 1.1
local CHEER = { seconds = 3.0, speed = 5.0 }
-- What the beam does to bots, once the lighthouse is golden.
local BURN = { harm = 16.0, half_width = 1.7 }
local HOME = vector.create(0.0, 0.5, 0.0)
local THINGS = oxygen.scene:query("Root/Field/*"):hearing("hit"):with_state("along")
local WHITE = vector.create(1.0, 0.86, 0.62)
local RED = vector.create(1.0, 0.08, 0.04)

function Lighthouse:on_start()
  self.angle, self.alarm_left, self.cheer_left = 0.0, 0.0, 0.0
  oxygen.scene:on("cheer", function() self.cheer_left = CHEER.seconds end)
  self.game = oxygen.scene:query("**"):with_state("is_golden"):first()
  self.lamp = {}
  for _, surface in oxygen.scene:query("**/Lamp"):scope(self.node):first():surfaces():all() do
    self.lamp[surface] = surface.material
  end
  self:show_alarm(false)
  oxygen.scene:on("arrived", function()
    self.alarm_left = ALARM_SECONDS
  end)
end

function Lighthouse:show_alarm(is_red)
  self.is_red = is_red
  for surface, material in self.lamp do
    surface.material = if is_red then self.params.alarm else material
  end
  self.params.shafts:surfaces().material
    = if is_red then self.params.alarm_light else self.params.light
  for _, side in oxygen.scene:query("**/Ray"):scope(self.params.beam):all() do
    side.light.color_rgb = if is_red then RED else WHITE
  end
end

-- The beam goes both ways from the lamp, and burns what it passes over.
function Lighthouse:burn(dt)
  local sin, cos = math.sin(self.angle), math.cos(self.angle)
  for _, bot in THINGS:all() do
    local way = bot.local_position - HOME
    if math.abs(way.x * cos + way.y * sin) < BURN.half_width then
      bot:tell("hit", { harm = BURN.harm * dt })
    end
  end
end

function Lighthouse:on_fixed_simulation(dt)
  self.cheer_left -= dt
  self.angle += RADIANS_PER_SECOND * dt * (if self.cheer_left > 0.0 then CHEER.speed else 1.0)
  self.params.beam.local_rotation = turned(0.0, 0.0, self.angle)
  if self.game.state.is_golden then
    self:burn(dt)
  end
end

function Lighthouse:on_gameplay(dt)
  self.alarm_left -= dt
  local is_red = self.alarm_left > 0.0 or self.game.state.is_lost
  if is_red ~= self.is_red then
    self:show_alarm(is_red)
  end
end

return Lighthouse
