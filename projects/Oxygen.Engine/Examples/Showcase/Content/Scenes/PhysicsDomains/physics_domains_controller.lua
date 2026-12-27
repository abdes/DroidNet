-- Drives the vehicle that owns this script. A pedal or the wheel is as far down
-- as its action says in this frame, so a key that is held keeps acting.

local script = oxygen.script {
  params = {
    drive = oxygen.param.asset { kind = "input_action",
      description = "Action that drives: x steers right, y goes forward" },
    brake = oxygen.param.asset { kind = "input_action",
      description = "Action that brakes" },
    hand_brake = oxygen.param.asset { kind = "input_action",
      description = "Action that pulls the hand brake" },
  },
}

local input = oxygen.input
local log = oxygen.log
local vehicle_api = oxygen.physics.vehicle

local TAG = "[vehicle] "
local LOG_INTERVAL_SECONDS = 1.0
local NO_DRIVE = oxygen.math.vec3(0.0, 0.0, 0.0)

local since_log = 0.0
local was_driven = false

local function pressed(action)
  return (action ~= nil and input.value(action)) or 0.0
end

function script.on_gameplay(self, dt)
  -- Without its physics, the scene has no vehicle to drive.
  local vehicle = vehicle_api.get_exact(self.node)
  if vehicle == nil then
    return
  end

  local params = self.params
  local drive = input.value(params.drive) or NO_DRIVE
  local control = {
    forward = math.clamp(drive.y, -1.0, 1.0),
    steering = math.clamp(drive.x, -1.0, 1.0),
    brake = pressed(params.brake),
    hand_brake = pressed(params.hand_brake),
  }
  if not vehicle_api.set_control_input(vehicle, control) then
    log.warn(TAG .. "the vehicle refused its controls")
    return
  end

  local driven = control.forward ~= 0.0 or control.steering ~= 0.0
    or control.brake ~= 0.0 or control.hand_brake ~= 0.0
  since_log = since_log + dt
  if driven ~= was_driven or (driven and since_log >= LOG_INTERVAL_SECONDS) then
    since_log = 0.0
    local state = vehicle_api.get_state(vehicle)
    if state ~= nil then
      local place = self.node:get_local_position()
      log.info(string.format(
        "%sforward=%.0f steering=%.0f brake=%.0f hand_brake=%.0f speed=%.2f "
          .. "grounded=%s at=(%.2f, %.2f, %.2f)",
        TAG, control.forward, control.steering, control.brake,
        control.hand_brake, state.forward_speed_mps, tostring(state.grounded),
        place.x, place.y, place.z))
    end
  end
  was_driven = driven
end

return script
