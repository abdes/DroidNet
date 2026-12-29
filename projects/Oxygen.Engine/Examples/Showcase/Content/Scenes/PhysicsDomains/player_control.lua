-- Decides what the player controls, and through which camera the scene is seen.
-- The keys belong to input contexts: whoever is in control has its context
-- active, so the same key can mean another thing on foot and in the vehicle.
--
-- This shows what a game has to write today, and is no example to follow. The
-- engine is to take it over: design/proposals/player-character.

local script = oxygen.script {
  params = {
    walking = oxygen.param.asset { kind = "input_mapping_context",
      description = "Keys on foot. The scene starts with them" },
    driving = oxygen.param.asset { kind = "input_mapping_context",
      description = "Keys in the vehicle" },
    following_on_foot = oxygen.param.asset { kind = "input_mapping_context",
      description = "Mouse, while the camera follows the character" },
    following_in_vehicle = oxygen.param.asset { kind = "input_mapping_context",
      description = "Mouse, while the camera follows the vehicle" },
    change_control = oxygen.param.asset { kind = "input_action",
      description = "Action that takes the wheel, or goes back to walking" },
    change_camera = oxygen.param.asset { kind = "input_action",
      description = "Action that follows the player, or views the scene" },
    viewing_camera = oxygen.param.node {
      description = "The camera that shows the whole scene" },
    character_camera = oxygen.param.node {
      description = "The camera that hangs on the character" },
    vehicle_camera = oxygen.param.node {
      description = "The camera that hangs on the vehicle" },
  },
}

local log = oxygen.log

local TAG = "[player] "

local is_driving = false
local is_following = false

-- Activates the contexts of whoever is in control, and no other.
local function switch_contexts(params)
  local wanted = {
    [params.walking] = not is_driving,
    [params.driving] = is_driving,
    [params.following_on_foot] = is_following and not is_driving,
    [params.following_in_vehicle] = is_following and is_driving,
  }
  for context, active in wanted do
    local ok, why
    if active then
      ok, why = context:activate()
    else
      ok, why = context:deactivate()
    end
    if not ok then
      log.warn(TAG .. why)
    end
  end
end

local function show_camera(params)
  local camera = params.viewing_camera
  if is_following then
    camera = is_driving and params.vehicle_camera or params.character_camera
  end
  oxygen.scene:set_active_camera(camera)
end

function script.on_start(self)
  local params = self.params
  local function change()
    switch_contexts(params)
    show_camera(params)
    log.info(TAG .. (is_driving and "drives" or "walks")
      .. (is_following and ", followed" or ", viewed from afar"))
  end

  params.change_control:on("triggered", function()
    is_driving = not is_driving
    change()
  end)
  params.change_camera:on("triggered", function()
    is_following = not is_following
    change()
  end)
end

return script
