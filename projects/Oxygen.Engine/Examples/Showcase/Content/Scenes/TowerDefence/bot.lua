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
    flash = oxygen.param.asset { kind = "material",
      description = "What all of it wears for a moment when it is hit" },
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
local FLASH_SECONDS = 0.07
local FALL_SECONDS = 0.12
local PUNCH = 0.28 -- how much it swells when it is hit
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
  -- What it wears, to put it back after a flash, and what a sneaky one hides.
  self.wears, self.skin = {}, {}
  for _, surface in self.node:surfaces():all() do
    self.wears[surface] = surface.material
  end
  for _, material in self:record().body_materials do
    table.insert(self.skin, self.node:surfaces(material):all())
  end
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
  record.along += record.speed * dt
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

-- All of it lights up, however many parts it has, and gets back what it wore.
function Bot:flash(record, dt)
  if record.is_hit then
    record.is_hit = false
    self.flash_left = FLASH_SECONDS
    self.node:surfaces().material = self.params.flash
  elseif self.flash_left > 0.0 then
    self.flash_left -= dt
    if self.flash_left <= 0.0 then
      for surface, material in self.wears do
        surface.material = material
      end
    end
  end
end

-- Only the lantern gives a sneaky one away, until it is hit.
function Bot:sneak(record)
  local is_hidden = record.is_sneaky and record.health == record.full_health
  if is_hidden ~= self.is_hidden then
    self.is_hidden = is_hidden
    for _, surfaces in self.skin do
      for _, surface in surfaces do
        surface.visible = not is_hidden
      end
    end
  end
end

function Bot:on_gameplay(dt)
  local record = self.is_playing and self:record()
  if not record then
    return
  end
  if record.health > 0.0 then
    self:walk(record, dt)
    self:sneak(record)
  else
    -- It swells, all white, and bursts.
    self.fall_left += dt
    record.is_hit = true
    self.node.local_scale = vector.one * (self.size * (1.0 + 4.0 * self.fall_left))
  end
  self:flash(record, dt)
  if record.health > 0.0 then
    local punch = PUNCH * math.max(0.0, self.flash_left) / FLASH_SECONDS
    self.node.local_scale = vector.one * (self.size * (1.0 + punch))
  end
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
  self:show_bar(record)
  if record.has_arrived or self.fall_left >= FALL_SECONDS then
    _G.td.bots[self.node] = nil
    oxygen.events.emit(record.has_arrived and "td.arrived" or "td.fallen",
      { worth = record.worth, harm = record.harm, size = self.size,
        place = self.node.local_position })
    if self.bar then
      scene:destroy(self.bar)
    end
    scene:destroy(self.node)
  end
end

return Bot
