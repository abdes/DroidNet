-- The view of the player: a point on the ground, and a camera that looks at it
-- from a distance. Moving, turning and zooming only change what is wanted, and the
-- camera glides there. So it feels the same at any frame rate.
--
-- The scripts of this example share one table, `_G.td`, and this one keeps `yaw` in it.

local View = oxygen.script {
  params = {
    camera = oxygen.param.node { description = "The camera behind this node" },
    move = oxygen.param.asset { kind = "input_action",
      description = "Moves over the ground: WASD, or the arrows" },
    turn = oxygen.param.asset { kind = "input_action",
      description = "Turns around the point: Q and E" },
    look = oxygen.param.asset { kind = "input_action",
      description = "Turns and tilts: the mouse, with its right button" },
    drag = oxygen.param.asset { kind = "input_action",
      description = "Pulls the ground along: the mouse, with its middle button" },
    zoom = oxygen.param.asset { kind = "input_action",
      description = "Comes closer, or goes away: the wheel" },
    hurry = oxygen.param.asset { kind = "input_action",
      description = "Moves faster while it is held: Shift" },
    home = oxygen.param.asset { kind = "input_action",
      description = "Goes back to the first view: Home" },
  },
}

local input = oxygen.input
local turned = oxygen.math.quat_from_euler_xyz

local HOME = { x = 0.0, y = -1.0, yaw = 0.35, pitch = 0.72, distance = 41.0 }
local METRES_PER_SECOND = 0.75 -- for each metre of distance
local HURRY = 2.5
local RADIANS_PER_SECOND = 1.6
local RADIANS_PER_PIXEL = 0.005
local METRES_PER_PIXEL = 0.0016 -- for each metre of distance
local ZOOM_PER_NOTCH = 0.88
local PITCH = { least = 0.16, most = 1.45 }
local DISTANCE = { least = 5.0, most = 85.0 }
local REACH = { x = 27.0, y = 21.0 }
local GLIDE = 9.0 -- how much of the way is done in a second, as a rate
local DRIFT = 0.045 -- radians in a second, while nobody touches it

local function copy_of(view)
  return { x = view.x, y = view.y, yaw = view.yaw, pitch = view.pitch,
    distance = view.distance }
end

function View:on_start()
  self.wanted, self.now = copy_of(HOME), copy_of(HOME)
  self.is_touched = false
  if self.params.home then
    input.on_action(self.params.home, input.edges.triggered, function()
      self.wanted = copy_of(HOME)
      self.is_touched = false
    end)
  end
  self:place()
end

-- Moves the point: `right` and `ahead` are as the player sees them.
function View:shift(right, ahead)
  local sin, cos = math.sin(self.now.yaw), math.cos(self.now.yaw)
  local wanted = self.wanted
  wanted.x = math.clamp(wanted.x - right * cos + ahead * sin, -REACH.x, REACH.x)
  wanted.y = math.clamp(wanted.y - right * sin - ahead * cos, -REACH.y, REACH.y)
end

function View:listen(dt)
  local params, wanted = self.params, self.wanted
  local move = input.value(params.move)
  local turn = input.value(params.turn)
  local look = input.value(params.look)
  local drag = input.value(params.drag)
  local zoom = input.value(params.zoom)

  if type(move) == "vector" and (move.x ~= 0 or move.y ~= 0) then
    -- Two keys at once are not faster than one.
    local pace = METRES_PER_SECOND * wanted.distance * dt
      / math.max(1.0, math.sqrt(move.x * move.x + move.y * move.y))
    if input.value(params.hurry) == true then
      pace *= HURRY
    end
    self:shift(move.x * pace, move.y * pace)
    self.is_touched = true
  end
  if type(turn) == "number" and turn ~= 0 then
    wanted.yaw += turn * RADIANS_PER_SECOND * dt
    self.is_touched = true
  end
  if type(look) == "vector" and (look.x ~= 0 or look.y ~= 0) then
    wanted.yaw -= look.x * RADIANS_PER_PIXEL
    wanted.pitch += look.y * RADIANS_PER_PIXEL
    self.is_touched = true
  end
  if type(drag) == "vector" and (drag.x ~= 0 or drag.y ~= 0) then
    local scale = METRES_PER_PIXEL * wanted.distance
    self:shift(-drag.x * scale, drag.y * scale)
    self.is_touched = true
  end
  if type(zoom) == "number" and zoom ~= 0 then
    wanted.distance *= ZOOM_PER_NOTCH ^ zoom
    self.is_touched = true
  end
  wanted.pitch = math.clamp(wanted.pitch, PITCH.least, PITCH.most)
  wanted.distance = math.clamp(wanted.distance, DISTANCE.least, DISTANCE.most)
end

function View:place()
  local now = self.now
  self.node.local_position = vector.create(now.x, now.y, 0.0)
  self.node.local_rotation = turned(0.0, 0.0, now.yaw) * turned(now.pitch, 0.0, 0.0)
  self.params.camera.local_position = vector.create(0.0, now.distance, 0.0)
  self.params.camera.local_rotation = turned(0.0, 0.0, 0.0)
  local td = _G.td
  if td then
    td.yaw = now.yaw
  end
end

function View:on_gameplay(dt)
  self:listen(dt)
  if not self.is_touched then
    self.wanted.yaw += DRIFT * dt
  end
  local part = 1.0 - math.exp(-GLIDE * dt)
  for name, value in self.wanted do
    self.now[name] += (value - self.now[name]) * part
  end
  self:place()
end

return View
