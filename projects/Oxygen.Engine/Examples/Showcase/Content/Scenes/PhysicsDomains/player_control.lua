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

local assets = oxygen.assets
local input = oxygen.input
local log = oxygen.log

local TAG = "[player] "

local is_driving = false
local is_following = false
-- What was loaded stays loaded as long as somebody has it.
local loaded = {}

-- Activates the contexts of whoever is in control, and no other.
local function switch_contexts(params)
  local wanted = {
    [params.walking] = not is_driving,
    [params.driving] = is_driving,
    [params.following_on_foot] = is_following and not is_driving,
    [params.following_in_vehicle] = is_following and is_driving,
  }
  for context, active in wanted do
    if not active then
      input.deactivate_context(context)
    elseif not input.activate_context(context) then
      log.warn(TAG .. "a context is not loaded yet")
    end
  end
end

local function show_camera(params)
  local camera = params.viewing_camera
  if is_following then
    camera = is_driving and params.vehicle_camera or params.character_camera
  end
  oxygen.scene.set_active_camera(camera)
end

function script.on_start(self)
  local params = self.params
  for _, context in {
    params.driving, params.following_on_foot, params.following_in_vehicle,
  } do
    assets.load_input_mapping_context_async(context, function(asset)
      table.insert(loaded, asset)
    end)
  end

  local function change()
    switch_contexts(params)
    show_camera(params)
    log.info(TAG .. (is_driving and "drives" or "walks")
      .. (is_following and ", followed" or ", viewed from afar"))
  end

  input.on_action(params.change_control, input.edges.triggered, function()
    is_driving = not is_driving
    change()
  end)
  input.on_action(params.change_camera, input.edges.triggered, function()
    is_following = not is_following
    change()
  end)
end

return script
