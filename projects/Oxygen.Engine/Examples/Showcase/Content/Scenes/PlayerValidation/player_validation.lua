-- The reference scene for checks of the player and its remote control. Nothing
-- moves on its own, and everything that answers to a key or to the mouse logs
-- one line that begins with `[validation]`, so a check can compare exactly.
-- README.md beside this file says what each part is for.

local script = oxygen.script {
  params = {
    front_camera = oxygen.param.node {
      description = "Camera the scene starts with" },
    side_camera = oxygen.param.node {
      description = "Camera that the camera key goes to" },
    turner = oxygen.param.node {
      description = "Turns by the same angle in every simulated frame" },
    marker = oxygen.param.node {
      description = "Follows the mouse, and grows with the wheel" },
    play_context = oxygen.param.asset { kind = "input_mapping_context",
      description = "Active while playing" },
    menu_context = oxygen.param.asset { kind = "input_mapping_context",
      description = "Active while the menu is open. No key has used it before" },
    change_camera = oxygen.param.asset { kind = "input_action",
      description = "Goes to the other camera" },
    open_menu = oxygen.param.asset { kind = "input_action",
      description = "Opens the menu" },
    close_menu = oxygen.param.asset { kind = "input_action",
      description = "Closes the menu" },
    turn = oxygen.param.asset { kind = "input_action",
      description = "Starts and stops the turning cube" },
    left_button = oxygen.param.asset { kind = "input_action",
      description = "Left mouse button" },
    middle_button = oxygen.param.asset { kind = "input_action",
      description = "Middle mouse button" },
    drag = oxygen.param.asset { kind = "input_action",
      description = "Mouse movement while the right button is held" },
    wheel = oxygen.param.asset { kind = "input_action",
      description = "Mouse wheel" },
  },
}

local input = oxygen.input
local log = oxygen.log
local omath = oxygen.math
local scene = oxygen.scene

-- One round takes exactly this many simulated frames. The angle comes from the
-- count, not from a sum, so the picture after a round is the one before it.
local FRAMES_PER_ROUND = 120
local METRES_PER_PIXEL = 0.01
local MARKER_PLACE = omath.vec3(0.0, 0.0, 2.6)
local MARKER_SIZE = 0.4
local GROWTH_PER_NOTCH = 0.25

local function say(text)
  log.info("[validation] " .. text)
end

local function on_pressed(action, handler)
  input.on_action(action, input.edges.triggered, handler)
end

local function place_marker(self)
  local size = MARKER_SIZE * (1.0 + GROWTH_PER_NOTCH * self.notches)
  self.params.marker:set_local_position(omath.vec3(
    MARKER_PLACE.x + self.drag_x * METRES_PER_PIXEL, MARKER_PLACE.y,
    MARKER_PLACE.z - self.drag_y * METRES_PER_PIXEL))
  self.params.marker:set_local_scale(omath.vec3(size, size, size))
end

local function change_camera(self)
  self.is_at_side = not self.is_at_side
  local camera = self.is_at_side and self.params.side_camera
    or self.params.front_camera
  if scene.set_active_camera(camera) then
    say("camera " .. camera:get_name())
  end
end

local function set_menu(self, open)
  local from = open and self.params.play_context or self.params.menu_context
  local to = open and self.params.menu_context or self.params.play_context
  input.deactivate_context(from)
  if input.activate_context(to) then
    say(open and "menu open" or "menu closed")
  end
end

function script.on_start(self)
  self.is_at_side = false
  self.is_turning = false
  self.turned_frames = 0
  self.drag_x, self.drag_y, self.notches = 0.0, 0.0, 0.0
  place_marker(self)

  on_pressed(self.params.change_camera, function() change_camera(self) end)
  on_pressed(self.params.open_menu, function() set_menu(self, true) end)
  on_pressed(self.params.close_menu, function() set_menu(self, false) end)
  on_pressed(self.params.turn, function()
    self.is_turning = not self.is_turning
    say(self.is_turning and "turning" or "not turning")
  end)
  on_pressed(self.params.left_button, function() say("left button") end)
  on_pressed(self.params.middle_button, function() say("middle button") end)
  say("ready")
end

function script.on_gameplay(self, _dt_seconds)
  if self.is_turning then
    self.turned_frames = (self.turned_frames + 1) % FRAMES_PER_ROUND
    self.params.turner:set_local_rotation(omath.quat_from_euler_xyz(0.0, 0.0,
      self.turned_frames * 2.0 * math.pi / FRAMES_PER_ROUND))
  end

  local drag = input.value(self.params.drag)
  if drag ~= nil and (drag.x ~= 0.0 or drag.y ~= 0.0) then
    self.drag_x, self.drag_y = self.drag_x + drag.x, self.drag_y + drag.y
    place_marker(self)
    say(string.format("drag %g %g", drag.x, drag.y))
  end

  local wheel = input.value(self.params.wheel)
  if wheel ~= nil and wheel ~= 0.0 then
    self.notches = self.notches + wheel
    place_marker(self)
    say(string.format("wheel %g", wheel))
  end
end

return script
