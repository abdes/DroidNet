-- The rover, and the set of keys that drives it. Tab gets in and out: it is another
-- action in each set. While the set is on, it takes 1 from the machines for its light.
local Rover = oxygen.script {
  params = {
    driving = oxygen.param.asset { kind = "input_mapping_context",
      description = "The keys that count in the rover" },
    get_in = oxygen.param.asset { kind = "input_action" },
    get_out = oxygen.param.asset { kind = "input_action" },
    move = oxygen.param.asset { kind = "input_action", description = "Ahead and aside" },
    turn = oxygen.param.asset { kind = "input_action", description = "To the left is more" },
    brake = oxygen.param.asset { kind = "input_action", description = "Blocks the moving" },
    lights = oxygen.param.asset { kind = "input_action" },
    stop_light = oxygen.param.node { description = "Is seen while it brakes" },
    headlight = oxygen.param.node { description = "Its light" },
  },
}

local PACE, TURNING = 3.4, 2.2 -- metres and radians in a second
local FIELD = { x = 4.2, near = -4.2, far = -2.4 }

function Rover:on_start()
  self.angle = 0.0
end

function Rover:on_gameplay(dt)
  local params, place = self.params, self.node.local_position
  if params.get_in.was_triggered then
    params.driving:activate()
  elseif params.get_out.was_triggered then
    params.driving:deactivate()
  end
  if params.lights.was_triggered then
    params.headlight.visible = not params.headlight.visible
  end
  -- Nothing moves while the set is off: its actions give zero then.
  local move = params.move.value
  self.node.local_position = vector.create(
    math.clamp(place.x + PACE * move.x * dt, -FIELD.x, FIELD.x),
    math.clamp(place.y + PACE * move.y * dt, FIELD.near, FIELD.far), place.z)
  self.angle += TURNING * params.turn.value * dt
  self.node.local_rotation = oxygen.math.quat_from_euler_xyz(0.0, 0.0, self.angle)
  params.stop_light.visible = params.brake.is_ongoing
end

return Rover
