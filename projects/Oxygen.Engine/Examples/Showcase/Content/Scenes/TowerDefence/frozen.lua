-- Frost on a bot: it is blue, and walks slowly. A tower puts this script on it, and the
-- script takes itself off.

local Frozen = oxygen.script {
  params = {
    seconds = oxygen.param.float { default = 2.0, min = 0, unit = "s",
      description = "How long it lasts. A tower that hits again makes it longer" },
    pace = oxygen.param.float { default = 0.5, min = 0, max = 1,
      description = "How much is left of its speed" },
  },
}

local ICE = vector.create(0.35, 0.7, 1.0)

function Frozen:on_start()
  self.age = 0.0
  self.node:surfaces().tint = ICE
end

function Frozen:on_fixed_simulation(dt)
  -- A better tower makes it slower while it is frozen.
  if self.pace ~= self.params.pace then
    self.pace = self.params.pace
    self.node:tell("slow", { pace = self.pace })
  end
  self.age += dt
  if self.age >= self.params.seconds then
    self.script:remove()
  end
end

function Frozen:on_destroy()
  self.node:tell("slow", { pace = 1.0 })
  self.node:surfaces().tint = vector.one
end

return Frozen
