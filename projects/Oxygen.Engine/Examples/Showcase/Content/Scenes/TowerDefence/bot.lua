-- A bot walks from the cave to the lighthouse. Each has this script, and is a copy
-- of the one bot that stands in the scene: `scene:copy` brings its body, its
-- lantern and its script, and the script starts anew.
--
-- The game keeps a record of each bot in `_G.td.bots`, by its node. Towers read
-- where it is, and hurt it there.

local Bot = oxygen.script {
  params = {
    shell = oxygen.param.asset { kind = "material",
      description = "What its body wears. A sneaky one hides all that came with it" },
    bar_good = oxygen.param.asset { kind = "material",
      description = "Its bar, while it is well" },
    bar_bad = oxygen.param.asset { kind = "material",
      description = "Its bar, when it is about to fall" },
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

-- Its record, which the game makes when it sends the bot out.
function Bot:record()
  return _G.td and _G.td.bots[self.node]
end

function Bot:walk(record, dt)
  local td = _G.td
  record.along += record.speed * record.pace * dt
  local place, ahead = td.on_path(record.along)
  local step = record.along * STRIDE / self.size + self.phase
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
  if record.along >= td.path_length then
    record.has_arrived = true
  end
end

-- All of it lights up, however many parts it has, and less in each frame. What it
-- wears stays as it is.
function Bot:flash(record, dt)
  if record.is_hit then
    record.is_hit = false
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
function Bot:sneak(record)
  local is_hidden = record.is_sneaky and record.health == record.full_health
  if is_hidden ~= self.is_hidden then
    self.is_hidden = is_hidden
    for _, material in record.body_materials do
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

function Bot:on_gameplay(dt)
  local record = self.is_playing and self:record()
  if not record then
    return
  end
  if record.health <= 0.0 then
    self:fall(dt)
    return
  end
  self:walk(record, dt)
  self:sneak(record)
  self:flash(record, dt)
  local punch = PUNCH * self.flash_left / FLASH_SECONDS
  self.node.local_scale = vector.one * (self.size * (1.0 + punch))
end

-- The bar floats over what the bot really takes up, so it is right for the giant.
function Bot:show_bar(record)
  local bounds = self.node.world_bounds
  if not bounds or record.health == record.full_health then
    return
  end
  local part = math.max(0.0, record.health / record.full_health)
  if not self.bar then
    self.bar = scene:create("Bar", { parent = self.node.parent, geometry = "cube",
      material = self.params.bar_good })
    self.bar.casts_shadows = false
  end
  if part < 0.4 and not self.is_weak then
    self.is_weak = true
    self.bar:surfaces().material = self.params.bar_bad
  end
  self.bar.local_position = vector.create(bounds.center.x, bounds.center.y,
    bounds.max.z + BAR.above)
  self.bar.local_rotation = turned(0.0, 0.0, _G.td.yaw or 0.0)
  self.bar.local_scale = vector.create(math.max(0.01, BAR.width * self.size * part),
    BAR.height, BAR.height)
end

function Bot:on_scene_mutation()
  local record = self.is_playing and self:record()
  if not record then
    return
  end
  local has_fallen = record.health <= 0.0
  if (has_fallen or record.has_arrived) and not self.is_over then
    self.is_over = true
    oxygen.events.emit(has_fallen and "td.fallen" or "td.arrived",
      { worth = record.worth, harm = record.harm, size = self.size,
        place = self.node.local_position })
    if self.bar then
      scene:destroy(self.bar)
    end
  end
  if not self.is_over then
    self:show_bar(record)
  elseif not has_fallen or self.fall_left >= FALL_SECONDS then
    _G.td.bots[self.node] = nil
    scene:destroy(self.node)
  end
end

return Bot
