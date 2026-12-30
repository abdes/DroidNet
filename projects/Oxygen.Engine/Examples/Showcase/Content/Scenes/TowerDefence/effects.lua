-- What makes it feel good: coins that fly home, sparks, rings on the ground and
-- fireworks. Nothing here changes the game. It listens to what happens in the ticks, and
-- shows it with the next picture. So its sparks do not throw the dice of the game either.
--
-- All of it is made of simple forms, with `scene:create`, and is gone after a moment.

local Effects = oxygen.script {
  params = {
    gold = oxygen.param.asset { kind = "material", description = "A coin" },
    spark = oxygen.param.asset { kind = "material", description = "Cold sparks" },
    fire = oxygen.param.asset { kind = "material", description = "Hot sparks" },
    dust = oxygen.param.asset { kind = "material", description = "What a tower throws up" },
    ring = oxygen.param.asset { kind = "material", description = "A wave on the ground" },
  },
}

local scene = oxygen.scene
local vec3 = vector.create

local GRAVITY = 13.0
local MOST_THINGS = 260
local COIN = { rise = 0.45, speed = 26.0, size = vec3(0.34, 0.34, 0.09) }
local PILE = vec3(0.7, -2.8, 0.6)
local WARM, COLD = vec3(1.0, 0.6, 0.22), vec3(0.4, 0.8, 1.0)
local FIREWORKS = { WARM, COLD, vec3(1.0, 0.3, 0.45), vec3(0.45, 1.0, 0.5) }

local function anywhere()
  local angle = math.random() * 2.0 * math.pi
  return vec3(math.cos(angle), math.sin(angle), 0.0)
end

-- Asks for something. The scene can only get it in the next scene mutation.
function Effects:want(what)
  if #self.wanted + #self.things < MOST_THINGS then
    table.insert(self.wanted, what)
  end
end

function Effects:burst(place, material, count, power, size)
  for _ = 1, count do
    self:want({ kind = "shard", place = place, material = material,
      geometry = "cube", life = 0.5 + 0.5 * math.random(),
      size = vector.one * (size * (0.5 + math.random())),
      speed = anywhere() * (power * (0.4 + 0.6 * math.random()))
        + vec3(0.0, 0.0, power * (0.6 + 0.8 * math.random())) })
  end
end

function Effects:flare(place, color, lumens, range, life)
  self:want({ kind = "flare", place = place, color = color, lumens = lumens,
    range = range, life = life })
end

function Effects:ring(place, radius, life)
  self:want({ kind = "ring", place = vec3(place.x, place.y, 0.14), radius = radius,
    material = self.params.ring, geometry = "cylinder", life = life,
    size = vec3(0.1, 0.1, 0.04) })
end

function Effects:coins(place, count)
  for index = 1, count do
    self:want({ kind = "coin", place = place, material = self.params.gold,
      geometry = "cylinder", life = 4.0, size = COIN.size,
      delay = 0.03 * index, speed = anywhere() * (1.0 + 2.0 * math.random())
        + vec3(0.0, 0.0, 6.0 + 2.0 * math.random()) })
  end
end

function Effects:firework(delay)
  local place = vec3(0.0, 0.5, 0.0) + anywhere() * (3.0 + 7.0 * math.random())
    + vec3(0.0, 0.0, 12.0 + 4.0 * math.random())
  local color = FIREWORKS[math.random(#FIREWORKS)]
  self:want({ kind = "firework", place = place, color = color, delay = delay, life = 0.0 })
end

function Effects:on_start()
  self.wanted, self.things, self.to_show = {}, {}, {}
  local params = self.params
  -- `show` gets what was said, and where the one stands who has said it.
  local function on(what, show)
    scene:on(what, function(said, who)
      local place = who.local_position
      table.insert(self.to_show, function() show(said, place) end)
    end)
  end
  on("fallen", function(bot)
    self:burst(bot.place, params.fire, math.floor(6 + 5 * bot.size), 4.0 * math.sqrt(bot.size),
      0.13 * bot.size)
    self:coins(bot.place, math.clamp(bot.worth // 5, 2, 30))
    self:flare(bot.place + vec3(0.0, 0.0, 0.8), WARM, 900.0 * bot.size, 6.0 * bot.size, 0.3)
    if bot.size > 1.5 then
      self:ring(bot.place, 6.0, 0.6)
    end
  end)
  on("blast", function(blast)
    self:burst(blast.place, params.fire, 14, 5.5, 0.16)
    self:burst(blast.place, params.dust, 6, 3.5, 0.2)
    self:ring(blast.place, blast.radius, 0.28)
    self:flare(blast.place + vec3(0.0, 0.0, 1.0), WARM, 2600.0, 9.0, 0.35)
  end)
  on("built", function(_, place)
    self:burst(place, params.dust, 14, 3.0, 0.2)
    self:ring(place, 2.2, 0.35)
  end)
  on("better", function(_, place)
    local top = place + vec3(0.0, 0.0, 2.4)
    self:burst(top, params.gold, 22, 5.0, 0.13)
    self:burst(top, params.spark, 12, 6.0, 0.1)
    self:flare(top, WARM, 3000.0, 10.0, 0.8)
    self:ring(place, 3.4, 0.5)
  end)
  on("cheer", function(cheer)
    for index = 1, cheer.count do
      self:firework(0.25 * (index - 1) + 0.15 * math.random())
    end
  end)
end

-- Moves one thing. False when its time is over.
function Effects:move(thing, dt)
  thing.age += dt
  if thing.kind == "coin" and thing.age > COIN.rise then
    local way = PILE - thing.node.local_position
    local far = vector.magnitude(way)
    local step = COIN.speed * math.min(1.0, 2.0 * (thing.age - COIN.rise)) * dt
    if far <= math.max(step, 0.4) then
      return false
    end
    thing.node.local_position += way * (step / far)
    return true
  end
  local rest = 1.0 - thing.age / thing.life
  if rest <= 0.0 then
    return false
  end
  if thing.kind == "flare" then
    thing.node.light.luminous_flux_lm = thing.lumens * rest * rest
  elseif thing.kind == "ring" then
    local wide = 2.0 * thing.radius * (1.0 - rest * rest)
    thing.node.local_scale = vec3(wide, wide, 0.04 * rest)
  else
    thing.speed -= vec3(0.0, 0.0, GRAVITY * dt)
    local place = thing.node.local_position + thing.speed * dt
    if place.z < 0.1 then
      place = vec3(place.x, place.y, 0.1)
      thing.speed = vec3(thing.speed.x * 0.5, thing.speed.y * 0.5, -0.35 * thing.speed.z)
    end
    thing.node.local_position = place
    if thing.kind == "shard" then
      thing.node.local_scale = thing.size * math.min(1.0, 2.5 * rest)
    end
  end
  return true
end

function Effects:on_gameplay(dt)
  for _, show in self.to_show do
    show()
  end
  table.clear(self.to_show)
  for _, thing in self.things do
    thing.is_over = not self:move(thing, dt)
  end
  for _, wanted in self.wanted do
    wanted.delay = (wanted.delay or 0.0) - dt
  end
end

function Effects:make(thing)
  if thing.kind == "firework" then
    local material = if thing.color == COLD then self.params.spark else self.params.fire
    self:burst(thing.place, material, 24, 6.5, 0.2)
    self:flare(thing.place, thing.color, 14000.0, 26.0, 0.7)
    return
  end
  thing.age = 0.0
  thing.node = scene:create(thing.kind, { parent = self.node, geometry = thing.geometry,
    material = thing.material, local_position = thing.place, local_scale = thing.size })
  if thing.kind == "flare" then
    thing.node:attach_point_light({ color_rgb = thing.color, range = thing.range,
      luminous_flux_lm = thing.lumens, casts_shadows = false })
  else
    thing.node.casts_shadows = false
  end
  table.insert(self.things, thing)
end

function Effects:on_scene_mutation()
  for index = #self.things, 1, -1 do
    if self.things[index].is_over then
      scene:destroy(self.things[index].node)
      self.things[index] = self.things[#self.things]
      self.things[#self.things] = nil
    end
  end
  local now = self.wanted
  self.wanted = {}
  for _, wanted in now do
    if (wanted.delay or 0.0) <= 0.0 then
      self:make(wanted)
    else
      table.insert(self.wanted, wanted)
    end
  end
end

return Effects
