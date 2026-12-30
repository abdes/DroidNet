-- A barrel of powder beside the way. When it is hit, it goes up, and whatever stands near
-- is hit as well: bots, and the next barrel. No tower was changed for it.

local Barrel = oxygen.script {
  params = {
    harm = oxygen.param.float { default = 14, min = 0 },
    radius = oxygen.param.float { default = 3, min = 0, unit = "m" },
  },
  hears = { hit = { harm = oxygen.param.float {} } },
  says = { blast = { place = oxygen.param.vec3 {}, radius = oxygen.param.float {} } },
}

local THINGS = oxygen.scene:query("Root/Field/*"):hearing("hit")
local FUSE_SECONDS = 0.18

function Barrel:on_hit(_hit)
  self.left = self.left or FUSE_SECONDS
end

function Barrel:on_fixed_simulation(dt)
  if not self.left or self.is_over then
    return
  end
  self.left -= dt
  self.node:surfaces().glow = vector.create(9.0, 3.0, 0.8) * (1.0 - self.left / FUSE_SECONDS)
  if self.left > 0.0 then
    return
  end
  self.is_over = true
  local place, radius = self.node.local_position, self.params.radius
  for _, thing in THINGS:all() do
    if thing ~= self.node and vector.magnitude(thing.local_position - place) < radius then
      thing:tell("hit", { harm = self.params.harm })
    end
  end
  self:say("blast", { place = place, radius = radius })
end

function Barrel:on_fixed_scene_mutation()
  if self.is_over then
    oxygen.scene:destroy(self.node)
  end
end

return Barrel
