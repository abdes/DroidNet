-- The entrance of a giant. Everybody else stands still. His eyes light up in the dark
-- cave, he comes out, and with each of his steps the ground shakes and his troop hops.
-- He stops, and roars. The camera goes around him and sees what he sees: the lighthouse.
-- Then all go on where they were. The game puts this script on the first giant.
--
-- `script.enabled = false` stops a script without ending it: a tower forgets no shot, and
-- a bot takes the next step from the one before.

local Entrance = oxygen.script {
  params = {
    camera = oxygen.param.node { description = "The camera, on the node that moves it" },
    field = oxygen.param.node { description = "Whoever plays hangs here" },
    game = oxygen.param.node { description = "The game waits, too" },
    fire = oxygen.param.asset { kind = "material",
      description = "What his eyes wear while he is angry" },
  },
}

local scene, omath = oxygen.scene, oxygen.math
local turned, vec3 = omath.quat_from_euler_xyz, vector.create

-- What happens when, in seconds.
local EYES, WALK, STOP, ROAR, OVER = 1.0, 1.8, 4.5, 4.8, 10.2
-- What the camera does. `side` and `pitch` are angles around him: 0 is in front of him and
-- on the ground. `tilt` lets it look above him. `distance` and `height` are for a giant of
-- size 1. No tree stands on the path, and it goes around him where there is only grass.
local SHOTS = {
  { at = 0.0, side = 0.0, pitch = 0.2, tilt = 0.0, distance = 2.5, height = 0.9 },
  { at = 1.8, side = 0.0, pitch = 0.2, tilt = 0.0, distance = 2.1, height = 0.95 },
  { at = 4.5, side = -0.1, pitch = 0.26, tilt = 0.0, distance = 3.3, height = 0.65 },
  { at = 5.0, side = -0.1, pitch = 0.3, tilt = 0.08, distance = 2.2, height = 0.95 },
  { at = 6.1, side = -0.25, pitch = 0.3, tilt = 0.08, distance = 2.4, height = 0.95 },
  { at = 7.7, side = -3.5, pitch = 0.42, tilt = 0.3, distance = 4.4, height = 0.9 },
  { at = 10.2, side = -3.65, pitch = 0.4, tilt = 0.3, distance = 4.7, height = 0.9 },
}
local FLIGHT = { there = 0.9, back = 1.1 }
local PACE = 0.8 -- He takes his time.
local ROAR_GLOW = vec3(1.6, 0.25, 0.08)
local SWELL = 0.16
local HOP = { seconds = 0.3, step = 0.16, roar = 0.75, metres_per_second = 16.0 }
local SHAKE = { step = 0.1, roar = 0.32, fade = 5.0 }

-- From 0 to 1, slow at both ends.
local function ease(part)
  part = math.clamp(part, 0.0, 1.0)
  return part * part * (3.0 - 2.0 * part)
end

local function mix(a, b, part)
  -- Of the two ways to turn, the shorter one.
  local dot = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w
  local sign = if dot < 0.0 then -1.0 else 1.0
  local function between(from, to)
    return from + (sign * to - from) * part
  end
  return omath.quat_normalize(omath.quat(between(a.x, b.x), between(a.y, b.y),
    between(a.z, b.z), between(a.w, b.w)))
end

function Entrance:pause(node)
  for _, script in node:scripts() do
    if script.enabled then
      script.enabled = false
      table.insert(self.paused, script)
    end
  end
end

local WALKERS = scene:query("Root/Field/*"):with_state("along")

local function lantern_of(bot)
  local lantern = scene:query("**/Lantern"):scope(bot):first()
  return lantern and lantern.light
end

function Entrance:on_start()
  local camera = self.params.camera
  self.view, self.paused, self.troop = camera.parent, {}, {}
  self.age, self.hop, self.shake = 0.0, 0.0, 0.0
  self.from = { place = self.view.local_position, rotation = self.view.local_rotation,
    distance = camera.local_position.y }
  self.size = self.node.local_scale.z
  self.color, self.node.silhouette = self.node.silhouette, nil
  self.body = self:script_with("eye").params
  self.eyes = self.node:surfaces(self.body.eye):all()
  self:show_eyes(self.body.joint)

  self:pause(self.view)
  self:pause(self.params.game)
  for _, node in scene:query("**"):scope(self.params.field):all() do
    if node ~= self.node then
      self:pause(node)
    end
  end
  for _, node in WALKERS:all() do
    if node ~= self.node then
      table.insert(self.troop, { node = node, place = node.local_position,
        light = lantern_of(node), far = node.state.along })
    end
  end
  self.light = lantern_of(self.node)
  self:show_lanterns(false)
end

-- The other script of this node: the one that has such a parameter.
function Entrance:script_with(name)
  for _, script in self.node:scripts() do
    for each in script.params do
      if each == name then
        return script
      end
    end
  end
end

function Entrance:show_eyes(material)
  for _, surface in self.eyes do
    surface.material = material
  end
end

function Entrance:show_lanterns(is_on)
  if self.light then
    self.light.affects_world = is_on
  end
  for _, bot in self.troop do
    if bot.light then
      bot.light.affects_world = is_on
    end
  end
end

-- What the camera sees of him at this moment. It moves in the tick, as he does, so the two
-- go evenly together.
function Entrance:shot()
  local index = 1
  while index < #SHOTS - 1 and SHOTS[index + 1].at <= self.age do
    index += 1
  end
  local a, b = SHOTS[index], SHOTS[index + 1]
  local part = ease((self.age - a.at) / (b.at - a.at))
  local function between(name)
    return a[name] + (b[name] - a[name]) * part
  end
  local distance = between("distance") * self.size
  local here = self.node.local_position
  local way = self.node.state.ahead
  return here + vec3(0.0, 0.0, between("height") * self.size),
    turned(0.0, 0.0, math.atan2(-way.x, way.y) + between("side"))
      * turned(between("pitch"), 0.0, 0.0), distance, between("tilt")
end

function Entrance:move_camera(dt)
  local part = math.min(ease(self.age / FLIGHT.there), ease((OVER - self.age) / FLIGHT.back))
  local place, rotation, distance, tilt = self:shot()
  local from = self.from
  self.shake *= math.exp(-SHAKE.fade * dt)
  local shaken = vec3(math.sin(self.age * 71.0), math.sin(self.age * 83.0 + 1.0),
    math.sin(self.age * 97.0 + 2.0)) * self.shake
  self.view.local_position = from.place + (place - from.place) * part + shaken
  self.view.local_rotation = mix(from.rotation, rotation, part)
  self.params.camera.local_rotation = turned(-tilt * part, 0.0, 0.0)
  self.params.camera.local_position
    = vec3(0.0, from.distance + (distance - from.distance) * part, 0.0)
end

function Entrance:stamp(hop, shake)
  self.since_step, self.hop, self.shake = 0.0, hop, shake
end

-- He bounces a little as he walks, and is lowest when a foot comes down.
function Entrance:walk()
  local pace = if self.age > WALK and self.age < STOP then PACE else 0.0
  if pace ~= self.pace then
    self.pace = pace
    self.node:tell("slow", { pace = pace })
  end
  local height = self.node.local_position.z
  local is_falling = self.height ~= nil and height < self.height
  if self.is_falling and not is_falling and self.pace > 0.0 then
    self:stamp(HOP.step, SHAKE.step)
  end
  self.height, self.is_falling = height, is_falling
end

function Entrance:roar()
  if self.age >= ROAR and not self.has_roared then
    self.has_roared = true
    self:stamp(HOP.roar, SHAKE.roar)
  end
  local since = self.age - ROAR
  local part = if since < 0.0 then 0.0 else math.min(1.0, since / 0.12) * math.exp(-1.6 * since)
  self.node.local_scale = vector.one * (self.size * (1.0 + SWELL * part))
  self.node:surfaces().glow = ROAR_GLOW * part
  if self.age >= EYES and not self.is_awake then
    self.is_awake = true
    self:show_eyes(self.params.fire)
  end
end

-- What a step does to the troop runs along it, from him to the one who is first.
function Entrance:shake_troop(dt)
  if not self.since_step then
    return
  end
  self.since_step += dt
  for _, bot in self.troop do
    local since = self.since_step - (bot.far - self.node.state.along) / HOP.metres_per_second
    if bot.node:is_alive() and since > 0.0 then
      local part = math.min(1.0, since / HOP.seconds)
      bot.node.local_position = bot.place
        + vec3(0.0, 0.0, 4.0 * self.hop * part * (1.0 - part))
      if bot.light then
        bot.light.affects_world = true
      end
    end
  end
  if self.light then
    self.light.affects_world = true
  end
end

function Entrance:on_fixed_simulation(dt)
  self.age += dt
  self:walk()
  self:roar()
  self:shake_troop(dt)
  self:move_camera(dt)
  if self.age >= OVER then
    self.script:remove()
  end
end

function Entrance:on_destroy()
  for _, bot in self.troop do
    if bot.node:is_alive() then
      bot.node.local_position = bot.place
    end
  end
  if self.node:is_alive() then
    self:show_lanterns(true)
    self.node:surfaces().glow = vector.zero
    self:show_eyes(self.body.eye)
    self.node.silhouette = self.color
    self.node:tell("slow", { pace = 1.0 })
  end
  -- When the whole scene goes, the camera may be gone already.
  local camera = self.params.camera
  if camera then
    self.view.local_position, self.view.local_rotation = self.from.place, self.from.rotation
    camera.local_position = vec3(0.0, self.from.distance, 0.0)
    camera.local_rotation = turned(0.0, 0.0, 0.0)
  end
  for _, script in self.paused do
    script.enabled = true
  end
end

return Entrance
