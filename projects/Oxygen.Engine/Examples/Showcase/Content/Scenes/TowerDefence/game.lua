-- The game: waves of bots, gold, and what the player builds. It plays by itself until
-- somebody presses one of its keys.
--
-- What decides the game happens in the tick, in `on_fixed_scene_mutation`, because towers
-- and bots come and go there. So it is the same game at any number of pictures. What is
-- only seen happens in `on_scene_mutation`: the ghost, the line, the gold.
--
-- Nothing here goes through the parts of a bot or a tower. A script says what should
-- happen to the whole thing:
--
--   scene:copy(bot, { … })                 one more of them, alive
--   ghost:surfaces().material = green      all of it
--   tower:surfaces(stone).material = gold  only what came in stone
--   tower.outline = green                  a line around it, and nil for none
--   bot:add_script(entrance, { … })        it can do one more thing, for a while
--   tower:tell("improve", { … })          the tower knows what that means
--   field:on("fallen", …)                  whichever bot it was
--   use.was_triggered                      the player has clicked, and one tick sees it
--   building:activate()                    other keys count from now on

local Game = oxygen.script {
  params = {
    level = oxygen.param.string { default = "island", options = { "island", "city" },
      description = "Where it is played, see LEVELS" },
    bot = oxygen.param.node { description = "The bot that all others are copied from" },
    tower = oxygen.param.node { description = "The tower of sparks, for its copies" },
    cannon = oxygen.param.node { description = "The cannon, for its copies" },
    house = oxygen.param.node { description = "The lighthouse" },
    field = oxygen.param.node { description = "All that plays hangs here" },
    path = oxygen.param.node { description = "Its children are the way of the bots" },
    camera = oxygen.param.node { description = "What the player sees through" },
    trees = oxygen.param.node { description = "Its children are in the way" },
    ghost_good = oxygen.param.asset { kind = "material",
      description = "The ghost, where a tower can stand" },
    ghost_bad = oxygen.param.asset { kind = "material",
      description = "The ghost, where it cannot" },
    ghost_poor = oxygen.param.asset { kind = "material",
      description = "The ghost, when the gold is missing" },
    stone = oxygen.param.asset { kind = "material", description = "Stone of the tower" },
    roof = oxygen.param.asset { kind = "material", description = "Roof of the tower" },
    cannon_stone = oxygen.param.asset { kind = "material", description = "Stone of the cannon" },
    barrel = oxygen.param.asset { kind = "material", description = "Barrel of the cannon" },
    stripes = oxygen.param.asset { kind = "material",
      description = "The stripes of the lighthouse, which turn to gold" },
    gold = oxygen.param.asset { kind = "material",
      description = "What takes the place of the stone in a better tower, and coins" },
    flame = oxygen.param.asset { kind = "material", description = "The lights that are left" },
    ice = oxygen.param.asset { kind = "material", description = "Walls of a tower of frost" },
    snow = oxygen.param.asset { kind = "material", description = "Roof of the best one" },
    entrance = oxygen.param.asset { kind = "script",
      description = "What the first giant of a game does when he comes" },
    barrel_script = oxygen.param.asset { kind = "script",
      description = "What a barrel of powder does when it is hit" },
    powder = oxygen.param.asset { kind = "material", description = "What a barrel wears" },
    toggle_build = oxygen.param.asset { kind = "input_action",
      description = "Takes a new tower in the hand, or puts it back: B" },
    take_spark = oxygen.param.asset { kind = "input_action",
      description = "Takes a tower of sparks in the hand: 1" },
    take_cannon = oxygen.param.asset { kind = "input_action",
      description = "Takes a cannon in the hand: 2" },
    take_frost = oxygen.param.asset { kind = "input_action",
      description = "Takes a tower of frost in the hand: 3" },
    building = oxygen.param.asset { kind = "input_mapping_context",
      description = "The keys that count while there is a tower in the hand" },
    place = oxygen.param.asset { kind = "input_action",
      description = "Places the tower in the hand: left button, while building" },
    cancel = oxygen.param.asset { kind = "input_action",
      description = "Puts it back: Escape, while building" },
    use = oxygen.param.asset { kind = "input_action",
      description = "Makes the tower under the mouse better: left button" },
    more = oxygen.param.asset { kind = "input_action",
      description = "Held, there is another tower in the hand after each one: Shift" },
    sell = oxygen.param.asset { kind = "input_action",
      description = "Takes the tower under the mouse away for half its gold: X, held" },
    next_wave = oxygen.param.asset { kind = "input_action",
      description = "Does not wait for the next wave: N" },
    watch = oxygen.param.asset { kind = "input_action",
      description = "Lets the game play by itself again: P" },
  },
  state = {
    is_lost = oxygen.param.bool { description = "The last light is out" },
    is_golden = oxygen.param.bool { description = "All waves were stopped" },
  },
  says = { cheer = { count = oxygen.param.int { description = "How many fireworks" } } },
}

local scene, log = oxygen.scene, oxygen.log
local vec3 = vector.create

local CELL = 2.0
local LIGHTHOUSE = vec3(0.0, 0.5, 0.0)
local FREE = { path = 2.05, lighthouse = 3.6 }
-- What a tower costs, and each level after the first.
local COSTS = {
  spark = { 50, 80, 220 },
  cannon = { 90, 130, 340 },
  frost = { 70, 100, 260 },
}
local BEST = 3
local GOLD = { per_coin = 15, coins = 60, wave = 40, each_wave = 20 }
local COMBO = { seconds = 1.2, gold = 1, most = 8 }
local LIGHTS = 10
local LOST_SECONDS = 6.0
local WON_SECONDS = 2.5 -- to see the lighthouse turn to gold, before the cutscene
local SELL_SECONDS = 0.5 -- As in the input file.

-- What comes out of the cave.
local KINDS = {
  bot = { health = 5.0, speed = 1.7, worth = 12, harm = 1, size = 1.0 },
  runner = { health = 3.0, speed = 3.0, worth = 12, harm = 1, size = 0.75 },
  sneak = { health = 6.0, speed = 1.9, worth = 20, harm = 1, size = 1.0, is_sneaky = true },
  young_giant = { health = 130.0, speed = 1.5, worth = 80, harm = 3, size = 1.9, is_giant = true },
  giant = { health = 150.0, speed = 0.95, worth = 150, harm = 5, size = 2.7, is_giant = true },
}
-- In this color, a giant is seen behind the lighthouse, trees and towers.
local GIANT = vec3(1.0, 0.22, 0.08)
local GIANT_START = 1.6 -- so far from the end of the cave, his head is seen
-- The line around the tower under the mouse, by what a click does.
local BETTER, TOO_POOR, DONE = vec3(0.2, 1.0, 0.35), vec3(1.0, 0.15, 0.1), vec3(1.0, 0.75, 0.15)
local PAUSE = 5.0
local HARDER = { wave = 1.42, round = 4.5 }

-- What is different from one level to the next. `ground` is where towers can stand, and
-- `tree` how far from a tree, or a house. `barrels` stand beside the way, where no tower
-- can, and `plan` is where the game builds when it plays by itself.
local LEVELS = {
  island = {
    gold = 300,
    ground = { x = 27.0, y = 21.0, part = 0.84 },
    tree = 1.3,
    barrels = { vec3(-0.5, 13.6, 0.4), vec3(14.8, 6.2, 0.4), vec3(12.4, -8.1, 0.4),
      vec3(11.2, -9.3, 0.4), vec3(-5.3, -11.6, 0.4) },
    waves = {
      { { "bot", 9, 0.8 } },
      { { "bot", 14, 0.5 }, { "runner", 8, 0.4 } },
      { { "sneak", 8, 0.7 }, { "bot", 20, 0.4 }, { "young_giant", 1, 2.0 } },
      { { "runner", 26, 0.28 }, { "sneak", 12, 0.5 } },
      { { "bot", 20, 0.3 }, { "giant", 1, 2.0 }, { "runner", 20, 0.28 } },
      { { "giant", 3, 4.0 }, { "sneak", 18, 0.35 }, { "bot", 36, 0.22 } },
    },
    plan = {
      vec3(-10.0, 12.0, 0.0), vec3(-2.0, 12.0, 0.0), vec3(12.0, 6.0, 0.0),
      vec3(-10.0, -8.0, 0.0), vec3(6.0, -10.0, 0.0), vec3(6.0, 12.0, 0.0),
      vec3(14.0, -2.0, 0.0), vec3(-2.0, -10.0, 0.0), vec3(-10.0, 0.0, 0.0),
      vec3(4.0, 4.0, 0.0),
    },
  },
  city = {
    gold = 200,
    ground = { x = 34.0, y = 28.0, part = 0.9 },
    tree = 2.9,
    barrels = { vec3(-11.8, 16.0, 0.4), vec3(6.2, 14.0, 0.4), vec3(18.2, 1.0, 0.4),
      vec3(8.2, -11.0, 0.4), vec3(-16.2, -4.0, 0.4) },
    waves = {
      { { "bot", 16, 0.5 }, { "runner", 10, 0.35 } },
      { { "sneak", 12, 0.5 }, { "young_giant", 2, 3.0 }, { "bot", 18, 0.35 } },
      { { "runner", 34, 0.22 }, { "sneak", 14, 0.4 } },
      { { "young_giant", 4, 2.5 }, { "bot", 30, 0.25 }, { "giant", 1, 2.0 } },
      { { "giant", 4, 3.5 }, { "sneak", 24, 0.3 }, { "runner", 40, 0.18 }, { "giant", 2, 2.0 } },
    },
    plan = {
      vec3(-14.0, 12.0, 0.0), vec3(-8.0, 16.0, 0.0), vec3(6.0, 16.0, 0.0),
      vec3(18.0, 8.0, 0.0), vec3(12.0, -10.0, 0.0), vec3(-6.0, -12.0, 0.0),
      vec3(-16.0, -6.0, 0.0), vec3(-10.0, 4.0, 0.0), vec3(-6.0, -2.0, 0.0),
      vec3(4.0, 4.0, 0.0),
    },
  },
}
local PLAN_KINDS = { "spark", "frost", "cannon", "spark" }
local THINKING_SECONDS = 1.1

-- The path ---------------------------------------------------------------------

-- The children of a node. A scene is mostly flat, so there is no list of them.
function Game:children_of(node)
  local children = {}
  for _, each in scene:query("**"):scope(node):all() do
    if each.parent == node then
      table.insert(children, each)
    end
  end
  return children
end

function Game:read_path()
  local nodes = self:children_of(self.params.path)
  table.sort(nodes, function(one, other) return one.name < other.name end)
  self.points = {}
  for index, node in nodes do
    self.points[index] = node.local_position
  end
end

function Game:distance_to_path(place)
  local nearest = math.huge
  for index = 1, #self.points - 1 do
    local from, way = self.points[index], self.points[index + 1] - self.points[index]
    local part = math.clamp(vector.dot(place - from, way) / vector.dot(way, way), 0.0, 1.0)
    nearest = math.min(nearest, vector.magnitude(place - from - way * part))
  end
  return nearest
end

-- Building -----------------------------------------------------------------------

local function to_cell(place)
  return vec3(math.round(place.x / CELL) * CELL, math.round(place.y / CELL) * CELL, 0.0)
end

function Game:tower_at(cell)
  for _, node in self.towers do
    if vector.magnitude(node.local_position - cell) < 0.5 * CELL then
      return node
    end
  end
  return nil
end

function Game:is_free(cell)
  local ground = self.level.ground
  if self:distance_to_path(cell) < FREE.path
    or vector.magnitude(cell - LIGHTHOUSE) < FREE.lighthouse
    or vector.magnitude(vec3(cell.x / ground.x, cell.y / ground.y, 0.0)) > ground.part then
    return false
  end
  for _, tree in self.trees do
    if vector.magnitude(tree - cell) < self.level.tree then
      return false
    end
  end
  return self:tower_at(cell) == nil
end

-- The ghost is a tower like all others, in another material: green where it can
-- stand, red where it cannot, and golden when only the gold is missing.
function Game:show_ghost(cell, kind)
  for each, ghost in self.ghosts do
    ghost.visible = cell ~= nil and each == kind
  end
  if not cell then
    return
  end
  local params = self.params
  self.ghosts[kind].local_position = cell
  self.ghosts[kind]:surfaces().material = if not self:is_free(cell) then params.ghost_bad
    elseif self.gold < COSTS[kind][1] then params.ghost_poor
    else params.ghost_good
end

function Game:build(cell, kind)
  local cost = COSTS[kind][1]
  if not self:is_free(cell) or self.gold < cost then
    return false
  end
  local original = if kind == "cannon" then self.params.cannon else self.params.tower
  local tower = scene:copy(original, { parent = self.params.field,
    local_position = cell, visible = true })
  if tower then
    self.gold -= cost
    table.insert(self.towers, tower)
    self.kinds[tower] = kind
    local params = tower:scripts()[1].params
    params.kind, params.worth = kind, cost
    if kind == "frost" then
      tower:surfaces(self.params.stone).material = self.params.ice
    end
  end
  return tower ~= nil
end

-- What the next level costs, or nil for the best.
function Game:cost_of_better(tower)
  return COSTS[self.kinds[tower]][tower.state.level + 1]
end

-- First its stone turns to gold, then its roof or barrel to fire. All the rest stays
-- as it is.
function Game:make_better(tower)
  local cost = self:cost_of_better(tower)
  if not cost or self.gold < cost then
    return false
  end
  self.gold -= cost
  local coat = self.coats[self.kinds[tower]]
  if tower.state.level + 1 < BEST then
    tower:surfaces(coat.walls).material = self.params.gold
  else
    tower:surfaces(coat.top).material = coat.best
  end
  tower:tell("improve", { cost = cost })
  return true
end

function Game:sell(tower)
  self.gold += tower.state.worth // 2
  self.kinds[tower] = nil
  table.remove(self.towers, table.find(self.towers, tower))
  scene:destroy(tower)
end

-- Where the ray under the mouse meets the ground, and which tower it goes through. In the
-- tick, the ray is that of the player's click, whoever turns the camera now.
function Game:look_under_mouse()
  local ray = oxygen.input.mouse.ray
  if not ray then
    return nil, nil
  end
  local nearest, tower = math.huge, nil
  for _, node in self.towers do
    local bounds = node.world_bounds
    if bounds then
      local along = self:enter(ray, bounds)
      if along and along < nearest then
        nearest, tower = along, node
      end
    end
  end
  return ray:hit_plane(vector.zero, vec3(0.0, 0.0, 1.0)), tower
end

-- How far along the ray it goes into the box, or nil when it goes past it.
function Game:enter(ray, bounds)
  local first, last = 0.0, math.huge
  for _, axis in { "x", "y", "z" } do
    local from, step = ray.origin[axis], ray.direction[axis]
    local a, b = (bounds.min[axis] - from) / step, (bounds.max[axis] - from) / step
    first, last = math.max(first, math.min(a, b)), math.min(last, math.max(a, b))
  end
  return if first <= last then first else nil
end

-- A line goes around the tower under the mouse. It is green when a click makes the tower
-- better, red when the gold is missing, and golden when it is the best already. While the
-- key for selling is held, the line is red and the tower dissolves.
function Game:point_at(tower)
  local pointed = self.pointed
  if pointed and pointed ~= tower and pointed:is_alive() then
    pointed.outline = nil
    pointed:surfaces().opacity = 1.0
  end
  self.pointed = tower
  if tower then
    local cost, selling = self:cost_of_better(tower), self.selling
    tower.outline = if selling > 0.0 then TOO_POOR
      elseif not cost then DONE
      elseif self.gold < cost then TOO_POOR
      else BETTER
    tower:surfaces().opacity = 1.0 - 0.8 * selling
  end
end

-- How much of the time has gone by after which a tower is sold.
function Game:selling_part()
  local sell = self.params.sell
  local part = if sell.is_ongoing then sell.elapsed_seconds / SELL_SECONDS else 0.0
  -- The key is still down after it has sold one, and the next one is not meant.
  return if part < 1.0 then part else 0.0
end

-- What is left, to be counted without a word ----------------------------------------

function Game:make_counters()
  self.lights, self.coins = {}, {}
  for index = 1, LIGHTS do
    local angle = 2.0 * math.pi * index / LIGHTS
    local light = scene:create("Light", { parent = self.node, geometry = "sphere",
      local_position = LIGHTHOUSE + vec3(1.95 * math.cos(angle), 1.95 * math.sin(angle), 0.78),
      local_scale = vec3(0.2, 0.2, 0.3), material = self.params.flame })
    light:attach_point_light({ color_rgb = vec3(1.0, 0.6, 0.25), range = 3.0,
      luminous_flux_lm = 90.0, casts_shadows = false })
    self.lights[index] = light
  end
  for index = 1, GOLD.coins do
    local pile, height = (index - 1) // 10, (index - 1) % 10
    self.coins[index] = scene:create("Coin", { parent = self.node, geometry = "cylinder",
      local_position = vec3(0.4 + 0.62 * (pile % 2), -3.4 + 0.62 * (pile // 2), 0.05 + 0.1 * height),
      local_scale = vec3(0.52, 0.52, 0.085), material = self.params.gold })
  end
end

function Game:show_counters()
  for index, light in self.lights do
    light.visible = index <= self.lives
  end
  for index, coin in self.coins do
    coin.visible = index * GOLD.per_coin <= self.gold
  end
end

-- Waves -----------------------------------------------------------------------------

function Game:send(kind_name)
  local kind = KINDS[kind_name]
  -- It goes to its place itself. Until then it is not seen: the cave is dark.
  local bot = scene:copy(self.params.bot, { parent = self.params.field, name = kind_name,
    local_position = self.points[1], local_scale = vector.one * kind.size, visible = true })
  if not bot then
    return
  end
  self.bots += 1
  bot.silhouette = if kind.is_giant then GIANT else nil
  local params = bot:scripts()[1].params
  -- Each wave is harder than the one before, and each round much more.
  params.health = kind.health * HARDER.wave ^ (self.wave - 1) * HARDER.round ^ self.round
  params.speed = kind.speed * (0.92 + 0.16 * math.random())
  params.worth, params.harm = kind.worth, kind.harm
  params.is_sneaky = kind.is_sneaky == true
  if kind.is_giant and not self.has_met_giant then
    self.has_met_giant = true
    params.start = GIANT_START
    bot:add_script(self.params.entrance, { params = {
      camera = self.params.camera, field = self.params.field, game = self.node,
      fire = self.params.flame,
    } })
  end
end

-- Those that went up are there again in the next wave.
function Game:place_barrels()
  for index, place in self.level.barrels do
    local barrel = self.barrels[index]
    if not barrel or not barrel:is_alive() then
      barrel = scene:create("Barrel", { parent = self.params.field, geometry = "cylinder",
        local_position = place, local_scale = vec3(0.5, 0.5, 0.8), material = self.params.powder })
      if barrel then
        barrel:add_script(self.params.barrel_script)
      end
      self.barrels[index] = barrel
    end
  end
end

function Game:begin_wave()
  self.wave += 1
  if self.wave > #self.level.waves then
    self.wave, self.round = 1, self.round + 1
  end
  self.queue = {}
  for _, group in self.level.waves[self.wave] do
    for _ = 1, group[2] do
      table.insert(self.queue, { kind = group[1], pause = group[3] })
    end
  end
  self:place_barrels()
  log.info(string.format("[tower-defence] wave %d of round %d: %d bots", self.wave,
    self.round + 1, #self.queue))
end

-- A wave is over: there is gold, a light comes back, and it is time to be happy. After
-- the last one, the lighthouse turns to gold, and its beam burns bots.
function Game:finish_wave()
  self.gold += GOLD.wave + GOLD.each_wave * self.wave
  self.lives = math.min(LIGHTS, self.lives + 1)
  local is_last = self.wave == #self.level.waves
  if is_last and not self.state.is_golden then
    self.state.is_golden = true
    self:paint_stripes(self.params.gold)
    log.info("[tower-defence] the lighthouse is golden")
    if not self.is_watching then
      self.won_left = WON_SECONDS
    end
  end
  self:say("cheer", { count = if is_last then 16 else 2 + self.wave })
end

-- The next scene of the game is a cutscene, and has the fireworks.
function Game:celebrate(dt)
  if self.won_left <= 0.0 then
    return
  end
  self.won_left -= dt
  if self.won_left <= 0.0 then
    oxygen.game:won({ gold = self.gold, hearts = self.lives })
  end
end

function Game:paint_stripes(material)
  for _, stripe in self.stripes do
    stripe.material = material
  end
end

function Game:run_waves(dt)
  self.combo_left -= dt
  self.pause -= dt
  if self.pause > 0.0 then
    return
  end
  local next_bot = table.remove(self.queue, 1)
  if next_bot then
    self:send(next_bot.kind)
    self.pause = next_bot.pause
  elseif self.bots == 0 then
    if self.wave > 0 then
      self:finish_wave()
    end
    self.pause = PAUSE
    self:begin_wave()
  end
end

-- Playing by itself -------------------------------------------------------------------

-- What it builds next, and where. Nothing when all stand.
function Game:next_of_plan()
  return self.level.plan[self.next_in_plan], PLAN_KINDS[(self.next_in_plan - 1) % #PLAN_KINDS + 1]
end

-- The first tower for which there is enough gold gets better.
function Game:make_one_better()
  for _, tower in self.towers do
    if self:make_better(tower) then
      return true
    end
  end
  return false
end

-- It thinks for a moment, and builds at the next place in its plan. When all stand, it
-- makes them better.
function Game:watch(dt)
  self.thinking -= dt
  local goal, kind = self:next_of_plan()
  if not goal then
    if self.thinking <= 0.0 then
      self.thinking = THINKING_SECONDS
      self:make_one_better()
    end
    return
  end
  -- After the first few, it also makes one better now and then.
  if self.next_in_plan > 4 and self.next_in_plan ~= self.last_better and self.thinking <= 0.0
    and self:make_one_better() then
    self.last_better, self.thinking = self.next_in_plan, THINKING_SECONDS
  elseif self.gold < COSTS[kind][1] then
    self.thinking = THINKING_SECONDS
  elseif self.thinking <= 0.0 then
    self:build(goal, kind)
    self.ghost_from, self.next_in_plan = goal, self.next_in_plan + 1
    self.thinking = THINKING_SECONDS
  end
end

-- The ghost glides to the next place.
function Game:show_plan()
  local goal, kind = self:next_of_plan()
  if not goal or self.gold < COSTS[kind][1] then
    self:show_ghost(nil)
    return
  end
  local part = math.clamp(1.0 - self.thinking / THINKING_SECONDS, 0.0, 1.0)
  part = part * part * (3.0 - 2.0 * part)
  self:show_ghost(to_cell(self.ghost_from + (goal - self.ghost_from) * part), kind)
end

-- Takes a tower in the hand, or puts it back. Building has its own keys: a click places
-- the tower then, and makes none better.
function Game:hold(kind)
  self.is_building = kind ~= nil
  if kind then
    self.kind = kind
    self.params.building:activate()
  else
    self.params.building:deactivate()
  end
end

-- What the player aims at: a cell for the tower in the hand, or a tower.
function Game:aim()
  local ground, tower = self:look_under_mouse()
  if self.is_building then
    return if ground then to_cell(ground) else nil, nil
  end
  -- A tower behind a panel is not meant.
  return nil, if oxygen.input.mouse.is_over_ui then nil else tower
end

function Game:play()
  local params = self.params
  -- The picture shows this too. In a game that is watched, it is where the player aimed
  -- then, and not where the mouse is now.
  self.cell, self.tower = self:aim()
  self.selling = self:selling_part()
  local cell, tower = self.cell, self.tower
  if cell and params.place.was_triggered then
    if self:build(cell, self.kind) and not params.more.is_ongoing then
      self:hold(nil)
    end
  elseif tower and params.use.was_triggered then
    self:make_better(tower)
  elseif tower and params.sell.was_triggered then
    self:sell(tower)
  end
end

function Game:show_aim()
  self:show_ghost(self.cell, self.kind)
  self:point_at(if self.tower and self.tower:is_alive() then self.tower else nil)
end

-- The whole -----------------------------------------------------------------------------

function Game:begin()
  for _, node in self:children_of(self.params.field) do
    scene:destroy(node)
  end
  self.towers, self.kinds, self.barrels, self.bots = {}, {}, {}, 0
  self.state.is_lost, self.state.is_golden = false, false
  self.has_met_giant = false
  -- What was left on the level before comes along.
  local brought = oxygen.game.brought
  self.gold = self.level.gold + (brought.gold or 0)
  self.lives = math.max(3, brought.hearts or LIGHTS)
  self.won_left = nil
  self.wave, self.round, self.queue, self.pause = 0, 0, {}, 3.0
  self.next_in_plan, self.thinking, self.last_better = 1, 1.5, 0
  self.combo, self.combo_left = 0, 0.0
  self:paint_stripes(self.params.stripes)
  self.ghost_from = vec3(-18.0, 4.0, 0.0)
end

-- What the player has just pressed. It is asked where towers can be made, so what they
-- want happens in the same tick.
function Game:hear()
  local params = self.params
  for _, key in self.keys do
    if self.is_watching and key.was_triggered then
      -- The first key begins a new game, whichever it is.
      self.is_watching = false
      self:begin()
      self.pause = PAUSE
      log.info("[tower-defence] the player takes over")
    end
  end
  if params.toggle_build.was_triggered then
    self:hold(if self.is_building then nil else self.kind)
  elseif params.take_spark.was_triggered then
    self:hold("spark")
  elseif params.take_cannon.was_triggered then
    self:hold("cannon")
  elseif params.take_frost.was_triggered then
    self:hold("frost")
  elseif params.cancel.was_triggered then
    self:hold(nil)
  elseif params.next_wave.was_triggered then
    self.pause = 0.0
  elseif params.watch.was_triggered then
    self.is_watching = true
    self:hold(nil)
    log.info("[tower-defence] it plays by itself")
  end
end

function Game:listen()
  -- Bots that fall one right after the other are worth more and more.
  self.params.field:on("fallen", function(bot)
    self.bots = math.max(0, self.bots - 1)
    self.combo = if self.combo_left > 0.0 then math.min(COMBO.most, self.combo + 1) else 0
    self.combo_left = COMBO.seconds
    self.gold += bot.worth + COMBO.gold * self.combo
  end)
  self.params.field:on("arrived", function(bot)
    self.bots = math.max(0, self.bots - 1)
    self.lives = math.max(0, self.lives - bot.harm)
    if self.lives == 0 and not self.state.is_lost then
      self.state.is_lost, self.lost_left = true, LOST_SECONDS
      log.info("[tower-defence] the lighthouse is lost")
    end
  end)
end

function Game:on_start()
  self.towers, self.kinds, self.barrels, self.bots = {}, {}, {}, 0
  self.level = LEVELS[self.params.level]
  self:read_path()
  self.trees = {}
  for index, tree in self:children_of(self.params.trees) do
    self.trees[index] = tree.local_position
  end
  self.stripes = self.params.house:surfaces(self.params.stripes):all()
  self.lost_left, self.selling = 0.0, 0.0
  -- Whoever has won a level goes on playing. Otherwise it plays by itself.
  self.is_watching = oxygen.game.brought.gold == nil
  self.is_building, self.kind = false, "spark"
  self.is_ready = false
  local params = self.params
  self.keys = { params.toggle_build, params.take_spark, params.take_cannon,
    params.take_frost, params.use, params.sell, params.next_wave }
  -- What gets another material when a tower becomes better.
  self.coats = {
    spark = { walls = params.stone, top = params.roof, best = params.flame },
    cannon = { walls = params.cannon_stone, top = params.barrel, best = params.flame },
    frost = { walls = params.ice, top = params.roof, best = params.snow },
  }
  self:listen()
end

function Game:make_things()
  self.ghosts = {
    spark = scene:copy(self.params.tower, { name = "Ghost", parent = self.node, visible = false }),
    cannon = scene:copy(self.params.cannon, { name = "Ghost", parent = self.node, visible = false }),
    frost = scene:copy(self.params.tower, { name = "Ghost", parent = self.node, visible = false }),
  }
  for _, ghost in self.ghosts do
    ghost.casts_shadows = false
  end
  self:make_counters()
end

function Game:on_fixed_scene_mutation(dt)
  if not self.is_ready then
    self.is_ready = true
    self:make_things()
    self:begin()
  end
  self:hear()
  if self.state.is_lost then
    self.lost_left -= dt
    if self.lost_left <= 0.0 then
      self:begin()
    end
    return
  end
  if self.won_left then
    self:celebrate(dt)
  else
    self:run_waves(dt)
  end
  if self.is_watching then
    self:watch(dt)
  else
    self:play()
  end
end

function Game:on_scene_mutation()
  if self.state.is_lost then
    self:show_ghost(nil)
    self:point_at(nil)
  elseif self.is_watching then
    self:show_plan()
    self:point_at(nil)
  else
    self:show_aim()
  end
  self:show_counters()
end

return Game
