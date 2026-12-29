-- Pulse: a beat, and a ring that rises, at each interval while the key is held.
local Drum = oxygen.script {
  params = {
    action = oxygen.param.asset { kind = "input_action",
      description = "What moves the machine" },
    drum = oxygen.param.node { description = "What is beaten" },
    rings = oxygen.param.node { description = "Where the rings are" },
    ring = oxygen.param.asset { kind = "material", description = "What a ring is made of" },
  },
}

local SECONDS, RISE = 1.2, 1.5
local scene, input = oxygen.scene, oxygen.input

function Drum:on_start()
  self.beats, self.rising, self.punch = 0, {}, 0.0
  self.size, self.rest = self.params.drum.local_scale, self.params.drum.local_position
  input.on_action(self.params.action, input.edges.triggered, function()
    self.beats += 1
    self.punch = 1.0
  end)
end

function Drum:on_gameplay(dt)
  self.punch = math.max(0.0, self.punch - 6.0 * dt)
  local flat = 1.0 - 0.35 * self.punch
  self.params.drum.local_scale = vector.create(self.size.x, self.size.y, self.size.z * flat)
  self.params.drum.local_position = self.rest
    - vector.create(0.0, 0.0, 0.5 * self.size.z * (1.0 - flat))
  for _, ring in self.rising do
    ring.age += dt
    local part = ring.age / SECONDS
    ring.node.local_position = vector.create(0.0, 0.0, RISE * part)
    local wide = 0.6 + 0.9 * part
    ring.node.local_scale = vector.create(wide, wide, 0.5 * math.max(0.02, 1.0 - part))
  end
end

function Drum:on_scene_mutation()
  while self.beats > 0 do
    self.beats -= 1
    local node = scene:create("Ring", { parent = self.params.rings, geometry = "torus",
      material = self.params.ring, local_scale = vector.create(0.6, 0.6, 0.5) })
    table.insert(self.rising, { node = node, age = 0.0 })
  end
  for index = #self.rising, 1, -1 do
    if self.rising[index].age >= SECONDS then
      scene:destroy(self.rising[index].node)
      table.remove(self.rising, index)
    end
  end
end

return Drum
