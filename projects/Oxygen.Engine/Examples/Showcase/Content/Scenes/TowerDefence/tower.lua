-- A tower looks for the bot that is furthest along, and shoots at it. The game copies
-- it from one of two: the tower of sparks, which never misses, and the cannon, whose
-- balls hit all that stand together. The tower of frost is one of sparks in ice, and puts
-- the script `frozen` on what it hits.
--
-- It knows nothing of bots. It aims at whatever walks along a way and can be hit, and
-- tells it that it is. A ball tells all that stand near, whatever they are.

local Tower = oxygen.script {
  params = {
    kind = oxygen.param.string { default = "spark", options = { "spark", "cannon", "frost" } },
    worth = oxygen.param.int { description = "What it has cost" },
    spark = oxygen.param.asset { kind = "material",
      description = "What a spark wears" },
    ball = oxygen.param.asset { kind = "material",
      description = "What the ball of a cannon wears" },
    snow = oxygen.param.asset { kind = "material",
      description = "What a ball of frost wears" },
    frozen = oxygen.param.asset { kind = "script",
      description = "What a ball of frost puts on a bot" },
  },
  state = {
    level = oxygen.param.int { default = 1 },
    worth = oxygen.param.int { description = "What it has cost, with all that made it better" },
  },
  hears = { improve = { cost = oxygen.param.int {} } },
  says = {
    built = {},
    better = {},
    blast = { place = oxygen.param.vec3 {}, radius = oxygen.param.float {} },
  },
}

local scene = oxygen.scene
local turned = oxygen.math.quat_from_euler_xyz
local vec3 = vector.create

-- What a tower can do at each level. `blast` is how far around the ball bots are hit,
-- `seconds` how long one stays frozen, and `pace` how much of its speed it has left.
local ABILITIES = {
  spark = {
    { reach = 8.0, pause = 0.42, harm = 1.6, shots = 1, light = 90.0 },
    { reach = 9.5, pause = 0.30, harm = 2.6, shots = 2, light = 200.0 },
    { reach = 11.5, pause = 0.22, harm = 4.5, shots = 3, light = 380.0 },
  },
  cannon = {
    { reach = 9.0, pause = 1.70, harm = 7.0, blast = 2.4, light = 30.0 },
    { reach = 10.5, pause = 1.35, harm = 14.0, blast = 3.0, light = 60.0 },
    { reach = 12.5, pause = 1.00, harm = 28.0, blast = 3.8, light = 120.0 },
  },
  frost = {
    { reach = 7.5, pause = 0.80, harm = 0.3, shots = 1, seconds = 2.0, pace = 0.5, light = 90.0 },
    { reach = 9.0, pause = 0.60, harm = 0.6, shots = 2, seconds = 2.6, pace = 0.4, light = 200.0 },
    { reach = 11.0, pause = 0.45, harm = 1.2, shots = 4, seconds = 3.2, pace = 0.28, light = 380.0 },
  },
}
local LOOKS = {
  spark = { color = vec3(0.35, 0.78, 1.0), top = 3.05 },
  cannon = { color = vec3(1.0, 0.55, 0.2), top = 1.75 },
  frost = { color = vec3(0.7, 0.9, 1.0), top = 3.05 },
}
local SIZES = { 1.0, 1.12, 1.28 }
local SNEAKY_REACH = 0.6 -- a hidden bot is seen from closer
local SPARK_SPEED = 21.0
local BALL = { seconds = 0.65, height = 2.6 }
local RISE_SECONDS = 0.4
local KICK_SECONDS = 0.18
local THINGS = scene:query("Root/Field/*"):hearing("hit")
local WALKERS = THINGS:with_state("along")

function Tower:on_start()
  local parent = self.node.parent
  self.is_playing = parent ~= nil and parent.name == "Field"
  self.head = scene:query("**/Head"):scope(self.node):first()
  self.age, self.pause, self.spin, self.yaw = 0.0, 0.0, math.random() * 6.0, 0.0
  self.since_level = 0.0
  self.shots = {}
  self.state.worth = self.params.worth
  if self.is_playing then
    self:say("built")
  end
end

function Tower:on_improve(improve)
  self.state.level += 1
  self.state.worth += improve.cost
  self.since_level = 0.0
  self:say("better")
end

-- The bots that it can reach, the one that is furthest along first. Frost takes those
-- first that are not frozen yet.
function Tower:find_targets(kind, reach, most)
  local here = self.node.local_position
  local found = {}
  for _, node in WALKERS:all() do
    local bot = node.state
    local seen = if bot.is_hidden then reach * SNEAKY_REACH else reach
    if bot.health > 0.0 and vector.magnitude(node.local_position - here) < seen then
      table.insert(found, { node = node, along = bot.along, pace = bot.pace })
    end
  end
  table.sort(found, function(a, b)
    if kind == "frost" and a.pace ~= b.pace then
      return a.pace > b.pace
    end
    return a.along > b.along
  end)
  return found, math.min(most, #found)
end

function Tower:on_fixed_simulation(dt)
  if not self.is_playing then
    return
  end
  local kind, level = self.params.kind, self.state.level
  local can = ABILITIES[kind][level]
  self.age += dt
  self.since_level += dt
  self.pause -= dt

  -- It comes out of the ground, swings a little, and grows with each level.
  local rise = math.min(1.0, self.age / RISE_SECONDS)
  local swing = 0.22 * math.exp(-6.0 * self.since_level) * math.cos(18.0 * self.since_level)
  local size = SIZES[level]
  self.node.local_scale = vec3(size * (1.0 - 0.5 * swing), size * (1.0 - 0.5 * swing),
    size * (1.0 - (1.0 - rise) ^ 3 * 0.9 + swing))

  local since_shot = can.pause - self.pause
  local kick = math.clamp(1.0 - since_shot / KICK_SECONDS, 0.0, 1.0)
  if kind ~= "cannon" then
    self.spin += dt * (if self.pause > 0.0 then 6.0 else 1.2)
    self.head.local_rotation = turned(0.0, 0.0, self.spin)
    self.head.local_scale = vector.one * (1.0 + 0.7 * kick)
  else
    if self.aim then
      local away = (self.aim - self.yaw + math.pi) % (2.0 * math.pi) - math.pi
      self.yaw += away * math.min(1.0, 14.0 * dt)
    end
    self.head.local_rotation = turned(0.0, 0.0, self.yaw) * turned(-0.35 - 0.25 * kick, 0.0, 0.0)
  end
  if self.light then
    self.light.luminous_flux_lm = can.light * (1.0 + 5.0 * kick)
  end

  for _, shot in self.shots do
    shot.age += dt
    if shot.kind ~= "cannon" then
      self:fly(shot, dt)
    else
      self:fall(shot)
    end
  end
end

-- A spark follows its bot, or goes to where the bot was last seen.
function Tower:fly(spark, dt)
  if spark.target:is_alive() then
    spark.goal = spark.target.local_position
      + vec3(0.0, 0.0, 0.6 * spark.target.local_scale.z)
  end
  local place = spark.node.local_position
  local way = spark.goal - place
  local far, step = vector.magnitude(way), SPARK_SPEED * dt
  if far > step then
    spark.node.local_position = place + way * (step / far)
    return
  end
  spark.is_done = true
  if spark.target:tell("hit", { harm = spark.harm }) and spark.kind == "frost" then
    self:freeze(spark.target, spark.can)
  end
end

-- One script is enough for a bot. If it is frozen already, that script gets more time.
function Tower:freeze(bot, can)
  local frozen = bot:scripts(self.params.frozen)[1]
  if frozen then
    frozen.params.seconds = math.min(2.0 * can.seconds, frozen.params.seconds + 0.5 * can.seconds)
    frozen.params.pace = math.min(can.pace, frozen.params.pace)
  else
    bot:add_script(self.params.frozen,
      { params = { seconds = can.seconds, pace = can.pace } })
  end
end

-- A ball goes in an arc to one place, whoever is there when it lands.
function Tower:fall(ball)
  local part = ball.age / BALL.seconds
  if part < 1.0 then
    ball.node.local_position = ball.from + (ball.goal - ball.from) * part
      + vec3(0.0, 0.0, 4.0 * BALL.height * part * (1.0 - part))
    return
  end
  if ball.is_done then
    return
  end
  ball.is_done = true
  for _, thing in THINGS:all() do
    if vector.magnitude(thing.local_position - ball.goal) < ball.blast then
      thing:tell("hit", { harm = ball.harm })
    end
  end
  self:say("blast", { place = ball.goal, radius = ball.blast })
end

function Tower:shoot(can, target)
  local kind, size = self.params.kind, SIZES[self.state.level]
  local from = self.node.local_position + vec3(0.0, 0.0, LOOKS[kind].top * size)
  local shot = { kind = kind, age = 0.0, harm = can.harm, blast = can.blast, can = can,
    target = target, from = from, goal = from }
  if kind == "cannon" then
    -- To where the bot is when the ball lands.
    local bot = target.state
    shot.goal = target.local_position + bot.ahead * (bot.speed * bot.pace * BALL.seconds)
    local way = shot.goal - from
    self.aim = math.atan2(way.x, -way.y)
  end
  shot.node = scene:create("Shot", {
    parent = self.node.parent,
    local_position = from,
    local_scale = vector.one * (if kind == "cannon" then 0.42 else 0.26) * size,
    geometry = "icosphere",
    material = if kind == "cannon" then self.params.ball
      elseif kind == "frost" then self.params.snow
      else self.params.spark,
  })
  shot.node.casts_shadows = false
  shot.node:attach_point_light({ color_rgb = LOOKS[kind].color,
    luminous_flux_lm = 220.0, range = 4.0, casts_shadows = false })
  table.insert(self.shots, shot)
end

function Tower:on_fixed_scene_mutation()
  if not self.is_playing then
    return
  end
  local kind = self.params.kind
  if not self.light then
    self.light = self.head:attach_point_light({ color_rgb = LOOKS[kind].color,
      luminous_flux_lm = 0.0, range = 8.0, casts_shadows = false })
  end
  for index = #self.shots, 1, -1 do
    if self.shots[index].is_done then
      scene:destroy(self.shots[index].node)
      table.remove(self.shots, index)
    end
  end
  if self.pause <= 0.0 and self.age > RISE_SECONDS then
    local can = ABILITIES[kind][self.state.level]
    local targets, count = self:find_targets(kind, can.reach, can.shots or 1)
    for index = 1, count do
      self:shoot(can, targets[index].node)
    end
    if count > 0 then
      self.pause = can.pause
    end
  end
end

return Tower
