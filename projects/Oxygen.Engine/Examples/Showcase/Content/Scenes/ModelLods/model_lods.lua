-- Shows the LOD groups the importer made of a model that states them with MSFT_lod
-- (left, blue lane) and of the same levels as named siblings (right, violet lane). An instance rides
-- each lane, away from the camera and back, on the imported policy. Beside each lane
-- stand one instance fixed to each LOD: green LOD 1, yellow LOD 2, red LOD 3.
--
-- At the start it checks the imported geometry through the renderable API: three LODs
-- that bind the file's two materials, and the imported policy. Results are logged as
-- `[model-lods] PASS|FAIL`.

local script = oxygen.script {
  params = {
    msft_lod1 = oxygen.param.node { description = "msft lod1" },
    msft_lod2 = oxygen.param.node { description = "msft lod2" },
    msft_lod3 = oxygen.param.node { description = "msft lod3" },
    msft_default = oxygen.param.node { description = "msft default" },
    msft_mat1 = oxygen.param.asset { kind = "material" },
    msft_mat2 = oxygen.param.asset { kind = "material" },
    named_lod1 = oxygen.param.node { description = "named lod1" },
    named_lod2 = oxygen.param.node { description = "named lod2" },
    named_lod3 = oxygen.param.node { description = "named lod3" },
    named_default = oxygen.param.node { description = "named default" },
    named_mat1 = oxygen.param.asset { kind = "material" },
    named_mat2 = oxygen.param.asset { kind = "material" },
    real_default = oxygen.param.node { description = "the real file" },
    real_mat1 = oxygen.param.asset { kind = "material" },
    real_mat2 = oxygen.param.asset { kind = "material" },
    color_lod1 = oxygen.param.asset { kind = "material" },
    color_lod2 = oxygen.param.asset { kind = "material" },
    color_lod3 = oxygen.param.asset { kind = "material" },
  },
}

local assets = oxygen.assets
local log = oxygen.log
local omath = oxygen.math

local TAG = "[model-lods] "
local LABELS = { "msft", "named" }
local CHECKED_LABELS = { "msft", "named", "real" }
local LANE_X = { msft = -6.0, named = 6.0 }
local LOD_COUNT = 3

-- The ride along the lane, in meters from the scene's origin.
local RIDE_NEAR_Y = -13.0
local RIDE_FAR_Y = 62.0
local RIDE_HOVER = 1.0
local RIDE_PERIOD_SECONDS = 16.0
local SPIN_RADIANS_PER_SECOND = 0.6

local passed = 0
local failed = 0

local function check(ok, what)
  if ok then
    passed = passed + 1
    log.info(TAG .. "PASS " .. what)
  else
    failed = failed + 1
    log.error(TAG .. "FAIL " .. what)
  end
end

local function guid_of(value)
  if value == nil or type(value) == "string" then
    return value
  end
  return value:guid()
end

local function fix_policies(p)
  for _, label in ipairs(LABELS) do
    for lod = 1, LOD_COUNT do
      local name = label .. "_lod" .. lod
      check(p[name]:renderable_set_lod_policy_override(
        { kind = "fixed", index = lod }), "fix " .. name)
    end
  end
end

-- Before any colour override: what the file's materials bind.
local function check_bindings(p)
  for _, label in ipairs(CHECKED_LABELS) do
    local node = p[label .. "_default"]
    for lod = 1, LOD_COUNT do
      for submesh, material in ipairs({ "mat1", "mat2" }) do
        local expected = guid_of(assets.get_material(p[label .. "_" .. material]))
        check(expected ~= nil
            and guid_of(node:renderable_resolve_submesh_material(lod, submesh))
              == expected,
          string.format("%s LOD %d submesh %d binds %s", label, lod, submesh,
            material))
      end
    end
    check(node:renderable_get_lod_policy().kind == "screen_space_error",
      label .. " has the imported LOD policy")
  end
end

-- Eases from the near end to the far end of the lane and back.
local function ride(self, dt)
  self.ride_seconds = self.ride_seconds + dt
  local phase = (self.ride_seconds / RIDE_PERIOD_SECONDS) * math.pi * 2.0
  local along = 0.5 - (0.5 * math.cos(phase))
  local y = RIDE_NEAR_Y + ((RIDE_FAR_Y - RIDE_NEAR_Y) * along)
  local spin = omath.quat_from_euler_xyz(0.0, 0.0,
    self.ride_seconds * SPIN_RADIANS_PER_SECOND)
  for _, label in ipairs(LABELS) do
    local node = self.params[label .. "_default"]
    node:set_local_position(omath.vec3(LANE_X[label], y, RIDE_HOVER))
    node:set_local_rotation(spin)
  end
end

-- Gives the instances that are fixed to a LOD its colour, on every surface.
local function color_fixed_lods(p)
  for _, label in ipairs(LABELS) do
    for lod = 1, LOD_COUNT do
      local node = p[label .. "_lod" .. lod]
      local color = assets.get_material(p["color_lod" .. lod])
      for _, surface in ipairs(node:renderable_get_surface_ids() or {}) do
        node:renderable_set_material_override(surface, color)
      end
    end
  end
end

function script.on_start(self)
  self.started = false
  self.ride_seconds = 0.0
  log.info(TAG .. "left, blue lane: MSFT_lod; right, violet lane: named "
    .. "siblings; green LOD 1, yellow LOD 2, red LOD 3")
end

function script.on_scene_mutation(self, dt_seconds)
  if not self.started then
    self.started = true
    check_bindings(self.params)
    fix_policies(self.params)
    color_fixed_lods(self.params)
    log.info(string.format(TAG .. "%d checks passed, %d failed", passed, failed))
  end
  ride(self, dt_seconds)
end

return script
