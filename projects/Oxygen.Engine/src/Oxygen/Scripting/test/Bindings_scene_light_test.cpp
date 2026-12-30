//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <Oxygen/Core/Meta/Scripting/ScriptCompileMode.h>
#include <Oxygen/Scripting/test/ScriptApiTest.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::scripting::test {

//! The lights are the first area of the script API that is generated. These
//! tests also hold what every generated function promises.
class SceneLightBindingsTest : public ScriptApiTest { };

//! What is not named has its usual value, and all of it can be read back.
NOLINT_TEST_F(SceneLightBindingsTest, AttachesAndReadsEachKind)
{
  RunScript(R"lua(
function on_scene_mutation()
  local node = oxygen.scene:create("Sun")
  assert(node.light == nil)
  local sun = node:attach_directional_light({
    intensity_lux = 1234,
    color_rgb = vector.create(1, 0.5, 0.25),
    shadow = { bias = 0.5, resolution_hint = "ultra" },
    atmosphere_light_slot = "primary",
    cascaded_shadows = { cascade_count = 2, split_mode = "manual_distances",
      cascade_distances = { 1, 2, 3, 4 } },
  })
  assert(sun and sun == node.light and sun.kind == "directional")
  assert(sun.intensity_lux == 1234)
  assert(sun.color_rgb == vector.create(1, 0.5, 0.25))
  assert(sun.shadow.bias == 0.5 and sun.shadow.resolution_hint == "ultra")
  assert(sun.shadow.contact_shadows == false, "usual value")
  assert(sun.atmosphere_light_slot == "primary")
  assert(sun.cascaded_shadows.cascade_count == 2)
  assert(sun.cascaded_shadows.split_mode == "manual_distances")
  assert(sun.cascaded_shadows.cascade_distances[4] == 4)
  assert(sun.range == nil, "a sun has no range")

  local lamp = oxygen.scene:create("Lamp")
  assert(lamp:attach_point_light().range == 10)
  assert(lamp.light.kind == "point" and lamp.light ~= sun)
  local second, why = lamp:attach_spot_light({})
  assert(second == nil and why == "NOT IMPLEMENTED YET #282")
  assert(lamp:detach_light() and lamp.light == nil and not lamp:detach_light())
  assert(lamp:attach_spot_light().kind == "spot")
end
)lua",
    RunIn::kSceneMutation);
}

//! A setting is set alone or with others. What is not named stays as it is,
//! also inside a table.
NOLINT_TEST_F(SceneLightBindingsTest, ChangesOnlyWhatIsNamed)
{
  RunScript(R"lua(
function on_scene_mutation()
  local node = oxygen.scene:create("Lamp")
  local lamp = node:attach_spot_light({ range = 7,
    shadow = { bias = 0.5, normal_bias = 0.25 } })
  lamp.luminous_flux_lm = 200
  lamp.shadow = { bias = 0.75 }
  assert(lamp.luminous_flux_lm == 200 and lamp.range == 7)
  assert(lamp.shadow.bias == 0.75 and lamp.shadow.normal_bias == 0.25)

  assert(lamp:set({ range = 8, shadow = { normal_bias = 0.5 } }))
  assert(lamp.luminous_flux_lm == 200 and lamp.range == 8)
  assert(lamp.shadow.bias == 0.75 and lamp.shadow.normal_bias == 0.5)

  -- What all lights have needs no question about the kind.
  local others = { oxygen.scene:create("Sun"):attach_directional_light(),
    oxygen.scene:create("Bulb"):attach_point_light(), lamp }
  for _, light in others do
    light.affects_world = false
    assert(light.affects_world == false)
  end
end
)lua",
    RunIn::kSceneMutation);
}

//! A mistake stops the script with the member, the setting and the reason, and
//! nothing has changed.
NOLINT_TEST_F(SceneLightBindingsTest, RefusesMistakes)
{
  RunScript(R"lua(
function on_scene_mutation()
  local lamp = oxygen.scene:create("Lamp"):attach_spot_light({ range = 7 })
  local function set(changes)
    return function() lamp:set(changes) end
  end

  refuses("Light:set: 'rang' is not a setting of LightSettings. Did you mean 'range'?",
    set({ rang = 5 }))
  refuses("'common' is not a setting of LightSettings", set({ common = {} }))
  refuses("'range' must be a number, and not string", set({ range = "5" }))
  refuses("'range' must be finite", set({ range = 0 / 0 }))
  refuses("'luminous_flux_lm' must be finite", set({ luminous_flux_lm = 1e300 }))
  refuses("'color_rgb' must be a vector, and not table", set({ color_rgb = { 1, 1, 1 } }))
  refuses("'casts_shadows' must be true or false", set({ casts_shadows = 1 }))
  refuses("'shadow.resolution_hint' must be one of \"low\", \"medium\", \"high\", \"ultra\", and not \"fast\"",
    set({ shadow = { resolution_hint = "fast" } }))
  refuses("'mobility' is not a setting of LightSettings", set({ mobility = "realtime" }))
  refuses("'shadow.bias' must be a number", set({ shadow = { bias = true } }))
  refuses("'shadow.blur' is not a setting of ShadowSettings", set({ shadow = { blur = 1 } }))
  refuses("'intensity_lux' is not a setting of SpotLightSettings", set({ intensity_lux = 5 }))
  refuses("'changes' must be a table, and not nil", function() lamp:set() end)
  refuses("'changes' must name each setting", set({ 5 }))
  refuses("Light:set: needs a colon: write ':set(...)' and not '.set(...)'", function() lamp.set({}, {}) end)
  refuses("SceneNode:attach_spot_light: 'rang' is not a setting of SpotLightSettings", function()
    oxygen.scene:create("Other"):attach_spot_light({ rang = 5 })
  end)

  local sun = oxygen.scene:create("Sun"):attach_directional_light()
  local function cascades(changes)
    return function() sun.cascaded_shadows = changes end
  end
  refuses("Light.cascaded_shadows: 'cascade_count' must be a whole number from 0 to 4294967295",
    cascades({ cascade_count = 1.5 }))
  refuses("'cascade_distances' must have 4 values, and not 2",
    cascades({ cascade_distances = { 1, 2 } }))
  refuses("'cascade_distances[3]' must be a number",
    cascades({ cascade_distances = { 1, 2, "3", 4 } }))
  assert(lamp.range == 7)
end
)lua",
    RunIn::kSceneMutation);
}

//! A name that a light does not have is never nil in silence, and a change that
//! would reach nothing is refused.
NOLINT_TEST_F(SceneLightBindingsTest, RefusesMistakesInProperties)
{
  RunScript(R"lua(
function on_scene_mutation()
  local lamp = oxygen.scene:create("Lamp"):attach_spot_light({ range = 7 })
  refuses("Light: 'rang' is not a member of it. Did you mean 'range'?",
    function() return lamp.rang end)
  refuses("Light: 'rang' is not a member of it", function() lamp.rang = 5 end)
  refuses("Light: 'number' is not a member of it", function() return lamp[1] end)
  refuses("Light: '__properties' is not a member", function() return lamp.__properties end)
  refuses("Light: 'set' can only be read", function() lamp.set = 5 end)
  refuses("Light: 'kind' can only be read", function() lamp.kind = "point" end)
  refuses("Light.range: must be a number, and not nil", function() lamp.range = nil end)
  refuses("Light.intensity_lux: 'intensity_lux' is not a setting of SpotLightSettings",
    function() lamp.intensity_lux = 5 end)
  refuses("readonly", function() lamp.shadow.bias = 1 end)
  refuses("SceneNode: 'light' can only be read", function()
    oxygen.scene:query("Lamp"):first().light = lamp
  end)
  assert(lamp.range == 7)
end
)lua",
    RunIn::kSceneMutation);
}

//! What only the engine knows is checked by the engine, for all settings
//! together, and is a mistake like any other.
NOLINT_TEST_F(SceneLightBindingsTest, RefusesWhatTheEngineRefuses)
{
  RunScript(R"lua(
function on_scene_mutation()
  local lamp = oxygen.scene:create("Lamp"):attach_spot_light({
    inner_cone_angle_radians = 0.2, outer_cone_angle_radians = 0.4 })
  refuses("Light:set: '", function()
    lamp:set({ luminous_flux_lm = 123, range = -1 })
  end)
  assert(lamp.luminous_flux_lm ~= 123, "taken in part")
  refuses("Light.inner_cone_angle_radians: 'cone_angles' is refused: ", function()
    lamp.inner_cone_angle_radians = 0.6
  end)
  assert(lamp:set({ inner_cone_angle_radians = 0.6, outer_cone_angle_radians = 0.8 }))
end
)lua",
    RunIn::kSceneMutation);
}

//! What depends on the scene is an answer of a method, with the reason, and the
//! script goes on. An assignment has no answer, so there is none for it.
NOLINT_TEST_F(SceneLightBindingsTest, AnswersWhatTheSceneDoesNotAllow)
{
  RunScript(R"lua(
function on_scene_mutation()
  local function create(...) return oxygen.scene:create(...) end
  assert(create("Sun"):attach_directional_light({ atmosphere_light_slot = "primary" }))
  local moon = create("Moon"):attach_directional_light({ atmosphere_light_slot = "secondary" })
  local is_done, why = moon:set({ affects_world = false, atmosphere_light_slot = "primary" })
  assert(is_done == false and why == "NOT IMPLEMENTED YET #282")
  assert(moon.atmosphere_light_slot == "secondary" and moon.affects_world)
  refuses("'atmosphere_light_slot' can only be read", function()
    moon.atmosphere_light_slot = "none"
  end)
  assert(moon:set({ atmosphere_light_slot = "none" }))
  assert(moon.atmosphere_light_slot == "none")
  assert(create("Mars"):attach_directional_light({ atmosphere_light_slot = "primary" }) == nil)
end
)lua",
    RunIn::kSceneMutation);
}

//! A handle of something that is gone answers as if nothing were there.
NOLINT_TEST_F(SceneLightBindingsTest, AnswersForWhatIsGone)
{
  RunScript(R"lua(
function on_scene_mutation()
  local node = oxygen.scene:create("Lamp")
  local lamp = node:attach_spot_light()
  assert(node:detach_light())
  assert(lamp.range == nil and lamp.kind == nil and lamp:set({ range = 5 }) == false)
  lamp.range = 5 -- nothing happens, and the script goes on
  local is_done, why = lamp:set({ range = 5 })
  assert(is_done == false and why == "NOT IMPLEMENTED YET #282")

  assert(node:attach_spot_light())
  assert(oxygen.scene:destroy(node))
  assert(node.light == nil and lamp.range == nil)
  assert(node:attach_spot_light() == nil and node:detach_light() == false)
  refuses("'rang' is not a setting", function() lamp:set({ rang = 5 }) end)
end
)lua",
    RunIn::kSceneMutation);
}

//! A light can be read in each phase, and changed only when the game may
//! change.
NOLINT_TEST_F(SceneLightBindingsTest, RefusesTheWrongPhase)
{
  RunScript(R"lua(
function on_frame_start()
  local node = oxygen.scene:query("Lantern"):first()
  assert(node.light == nil)
  refuses("SceneNode:attach_spot_light: not allowed in frame_start, only in "
    .. "fixed_simulation, fixed_scene_mutation, gameplay, scene_mutation",
    function() node:attach_spot_light() end)
end
)lua",
    RunIn::kFrameStart);
}

//! Scripts that are optimized have been tried, so nobody checks the phase.
//! What would harm the engine is still refused.
NOLINT_TEST_F(SceneLightBindingsTest, OptimizedScriptsAreNotToldThePhase)
{
  FakeEngine().ScriptCompilationService().SetCompileMode(
    core::meta::scripting::ScriptCompileMode::kOptimized);
  RunScript(R"lua(
function on_frame_start()
  local node = oxygen.scene:query("Lantern"):first()
  assert(node:attach_spot_light({ range = 5 }).range == 5)
  refuses("Light.range: must be a number", function() node.light.range = "5" end)
end
)lua",
    RunIn::kFrameStart);
}

} // namespace oxygen::scripting::test
