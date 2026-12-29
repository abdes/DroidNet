-- Applies the runtime surface and LOD overrides of the SurfaceOverrides scene,
-- checks every instance through the script API (the scene-authored rows
-- prove the cooked overrides reached the renderables), and drives the
-- playground row from the keyboard. Results are logged as `[surface-overrides] PASS|FAIL`.

local script = oxygen.script {
  params = {
    lamp_asset = oxygen.param.node { description = "Lamp with its asset defaults" },
    lamp_scene_material = oxygen.param.node {
      description = "Lamp whose shade material the scene overrides" },
    lamp_shade_hidden = oxygen.param.node {
      description = "Lamp whose shade the script hides" },
    lamp_metal_no_shadow = oxygen.param.node {
      description = "Lamp whose metal the script stops casting" },
    pot_asset = oxygen.param.node { description = "Pot with its asset defaults" },
    pot_scene_materials = oxygen.param.node {
      description = "Pot whose two materials the scene overrides" },
    pot_runtime = oxygen.param.node {
      description = "Pot the script recolours and partly hides" },
    pillar_asset = oxygen.param.node {
      description = "Pillar whose asset casts no shadow" },
    pillar_cast_override = oxygen.param.node {
      description = "Pillar the script makes cast" },
    ghost_asset = oxygen.param.node { description = "Ghost hidden by its asset" },
    ghost_visible_override = oxygen.param.node {
      description = "Ghost the script shows" },
    lod_asset = oxygen.param.node {
      description = "LOD chain with its asset distance policy" },
    lod_fixed = oxygen.param.node {
      description = "LOD chain fixed to its coarsest LOD" },
    lod_sse = oxygen.param.node {
      description = "LOD chain on a screen-space error policy" },
    lod_material = oxygen.param.node {
      description = "LOD chain with one material on every LOD" },
    lamp_scene_shade_hidden = oxygen.param.node {
      description = "Lamp whose shade the scene hides" },
    lamp_scene_metal_no_shadow = oxygen.param.node {
      description = "Lamp whose metal the scene stops casting" },
    pillar_scene_cast = oxygen.param.node {
      description = "Pillar the scene makes cast" },
    ghost_scene_visible = oxygen.param.node {
      description = "Ghost the scene shows" },
    lod_scene_fixed = oxygen.param.node {
      description = "LOD chain the scene fixes to its coarsest LOD" },
    lod_scene_sse = oxygen.param.node {
      description = "LOD chain on the scene's screen-space error policy" },
    play_lamp = oxygen.param.node { description = "Keyboard-driven lamp" },
    play_lod = oxygen.param.node { description = "Keyboard-driven LOD chain" },
    shade_red = oxygen.param.asset { kind = "material" },
    shade_blue = oxygen.param.asset { kind = "material" },
    pot_teal = oxygen.param.asset { kind = "material" },
    pot_gold = oxygen.param.asset { kind = "material" },
    lod_purple = oxygen.param.asset { kind = "material" },
    toggle_shade = oxygen.param.asset { kind = "input_action",
      description = "Shows or hides the playground lamp's shade" },
    toggle_metal_shadow = oxygen.param.asset { kind = "input_action",
      description = "Toggles the playground lamp's metal shadow" },
    cycle_shade_material = oxygen.param.asset { kind = "input_action",
      description = "Cycles the playground lamp's shade material" },
    cycle_lod_policy = oxygen.param.asset { kind = "input_action",
      description = "Cycles the playground LOD chain's policy" },
    reset_overrides = oxygen.param.asset { kind = "input_action",
      description = "Clears every playground override" },
  },
}

local assets = oxygen.assets
local input = oxygen.input
local log = oxygen.log

local TAG = "[surface-overrides] "

-- Surfaces of the cooked geometries, as their inventories declare them.
local LAMP_METAL = "fa69c0e7-0d49-bbe0-c326-2eefeb753eb2"
local LAMP_SHADE = "900483fa-f8e9-ef27-31f8-10f65dc21aec"
local POT_LIGHT = "149b275e-a889-4a9a-9ece-ec33c8ddcfa1"
local POT_DARK = "0e0b5e11-2d40-8258-4ed6-28d4b68ebae6"
local PILLAR = "48bdfd22-1873-48b5-8ae6-ef8495a77914"
local GHOST = "c55f1e5d-2d5e-4de8-8b90-c397e355db55"
local LOD_SURFACE = "cd681955-052b-4034-8b6f-0da3d3346b2a"

local SSE_POLICY = {
  kind = "screen_space_error",
  enter_finer_sse = { 120, 40 },
  exit_coarser_sse = { 100, 30 },
}
local PLAY_POLICIES = {
  { name = "own (distance)" },
  { name = "fixed LOD 1", policy = { kind = "fixed", index = 1 } },
  { name = "fixed LOD 2", policy = { kind = "fixed", index = 2 } },
  { name = "fixed LOD 3", policy = { kind = "fixed", index = 3 } },
  { name = "screen-space error", policy = SSE_POLICY },
}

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

-- The surface with this identity. The material that it wears would do too;
-- this scene shows what one surface can be told.
local function surface(node, id)
  for _, each in node:surfaces():all() do
    if each.id == id then
      return each
    end
  end
  error(TAG .. node.name .. " has no surface " .. id)
end

local function wears(node, id, material)
  return surface(node, id).material:guid() == material
end

local function expect_surface(name, node, id, visible, casts)
  local found = surface(node, id)
  check(found.visible == visible,
    string.format("%s visible=%s", name, tostring(visible)))
  check(found.casts_shadows == casts,
    string.format("%s casts_shadows=%s", name, tostring(casts)))
end

local function expect_material(name, node, id, material)
  check(wears(node, id, material), name .. " uses its override material")
end

-- Static rows ----------------------------------------------------------------

local function apply_static_overrides(p)
  surface(p.lamp_shade_hidden, LAMP_SHADE).visible = false
  surface(p.lamp_metal_no_shadow, LAMP_METAL).casts_shadows = false
  surface(p.pot_runtime, POT_DARK).material = p.pot_teal
  surface(p.pot_runtime, POT_LIGHT).visible = false
  surface(p.pillar_cast_override, PILLAR).casts_shadows = true
  surface(p.ghost_visible_override, GHOST).visible = true
  p.lod_fixed.lod_policy = { kind = "fixed", index = 3 }
  p.lod_sse.lod_policy = SSE_POLICY
  surface(p.lod_material, LOD_SURFACE).material = p.lod_purple
end

local function validate_static(p)
  expect_surface("Lamp_Asset metal", p.lamp_asset, LAMP_METAL, true, true)
  expect_surface("Lamp_Asset shade", p.lamp_asset, LAMP_SHADE, true, true)
  check(not wears(p.lamp_asset, LAMP_SHADE, p.shade_red),
    "Lamp_Asset shade keeps its asset material")
  expect_material("Lamp_SceneMaterial shade", p.lamp_scene_material, LAMP_SHADE,
    p.shade_red)
  expect_surface("Lamp_ShadeHidden shade", p.lamp_shade_hidden, LAMP_SHADE,
    false, false)
  expect_surface("Lamp_ShadeHidden metal", p.lamp_shade_hidden, LAMP_METAL,
    true, true)
  expect_surface("Lamp_MetalNoShadow metal", p.lamp_metal_no_shadow,
    LAMP_METAL, true, false)
  expect_surface("Lamp_MetalNoShadow shade", p.lamp_metal_no_shadow,
    LAMP_SHADE, true, true)

  check(not wears(p.pot_asset, POT_LIGHT, p.pot_teal),
    "Pot_Asset light wood keeps its asset material")
  expect_material("Pot_SceneMaterials light wood", p.pot_scene_materials, POT_LIGHT,
    p.pot_teal)
  expect_material("Pot_SceneMaterials dark wood", p.pot_scene_materials, POT_DARK,
    p.pot_gold)
  expect_material("Pot_Runtime dark wood", p.pot_runtime, POT_DARK,
    p.pot_teal)
  expect_surface("Pot_Runtime light wood", p.pot_runtime, POT_LIGHT, false,
    false)

  expect_surface("Pillar_Asset (asset: no shadow)", p.pillar_asset, PILLAR, true,
    false)
  expect_surface("Pillar_CastOverride", p.pillar_cast_override, PILLAR, true, true)
  expect_surface("Ghost_Asset (asset: hidden)", p.ghost_asset, GHOST, false, false)
  expect_surface("Ghost_VisibleOverride", p.ghost_visible_override, GHOST, true,
    true)

  local asset_policy = p.lod_asset.lod_policy
  check(asset_policy ~= nil and asset_policy.kind == "distance"
      and #asset_policy.thresholds == 2 and asset_policy.thresholds[1] == 14,
    "Lod_Asset uses its asset distance policy")
  local fixed = p.lod_fixed.lod_policy
  check(fixed ~= nil and fixed.kind == "fixed" and fixed.index == 3,
    "Lod_Fixed2 policy is fixed LOD 3")
  local sse = p.lod_sse.lod_policy
  check(sse ~= nil and sse.kind == "screen_space_error"
      and sse.enter_finer_sse[1] == 120,
    "Lod_ScreenSpaceError policy is the override")
  expect_material("Lod_Material", p.lod_material, LOD_SURFACE, p.lod_purple)
end

-- The same overrides as the static rows, authored in the scene: they arrive
-- through the cooked override table, before the script runs.
local function validate_scene_authored(p)
  expect_surface("Lamp_SceneShadeHidden shade", p.lamp_scene_shade_hidden,
    LAMP_SHADE, false, false)
  expect_surface("Lamp_SceneShadeHidden metal", p.lamp_scene_shade_hidden,
    LAMP_METAL, true, true)
  expect_surface("Lamp_SceneMetalNoShadow metal", p.lamp_scene_metal_no_shadow,
    LAMP_METAL, true, false)
  expect_surface("Pillar_SceneCast", p.pillar_scene_cast, PILLAR, true, true)
  expect_surface("Ghost_SceneVisible", p.ghost_scene_visible, GHOST, true, true)
  local fixed = p.lod_scene_fixed.lod_policy
  check(fixed ~= nil and fixed.kind == "fixed" and fixed.index == 3,
    "Lod_SceneFixed policy is the scene's fixed LOD 3")
  local sse = p.lod_scene_sse.lod_policy
  check(sse ~= nil and sse.kind == "screen_space_error"
      and sse.enter_finer_sse[1] == 120 and sse.exit_coarser_sse[2] == 30,
    "Lod_SceneScreenSpaceError policy is the scene's")
end

-- Playground -----------------------------------------------------------------

local function apply_playground(self)
  local p = self.params
  local lamp = p.play_lamp
  local state = self.play
  local shade, metal = surface(lamp, LAMP_SHADE), surface(lamp, LAMP_METAL)
  -- How it was before the first key.
  local own = self.own or { shade = shade.material, lod_policy = p.play_lod.lod_policy }
  self.own = own
  shade.visible = not state.shade_hidden
  metal.casts_shadows = not state.metal_no_shadow
  local shade_materials = { own.shade, p.shade_red, p.shade_blue }
  shade.material = shade_materials[state.shade_material]
  local entry = PLAY_POLICIES[state.lod_policy]
  p.play_lod.lod_policy = entry.policy or own.lod_policy
  log.info(string.format(
    TAG .. "playground: shade %s, metal shadow %s, shade material %d, LOD %s",
    state.shade_hidden and "hidden" or "shown",
    state.metal_no_shadow and "off" or "on", state.shade_material, entry.name))
end

local function wire_input(self)
  local p = self.params
  local function on_pressed(action, handler)
    if action ~= nil then
      input.on_action(action, input.edges.triggered, function()
        handler(self.play)
        self.play_dirty = true
      end)
    end
  end
  on_pressed(p.toggle_shade, function(s) s.shade_hidden = not s.shade_hidden end)
  on_pressed(p.toggle_metal_shadow, function(s)
    s.metal_no_shadow = not s.metal_no_shadow
  end)
  on_pressed(p.cycle_shade_material, function(s)
    s.shade_material = s.shade_material % 3 + 1
  end)
  on_pressed(p.cycle_lod_policy, function(s)
    s.lod_policy = s.lod_policy % #PLAY_POLICIES + 1
  end)
  on_pressed(p.reset_overrides, function(s)
    s.shade_hidden = false
    s.metal_no_shadow = false
    s.shade_material = 1
    s.lod_policy = 1
  end)
end

function script.on_start(self)
  self.started = false
  self.play = {
    shade_hidden = false,
    metal_no_shadow = false,
    shade_material = 1,
    lod_policy = 1,
  }
  self.play_dirty = false
  wire_input(self)
  log.info(TAG .. "keys: 1 shade, 2 metal shadow, 3 shade material, "
    .. "4 LOD policy, 0 reset")
end

function script.on_scene_mutation(self, _dt_seconds)
  if not self.started then
    self.started = true
    validate_scene_authored(self.params)
    apply_static_overrides(self.params)
    validate_static(self.params)
    log.info(string.format(TAG .. "%d checks passed, %d failed", passed, failed))
  end
  if self.play_dirty then
    self.play_dirty = false
    apply_playground(self)
  end
end

return script
