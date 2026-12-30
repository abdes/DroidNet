-- A bot walks from the cave to the lighthouse. Each has this script, and is a copy
-- of the one bot that stands in the scene: `scene:copy` brings its body, its
-- lantern and its script, and the script starts anew.
--
-- Others see how it is in its `state`, and tell it what happens to it. What that means,
-- the bot decides. When it is over, it says so.

local Bot = oxygen.script {
  params = {
    path = oxygen.param.node { description = "Its children are the way" },
    shell = oxygen.param.asset { kind = "material",
      description = "What its body wears. A sneaky one hides all that came with it" },
    joint = oxygen.param.asset { kind = "material", description = "What its joints wear" },
    eye = oxygen.param.asset { kind = "material", description = "What its eyes wear" },
    bar_good = oxygen.param.asset { kind = "material",
      description = "Its bar, while it is well" },
    bar_bad = oxygen.param.asset { kind = "material",
      description = "Its bar, when it is about to fall" },
    health = oxygen.param.float { default = 5, min = 0 },
    speed = oxygen.param.float { default = 1.7, min = 0, unit = "m/s" },
    start = oxygen.param.float { default = 0, min = 0, unit = "m",
      description = "How far along the way it begins" },
    worth = oxygen.param.int { default = 12, description = "Gold for whoever stops it" },
    harm = oxygen.param.int { default = 1, description = "Lights that it puts out" },
    is_sneaky = oxygen.param.bool { default = false },
  },
  state = {
    health = oxygen.param.float { default = 5 },
    is_hidden = oxygen.param.bool { description = "Sneaky, and not hit yet" },
    along = oxygen.param.float { unit = "m", description = "How far along the way it is" },
    ahead = oxygen.param.vec3 { default = { 1, 0, 0 }, description = "Where it goes" },
    speed = oxygen.param.float { unit = "m/s" },
    pace = oxygen.param.float { default = 1, description = "How much of its speed it has" },
  },
  hears = {
    hit = { harm = oxygen.param.float {} },
    slow = { pace = oxygen.param.float {} },
  },
  says = {
    fallen = { worth = oxygen.param.int {}, size = oxygen.param.float {},
      place = oxygen.param.vec3 {} },
    arrived = { harm = oxygen.param.int {} },
  },
}

local scene = oxygen.scene
local turned = oxygen.math.quat_from_euler_xyz

local STRIDE = 7.5 -- how fast the legs swing, for each metre in a second
local SWING = 0.65
local FLASH_SECONDS = 0.14
local FLASH = vector.create(9.0, 4.0, 2.2)
local FALL_SECONDS = 0.45
local PUNCH = 0.28 -- how much it swells when it is hit
local HIDDEN = 0.12 -- how much is seen of a sneaky one
local BAR = { width = 0.9, height = 0.09, above = 0.28 }

function Bot:on_start()
  -- The one that the others are copied from only waits.
  local parent = self.node.parent
  self.is_playing = parent ~= nil and parent.name == "Field"
  local function part(name)
    return scene:query("**/" .. name):scope(self.node):first()
  end
  self.body, self.head = part("Body"), part("Head")
  self.left, self.right = part("LegLeft"), part("LegRight")
  self.arm = part("ArmRight")
  self.lantern = part("Lantern")
  if not self.is_playing then
    return
  end
  local params, state = self.params, self.state
  state.health, state.speed, state.along = params.health, params.speed, params.start
  self:read_path()
  -- Whoever turns the camera shows how, and the bar turns along.
  self.view = scene.active_camera:nearest_with("yaw")
  self.phase = math.random() * math.pi * 2.0
  self.flash_left, self.fall_left = 0.0, 0.0
  self.size = self.node.local_scale.x
  self.lantern:attach_point_light({
    color_rgb = vector.create(1.0, 0.62, 0.26),
    luminous_flux_lm = 420.0 * self.size,
    range = 5.0 * self.size,
    casts_shadows = false,
  })
end

-- The points of the way, and how far each is from the first.
function Bot:read_path()
  self.points, self.starts, self.length = {}, {}, 0.0
  local nodes = {}
  for _, node in scene:query("**"):scope(self.params.path):all() do
    if node.parent == self.params.path then
      table.insert(nodes, node)
    end
  end
  table.sort(nodes, function(a, b) return a.name < b.name end)
  for index, node in nodes do
    self.points[index], self.starts[index] = node.local_position, self.length
    if nodes[index + 1] then
      self.length += vector.magnitude(nodes[index + 1].local_position - self.points[index])
    end
  end
end

-- A place on the way, and where it goes from there.
function Bot:on_path(along)
  local points, index = self.points, 1
  while index < #points - 1 and self.starts[index + 1] <= along do
    index += 1
  end
  local ahead = vector.normalize(points[index + 1] - points[index])
  return points[index] + ahead * (along - self.starts[index]), ahead
end

function Bot:on_hit(hit)
  self.state.health = math.max(0.0, self.state.health - hit.harm)
  self.is_hit = true
end

function Bot:on_slow(slow)
  self.state.pace = slow.pace
end

function Bot:walk(dt)
  local state = self.state
  local along = state.along + state.speed * state.pace * dt
  local place, ahead = self:on_path(along)
  state.along, state.ahead = along, ahead
  local step = along * STRIDE / self.size + self.phase
  local swing = math.sin(step) * SWING
  self.node.local_position = place
    + vector.create(0.0, 0.0, math.abs(math.cos(step)) * 0.05 * self.size)
  -- Forward is -Y.
  local yaw = math.atan2(ahead.x, -ahead.y)
  self.yaw = self.yaw or yaw
  local away = (yaw - self.yaw + math.pi) % (2.0 * math.pi) - math.pi
  self.yaw += away * math.min(1.0, 6.0 * dt)
  self.node.local_rotation = turned(0.0, 0.0, self.yaw)
  self.left.local_rotation = turned(swing, 0.0, 0.0)
  self.right.local_rotation = turned(-swing, 0.0, 0.0)
  self.arm.local_rotation = turned(swing * 0.8, 0.0, 0.0)
  self.body.local_rotation = turned(0.0, math.sin(step) * 0.05, 0.0)
  self.head.local_rotation = turned(0.0, 0.0, math.sin(step * 0.31) * 0.35)
  self.has_arrived = along >= self.length
end

-- All of it lights up, however many parts it has, and less in each tick. What it
-- wears stays as it is.
function Bot:flash(dt)
  if self.is_hit then
    self.is_hit = false
    self.flash_left = FLASH_SECONDS
  elseif self.flash_left > 0.0 then
    self.flash_left = math.max(0.0, self.flash_left - dt)
  else
    return
  end
  self.node:surfaces().glow = FLASH * (self.flash_left / FLASH_SECONDS)
end

-- Until it is hit, a sneaky one is hardly seen, and its shadow does not give it away
-- either. Its lantern does.
function Bot:sneak()
  local params, state = self.params, self.state
  local is_hidden = params.is_sneaky and state.health == params.health
  if is_hidden ~= state.is_hidden then
    state.is_hidden = is_hidden
    for _, material in { params.shell, params.joint, params.eye } do
      local skin = self.node:surfaces(material)
      skin.opacity = if is_hidden then HIDDEN else 1.0
      skin.casts_shadows = not is_hidden
    end
  end
end

-- It swells, burns out and dissolves, with its shadow.
function Bot:fall(dt)
  self.fall_left = math.min(FALL_SECONDS, self.fall_left + dt)
  local left = 1.0 - self.fall_left / FALL_SECONDS
  local all = self.node:surfaces()
  all.glow, all.opacity = FLASH * left, left
  self.node.local_scale = vector.one * (self.size * (1.5 - 0.5 * left))
end

function Bot:on_fixed_simulation(dt)
  if not self.is_playing then
    return
  end
  if self.state.health <= 0.0 then
    self:fall(dt)
    return
  end
  self:walk(dt)
  self:sneak()
  self:flash(dt)
  local punch = PUNCH * self.flash_left / FLASH_SECONDS
  self.node.local_scale = vector.one * (self.size * (1.0 + punch))
end

-- The bar floats over what the bot really takes up, so it is right for the giant. It moves
-- in the tick, as the bot does, so the two go evenly together.
function Bot:show_bar()
  local bounds, here = self.node.world_bounds, self.node.world_position
  local part = self.state.health / self.params.health
  if not bounds or not here or part == 1.0 then
    return
  end
  -- Both are of the tick before, and the bot has gone on since.
  local top = self.node.local_position
    + vector.create(0.0, 0.0, bounds.max.z - here.z + BAR.above)
  if not self.bar then
    self.bar = scene:create("Bar", { parent = self.node.parent, geometry = "cube",
      material = self.params.bar_good, local_position = top })
    self.bar.casts_shadows = false
  end
  if part < 0.4 and not self.is_weak then
    self.is_weak = true
    self.bar:surfaces().material = self.params.bar_bad
  end
  self.bar.local_position = top
  self.bar.local_rotation = turned(0.0, 0.0, self.view.state.yaw)
  self.bar.local_scale = vector.create(math.max(0.01, BAR.width * self.size * part),
    BAR.height, BAR.height)
end

function Bot:on_fixed_scene_mutation()
  if not self.is_playing then
    return
  end
  local has_fallen = self.state.health <= 0.0
  if (has_fallen or self.has_arrived) and not self.is_over then
    self.is_over = true
    if has_fallen then
      self:say("fallen", { worth = self.params.worth, size = self.size,
        place = self.node.local_position })
    else
      self:say("arrived", { harm = self.params.harm })
    end
    if self.bar then
      scene:destroy(self.bar)
    end
  end
  if not self.is_over then
    self:show_bar()
  elseif not has_fallen or self.fall_left >= FALL_SECONDS then
    scene:destroy(self.node)
  end
end

return Bot
