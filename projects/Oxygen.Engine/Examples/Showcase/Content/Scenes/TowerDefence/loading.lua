-- The loading screen: a picture that comes slowly nearer, and sparks that fly in front of
-- it. It does not know what is loaded, nor for how long: the player plays the next scene
-- as soon as it is there, and shows the bar.

local Loading = oxygen.script {
  params = {
    picture = oxygen.param.node { description = "The plane with the picture" },
    ember = oxygen.param.asset { kind = "material", description = "What flies in front of it" },
  },
}

local scene = oxygen.scene
local vec3 = vector.create

local EMBERS = 46
local NEARER = 0.012 -- in a second

function Loading:on_start()
  self.embers = {}
  self.nearer = 1.0
  self.size = self.params.picture.local_scale
end

local function begin(ember, height)
  ember.place = vec3(-1.9 + 3.8 * math.random(), height, 0.5)
  ember.speed = vec3(0.02 + 0.10 * math.random(), 0.10 + 0.22 * math.random(), 0.0)
  ember.phase = 6.28 * math.random()
end

function Loading:on_scene_mutation(dt)
  while #self.embers < EMBERS do
    local node = scene:create("Ember", { geometry = "cube", material = self.params.ember,
      local_scale = vector.one * (0.004 + 0.007 * math.random()) })
    if not node then
      break
    end
    local ember = { node = node }
    begin(ember, -1.0 + 2.0 * math.random())
    table.insert(self.embers, ember)
  end
  for _, ember in self.embers do
    ember.phase += 2.2 * dt
    ember.place += ember.speed * dt + vec3(math.sin(ember.phase) * 0.06 * dt, 0.0, 0.0)
    if ember.place.y > 1.05 then
      begin(ember, -1.05)
    end
    ember.node:teleport(ember.place)
  end
  self.nearer += NEARER * dt
  self.params.picture.local_scale = vec3(self.size.x * self.nearer,
    self.size.y * self.nearer, self.size.z)
end

return Loading
