-- Walks the character that owns this script. The game gives a character its whole
-- speed, so gravity and the jump are here. The character says what is left of the
-- speed after all that stopped it, and whether it stands.
--
-- This shows what a game has to write today, and is no example to follow. The
-- engine is to take it over: design/proposals/player-character.

local script = oxygen.script {
  params = {
    walk = oxygen.param.asset { kind = "input_action",
      description = "Action that walks: x to the right, y forward" },
    turn = oxygen.param.asset { kind = "input_action",
      description = "Action that turns to the left, or to the right when negative" },
    look = oxygen.param.asset { kind = "input_action",
      description = "Action that looks around: x turns the character" },
    heading = oxygen.param.node {
      description = "Node below the character that looks where it looks" },
    jump = oxygen.param.asset { kind = "input_action",
      description = "Action that jumps" },
    speed = oxygen.param.float { default = 3.0,
      description = "Metres in a second" },
    jump_speed = oxygen.param.float { default = 5.5,
      description = "Speed upwards when it jumps, in metres in a second" },
  },
}

local input = oxygen.input
local log = oxygen.log
local character_api = oxygen.physics.character
local vec3 = oxygen.math.vec3

local TAG = "[character] "
local GRAVITY = 9.81
local TURN_SPEED = 2.5
-- Of the mouse, as in `follow_view.lua`.
local SENSITIVITY = 0.004
local NOWHERE = vec3(0.0, 0.0, 0.0)

local heading = math.pi
local vertical_speed = 0.0
local standing = false
local wants_jump = false

-- The direction to walk: forward is where the character looks.
local function walk_direction(action)
  local walk = input.value(action)
  if walk == nil or (walk.x == 0.0 and walk.y == 0.0) then
    return NOWHERE
  end
  local axes = oxygen.conventions.node
  local direction = oxygen.math.rotate_vec3(
    oxygen.math.quat_from_euler_xyz(0.0, 0.0, heading),
    axes.right * walk.x + axes.forward * walk.y)
  -- Two keys together are not faster than one.
  return direction / math.max(math.sqrt(walk.x ^ 2 + walk.y ^ 2), 1.0)
end

function script.on_start(self)
  input.on_action(self.params.jump, input.edges.triggered, function()
    wants_jump = true
  end)
end

function script.on_gameplay(self, dt)
  local character = character_api.get(self.node)
  if character == nil or dt <= 0.0 then
    return
  end

  local look = input.value(self.params.look) or NOWHERE
  local turn = (input.value(self.params.turn) or 0.0) * TURN_SPEED * dt
    - look.x * SENSITIVITY
  if turn ~= 0.0 then
    heading = heading + turn
    self.params.heading:set_local_rotation(
      oxygen.math.quat_from_euler_xyz(0.0, 0.0, heading))
  end

  local jumps = wants_jump and standing
  wants_jump = false
  if jumps then
    vertical_speed = self.params.jump_speed
  else
    vertical_speed = vertical_speed - GRAVITY * dt
  end

  local walk = walk_direction(self.params.walk) * self.params.speed
  local moved = character:move(vec3(walk.x, walk.y, vertical_speed), jumps, dt)
  if moved == nil then
    return
  end

  if moved.is_grounded and not standing then
    log.info(string.format("%slands at z=%.2f with %.1f m/s", TAG,
      moved.position.z, -vertical_speed))
  elseif jumps then
    log.info(string.format("%sjumps from z=%.2f", TAG, moved.position.z))
  end
  standing = moved.is_grounded
  vertical_speed = standing and 0.0 or moved.velocity.z
end

return script
