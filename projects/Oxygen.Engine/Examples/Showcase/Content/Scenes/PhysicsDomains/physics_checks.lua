-- Shows and checks the order in which scene, scripts and physics see each other's
-- work. Each station has a lamp: yellow until it was checked, then green or red.
-- Results are logged as `[physics-checks] PASS|FAIL`.

local script = oxygen.script {
  params = {
    lift = oxygen.param.node { description = "Kinematic platform that carries a crate" },
    lift_lamp = oxygen.param.node {},
    shelf_post = oxygen.param.node { description = "Static post that gets a shelf" },
    shelf_plank = oxygen.param.node { description = "What is seen of the shelf" },
    shelf_lamp = oxygen.param.node {},
    first_body = oxygen.param.node {
      description = "Gets its body from the script in the first frame" },
    first_lamp = oxygen.param.node {},
    sun = oxygen.param.node { description = "The sun" },
    sun_arm = oxygen.param.node { description = "Turned node that can carry the sun" },
    root = oxygen.param.node { description = "Where the sun is otherwise" },
    post_a = oxygen.param.node { description = "First parent of the parcel" },
    post_b = oxygen.param.node { description = "Second one, turned and twice as large" },
    parcel = oxygen.param.node { description = "Moved and handed over in the same frame" },
    parcel_lamp = oxygen.param.node {},
    twins = oxygen.param.node { description = "Has two scripts" },
    twins_lamp = oxygen.param.node {},
    teleported_lift = oxygen.param.node {
      description = "Kinematic platform that is teleported" },
    bystander = oxygen.param.node {
      description = "Crate halfway between the two places of that platform" },
    teleport_lamp = oxygen.param.node {},
    passed = oxygen.param.asset { kind = "material" },
    failed = oxygen.param.asset { kind = "material" },
    turn_sun = oxygen.param.asset { kind = "input_action",
      description = "Hangs the sun on its arm, or takes it off" },
    hand_over = oxygen.param.asset { kind = "input_action",
      description = "Hands the parcel to the other post" },
  },
}

local input = oxygen.input
local log = oxygen.log
local physics = oxygen.physics
local scene = oxygen.scene
local vec3 = oxygen.math.vec3
local rotate_vec3 = oxygen.math.rotate_vec3

local TAG = "[physics-checks] "
local LAMP_SURFACE = "146b1397-c3e0-bc20-fce3-c55e470b4086"
local MOVED = 0.002

local LIFT_WARM_UP_SECONDS = 2.0
local LIFT_SAMPLES = 120
local SHELF_AT_SECONDS = 3.0
local HAND_OVER_AT_SECONDS = 4.0
local REMOVE_SCRIPT_AT_SECONDS = 9.0
local TELEPORT_AFTER_SECONDS = 2.0
local TELEPORTS_TO_CHECK = 4

local time = 0.0
--- Fixed steps since the last turn in gameplay.
local steps = 0

local function report(self, lamp, ok, what)
  if ok then
    log.info(TAG .. "PASS " .. what)
  else
    log.error(TAG .. "FAIL " .. what)
  end
  lamp:renderable_set_material_override(LAMP_SURFACE,
    oxygen.assets.get_material(ok and self.params.passed or self.params.failed))
end

local function distance(a, b)
  local d = a - b
  return math.sqrt(d.x * d.x + d.y * d.y + d.z * d.z)
end

-- The lift ---------------------------------------------------------------------

-- The script writes the place of the node in one frame. The next step brings the
-- body there, so after exactly one step it is at the place of the frame before.
local function follow(target_node, path)
  return { node = target_node, path = path, time = 0.0, samples = 0, late = 0,
    largest = 0.0, last = nil, reported = false }
end

local function move_on(follower, body, dt)
  follower.time = follower.time + dt
  if body ~= nil and follower.last ~= nil and steps == 1
    and follower.time > LIFT_WARM_UP_SECONDS and follower.samples < LIFT_SAMPLES then
    local off = distance(body:get_position(), follower.last)
    follower.samples = follower.samples + 1
    follower.largest = math.max(follower.largest, off)
    if off > MOVED then
      follower.late = follower.late + 1
    end
  end
  follower.last = follower.path(follower.time)
  follower.node:set_local_position(follower.last)
end

--- True once, when enough was seen.
local function is_done(follower)
  if follower.reported or follower.samples < LIFT_SAMPLES then
    return false
  end
  follower.reported = true
  return true
end

local lift = nil
local first = nil
local first_handle = nil

-- The shelf --------------------------------------------------------------------

local shelf = { shape = nil, added = nil, top = vec3(0.0, 0.0, 0.0),
  reported = false }

local function update_shelf(self)
  if shelf.reported then
    return
  end
  if shelf.added ~= nil then
    if steps == 0 then
      return
    end
    shelf.reported = true
    local hit = physics.query.raycast({
      origin = shelf.top + vec3(0.0, 0.0, 3.0),
      direction = vec3(0.0, 0.0, -1.0),
      max_distance = 10.0,
    })
    local height = hit and hit.position.z or -1.0
    report(self, self.params.shelf_lamp,
      math.abs(height - shelf.top.z) < 0.01,
      string.format("a shape that is added in scene mutation is there after the "
        .. "next step (hit at z=%.3f, shelf at z=%.3f)", height, shelf.top.z))
  elseif shelf.shape == nil and time > SHELF_AT_SECONDS then
    shelf.shape = physics.shape.create({ type = "box",
      half_extents = vec3(1.0, 0.5, 0.1) })
  end
end

local function add_shelf(self)
  if shelf.shape == nil or shelf.added ~= nil then
    return
  end
  local post = physics.body.get(self.params.shelf_post)
  if post == nil then
    return
  end
  local offset = vec3(1.0, 0.0, 1.1)
  shelf.top = self.params.shelf_post:get_local_position() + offset
    + vec3(0.0, 0.0, 0.1)
  shelf.added = post:add_shape(shelf.shape, offset) or false
  self.params.shelf_plank:renderable_set_visibility_override(LAMP_SURFACE, true)
end

-- The parcel -------------------------------------------------------------------

local parcel = { on_a = true, wanted = false, expected = nil, count = 0,
  largest = 0.0 }

local function hand_over(self)
  if not parcel.wanted then
    return
  end
  parcel.wanted = false
  local from = parcel.on_a and self.params.post_a or self.params.post_b
  local to = parcel.on_a and self.params.post_b or self.params.post_a
  local beside = vec3(parcel.on_a and -1.2 or 0.0, 0.0, 0.9)
  parcel.expected = from:get_world_position()
    + rotate_vec3(from:get_world_rotation(), beside * from:get_world_scale())

  -- Moved below the old parent, and given to the new one in the same frame.
  self.params.parcel:set_local_position(beside)
  scene.reparent(self.params.parcel, to, true)
  parcel.on_a = not parcel.on_a
end

local function check_parcel(self)
  if parcel.expected == nil then
    return
  end
  local place = self.params.parcel:get_world_position()
  if place == nil then
    return
  end
  local off = distance(place, parcel.expected)
  parcel.expected = nil
  parcel.count = parcel.count + 1
  parcel.largest = math.max(parcel.largest, off)
  report(self, self.params.parcel_lamp, parcel.largest < MOVED,
    string.format("a node that is moved and gets another parent in the same frame "
      .. "keeps its place (handed over %d times, off by %.4f m)", parcel.count,
      parcel.largest))
end

-- The twins --------------------------------------------------------------------

local twins = { removed_at = nil, before = 0, place = nil, rotation = nil,
  reported = false }

local function remove_script(self)
  if twins.removed_at ~= nil then
    return
  end
  local slots = self.params.twins:scripting_slots()
  twins.before = #slots
  self.params.twins:scripting_remove_slot(slots[1])
  twins.removed_at = time
end

local function check_twins(self)
  if twins.removed_at == nil or twins.reported then
    return
  end
  local since = time - twins.removed_at
  if since > 0.5 and twins.place == nil then
    twins.place = self.params.twins:get_local_position()
    twins.rotation = self.params.twins:get_local_rotation()
  elseif since > 0.75 then
    twins.reported = true
    local rotation = self.params.twins:get_local_rotation()
    local turns = math.abs(rotation.z - twins.rotation.z)
      + math.abs(rotation.w - twins.rotation.w) > 0.01
    local lifts = distance(self.params.twins:get_local_position(),
      twins.place) > 0.01
    report(self, self.params.twins_lamp,
      twins.before == 2 and turns ~= lifts,
      string.format("the second script goes on when the first is removed "
        .. "(turns: %s, lifts: %s)", tostring(turns), tostring(lifts)))
  end
end

-- The teleported lift ----------------------------------------------------------

-- It goes from one side of a crate to the other. In the same frame it is moved to
-- the crate first, which must not count.
local teleport = { places = { vec3(10.0, 14.0, 0.3), vec3(18.0, 14.0, 0.3) },
  at = 1, next = TELEPORT_AFTER_SECONDS, waits = false, count = 0, off = 0.0,
  speed = 0.0, bystander = nil, pushed = 0.0, reported = false }

local function check_teleport(self)
  local body = physics.body.get(self.params.teleported_lift)
  if body == nil then
    return
  end
  local nowhere = vec3(0.0, 0.0, 0.0)
  if teleport.waits and steps > 0 then
    teleport.waits = false
    teleport.count = teleport.count + 1
    teleport.off = math.max(teleport.off,
      distance(body:get_position(), teleport.places[teleport.at]))
    teleport.speed = math.max(teleport.speed,
      distance(body:get_linear_velocity(), nowhere))
  end
  local place = self.params.bystander:get_world_position()
  if teleport.bystander ~= nil then
    teleport.pushed = math.max(teleport.pushed,
      distance(place, teleport.bystander))
  end
  if teleport.count == TELEPORTS_TO_CHECK and not teleport.reported then
    teleport.reported = true
    report(self, self.params.teleport_lamp, teleport.off < MOVED
      and teleport.speed < MOVED and teleport.pushed < MOVED, string.format(
        "a teleported lift is there after the next step, at rest, and pushes "
          .. "nobody on the way (off by %.4f m, speed %.4f m/s, crate pushed %.4f m)",
        teleport.off, teleport.speed, teleport.pushed))
  end
  if time < teleport.next then
    return
  end
  teleport.next = time + TELEPORT_AFTER_SECONDS
  teleport.bystander = teleport.bystander or place
  teleport.at = 3 - teleport.at
  teleport.waits = true
  self.params.teleported_lift:set_local_position(teleport.bystander)
  self.params.teleported_lift:teleport(teleport.places[teleport.at])
end

-- Hooks ------------------------------------------------------------------------

function script.on_start(self)
  local params = self.params

  -- In the first frame of the scene, physics has to know it already.
  first_handle = physics.body.attach(params.first_body, {
    body_type = "kinematic",
    shape = { type = "box", half_extents = vec3(0.4, 0.4, 0.4) },
  })
  local center = params.first_body:get_local_position()
  first = follow(params.first_body, function(t)
    return center + vec3(math.cos(t * 2.0), math.sin(t * 2.0), 0.0)
  end)
  if first_handle == nil then
    first.reported = true
    report(self, params.first_lamp, false,
      "a script makes a body in the first frame of a scene")
  end

  local bottom = params.lift:get_local_position()
  lift = follow(params.lift, function(t)
    return bottom + vec3(0.0, 0.0, 1.5 * (1.0 - math.cos(t * 1.2)))
  end)

  self.params.shelf_plank:renderable_set_visibility_override(LAMP_SURFACE, false)

  input.on_action(params.turn_sun, input.edges.triggered, function()
    self.turn_sun = true
  end)
  input.on_action(params.hand_over, input.edges.triggered, function()
    parcel.wanted = true
  end)
end

function script.on_fixed_simulation(_self, _dt)
  steps = steps + 1
end

function script.on_gameplay(self, dt)
  local params = self.params
  local before = time
  time = time + dt

  if physics.body.get(params.lift) ~= nil then
    move_on(lift, physics.body.get(params.lift), dt)
    if is_done(lift) then
      report(self, params.lift_lamp, lift.late == 0, string.format(
        "the place that a script writes counts in the next step (%d of %d late, "
          .. "off by %.4f m at most)", lift.late, lift.samples, lift.largest))
    end
  end

  if first_handle ~= nil then
    move_on(first, first_handle, dt)
    if is_done(first) then
      report(self, params.first_lamp, first.late == 0, string.format(
        "a script makes a body in the first frame of a scene, and moves it "
          .. "(%d of %d late, off by %.4f m at most)", first.late, first.samples,
        first.largest))
    end
  end

  update_shelf(self)
  check_parcel(self)
  if before <= HAND_OVER_AT_SECONDS and time > HAND_OVER_AT_SECONDS then
    parcel.wanted = true
  end
  if before <= REMOVE_SCRIPT_AT_SECONDS and time > REMOVE_SCRIPT_AT_SECONDS then
    remove_script(self)
  end
  check_twins(self)
  check_teleport(self)
  steps = 0
end

function script.on_scene_mutation(self, _dt)
  add_shelf(self)
  hand_over(self)
  if self.turn_sun then
    self.turn_sun = false
    self.sun_on_arm = not self.sun_on_arm
    scene.reparent(self.params.sun,
      self.sun_on_arm and self.params.sun_arm or self.params.root, false)
    log.info(TAG .. "the sun "
      .. (self.sun_on_arm and "hangs on its arm" or "is off its arm"))
  end
end

return script
