//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "ScriptApiTest.h"
#include "ScriptingModule_slot_helpers.h"
#include <fmt/format.h>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Content/IAssetLoader.h>
#include <Oxygen/Content/test/Fakes/StubAssetLoader.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/PakFormat_render.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::scripting::test {

namespace {

  class SceneAppearanceTest : public ScriptApiTest { };

  NOLINT_TEST_F(SceneAppearanceTest, NodeShowsAFormOrAGeometry)
  {
    RunScript(R"lua(
function on_scene_mutation()
  local ball = oxygen.scene:create("Ball")
  assert(ball.geometry == nil and ball.lod_count == 0 and ball.lod_policy == nil)
  assert(ball.world_bounds == nil)

  ball.geometry = "sphere"
  assert(ball.geometry ~= nil and ball.lod_count == 1)
  ball.geometry = oxygen.assets.create_procedural_geometry("cube")
  assert(ball.geometry:type_name() == "GeometryAsset")

  refuses("SceneNode.geometry: must be a form or a geometry, and not \"spere\". Did you mean \"sphere\"?",
    function() ball.geometry = "spere" end)
  refuses("SceneNode.geometry: must be", function() ball.geometry = 1 end)
  refuses("SceneNode.geometry: must be",
    function() ball.geometry = oxygen.assets.create_default_material() end)
  refuses("is a geometry that is not loaded",
    function() ball.geometry = "01234567-89ab-cdef-0123-456789abcdef" end)
  assert(ball.geometry ~= nil, "a mistake changes nothing")

  ball.geometry = nil
  assert(ball.geometry == nil)
end
)lua",
      RunIn::kSceneMutation);
  }

  //! A bot is hit, frozen and beaten, while it wears what its author gave it.
  NOLINT_TEST_F(SceneAppearanceTest, EffectsLieOnTopOfWhatItWears)
  {
    RunScript(R"lua(
function on_scene_mutation()
  local scene = oxygen.scene
  local paint = oxygen.assets.create_debug_material()
  local bot = scene:create("Bot", { geometry = "cube", material = paint })
  local head = scene:create("Head", { parent = bot, geometry = "sphere" })
  local shell = bot:surfaces(paint):all()[1]
  local face = head:surfaces():all()[1]
  assert(shell.tint == vector.one and shell.glow == vector.zero and shell.opacity == 1)

  bot:surfaces().tint = vector.create(0.25, 0.5, 1)
  bot:surfaces(paint).glow = vector.create(2, 2, 2)
  assert(shell.tint == vector.create(0.25, 0.5, 1) and face.tint == shell.tint)
  assert(shell.glow == vector.create(2, 2, 2) and face.glow == vector.zero)
  assert(shell.material:guid() == paint:guid(), "nothing is taken away")

  shell.material = oxygen.assets.create_default_material()
  shell.opacity = 0.5
  assert(shell.tint == vector.create(0.25, 0.5, 1) and shell.opacity == 0.5)
  assert(face.opacity == 1)

  refuses("Surface.tint: each part must be from 0 to 1",
    function() shell.tint = vector.create(2, 0, 0) end)
  refuses("Surface.glow: each part must be 0 or more",
    function() shell.glow = vector.create(-1, 0, 0) end)
  refuses("Surface.opacity: must be from 0 to 1",
    function() shell.opacity = 1.01 end)
  refuses("opacity: must be from 0 to 1",
    function() bot:surfaces().opacity = -0.01 end)
  refuses("Surface.tint: must be", function() shell.tint = nil end)
  refuses("tint", function() return bot:surfaces().tint end)
  assert(shell.opacity == 0.5, "a mistake changes nothing")

  scene:destroy(bot)
  assert(shell.tint == nil and shell.opacity == nil)
  shell.opacity = 1 -- it is gone, and nothing happens
end
)lua",
      RunIn::kSceneMutation);
  }

  //! A tower is pointed at, and a giant is seen through it.
  NOLINT_TEST_F(SceneAppearanceTest, OutlineAndSilhouetteAreOfTheNode)
  {
    RunScript(R"lua(
function on_scene_mutation()
  local scene = oxygen.scene
  local green, red = vector.create(0, 1, 0), vector.create(1, 0, 0)
  local tower = scene:create("Tower", { geometry = "cylinder" })
  local roof = scene:create("Roof", { parent = tower, geometry = "cone" })
  assert(tower.outline == nil and tower.silhouette == nil)

  tower.outline = green
  tower.silhouette = red
  assert(tower.outline == green and tower.silhouette == red)
  assert(roof.outline == nil, "it has nothing set itself")
  local copy = scene:copy(tower)
  assert(copy.outline == green and copy.silhouette == red)

  tower.outline = nil
  assert(tower.outline == nil and tower.silhouette == red)

  refuses("SceneNode.outline: each part must be from 0 to 1",
    function() tower.outline = vector.create(0, 2, 0) end)
  refuses("SceneNode.silhouette: must be", function() tower.silhouette = "red" end)
  assert(tower.silhouette == red)

  scene:destroy(tower)
  assert(tower.silhouette == nil)
  tower.outline = green -- it is gone, and nothing happens
end
)lua",
      RunIn::kSceneMutation);
  }

  //! Everything is there from the beginning, or nothing is made.
  NOLINT_TEST_F(SceneAppearanceTest, CreatesACompleteNode)
  {
    RunScript(R"lua(
function on_scene_mutation()
  local scene = oxygen.scene
  local quay = scene:create("Quay")
  local wood = oxygen.assets.create_debug_material()
  local crate = scene:create("Crate", {
    parent = quay,
    local_position = vector.create(1, 2, 3),
    local_rotation = oxygen.math.quat_from_euler_xyz(0, 0, 1),
    local_scale = vector.create(2, 2, 2),
    geometry = "cube",
    material = wood,
    visible = false,
  })
  assert(crate.parent == quay and crate.local_position == vector.create(1, 2, 3))
  assert(crate.local_scale == vector.create(2, 2, 2) and not crate.visible)
  assert(crate:surfaces():all()[1].material:guid() == wood:guid())

  local count = scene:query("**"):count()
  refuses("Scene:create: 'geometry' must be a form",
    function() scene:create("Crate", { geometry = "cub" }) end)
  refuses("Scene:create: 'material' must be a material",
    function() scene:create("Crate", { geometry = "cube", material = "rusty red" }) end)
  refuses("Scene:create: 'material' needs a geometry",
    function() scene:create("Crate", { material = wood }) end)
  refuses("Did you mean 'geometry'?",
    function() scene:create("Crate", { geometri = "cube" }) end)
  assert(scene:destroy(quay))
  assert(scene:create("Crate", { parent = quay }) == nil, "the quay is gone")
  assert(scene:query("**"):count() == count - 2, "nothing else was made or left")
end
)lua",
      RunIn::kSceneMutation);
  }

  NOLINT_TEST_F(SceneAppearanceTest, CopiesAThingWithAllBelowIt)
  {
    RunScript(R"lua(
function on_scene_mutation()
  local scene = oxygen.scene
  local quay = scene:create("Quay")
  local lamp = scene:create("Lamp", { parent = quay, geometry = "cone",
    local_position = vector.create(1, 0, 0) })
  scene:create("Bulb", { parent = lamp, geometry = "sphere" })
  lamp:attach_point_light({ range = 7 })

  local beside = scene:copy(lamp)
  assert(beside ~= lamp and beside.name == "Lamp" and beside.parent == quay)
  assert(beside.local_position == vector.create(1, 0, 0) and beside.light.range == 7)
  beside.light.range = 9
  assert(lamp.light.range == 7, "each has its own light")

  local ghost = oxygen.assets.create_debug_material()
  local other = scene:copy(lamp, { name = "Ghost", parent = beside,
    local_position = vector.zero, material = ghost })
  assert(other.name == "Ghost" and other.parent == beside)
  assert(other.local_position == vector.zero)
  local surfaces = other:surfaces():all()
  assert(#surfaces == 2, "the lamp and its bulb")
  for _, surface in surfaces do
    assert(surface.material:guid() == ghost:guid())
  end
  assert(lamp:surfaces():all()[1].material:guid() ~= ghost:guid())

  assert(scene:destroy(lamp))
  assert(scene:copy(lamp) == nil, "it is gone")
  assert(scene:copy(quay, { parent = lamp }) == nil, "the parent is gone")
end
)lua",
      RunIn::kSceneMutation);
  }

  //! What is hidden hides what follows it. Reading gives what was just set.
  NOLINT_TEST_F(SceneAppearanceTest, HidesAThingWithAllBelowIt)
  {
    RunScript(R"lua(
function on_scene_mutation()
  local scene = oxygen.scene
  local ship = scene:create("Ship")
  local mast = scene:create("Mast", { parent = ship })
  local flag = scene:create("Flag", { parent = mast })
  assert(ship.visible and flag.visible and flag.casts_shadows and flag.receives_shadows)

  ship.visible = false
  ship.casts_shadows = false
  ship.receives_shadows = false
  assert(not flag.visible and not flag.casts_shadows and not flag.receives_shadows)
  flag.casts_shadows, flag.receives_shadows = true, true
  assert(flag.casts_shadows and flag.receives_shadows)
  flag.casts_shadows, flag.receives_shadows = nil, nil
  assert(not flag.casts_shadows and not flag.receives_shadows, "as its parent")

  flag.visible = true
  assert(flag.visible and not mast.visible, "it says otherwise")
  flag.visible = nil
  assert(not flag.visible, "it follows its parent again")
  ship.visible = nil
  assert(flag.visible, "a root without a word is shown")

  refuses("SceneNode.visible: must be true or false", function() ship.visible = 1 end)
  assert(scene:destroy(ship))
  assert(ship.visible == nil)
  ship.visible = true
end
)lua",
      RunIn::kSceneMutation);
  }

  NOLINT_TEST_F(SceneAppearanceTest, SelectionIsForTheWholeThing)
  {
    RunScript(R"lua(
function on_scene_mutation()
  local scene, assets = oxygen.scene, oxygen.assets
  local ship = scene:create("Ship", { geometry = "cube" })
  scene:create("Mast", { parent = ship, geometry = "cylinder" })
  local own, ghost = assets.create_default_material(), assets.create_debug_material()
  local function worn_by_all(material)
    for _, surface in ship:surfaces():all() do
      if surface.material:guid() ~= material:guid() then return false end
    end
    return #ship:surfaces():all() == 2
  end
  assert(worn_by_all(own))

  local everything = ship:surfaces()
  everything.material = ghost
  assert(worn_by_all(ghost))
  assert(#ship:surfaces(ghost):all() == 2, "by what they wear now")
  assert(#ship:surfaces(own):all() == 0)
  ship:surfaces(ghost).material = own
  assert(worn_by_all(own))

  scene:create("Flag", { parent = ship, geometry = "quad" })
  assert(#everything:all() == 3, "it looks again each time")
  everything.visible = false
  everything.casts_shadows = false
  for _, surface in everything:all() do
    assert(not surface.visible and not surface.casts_shadows)
  end
  everything.visible = true
  assert(everything:all()[1].visible and not everything:all()[1].casts_shadows)

  assert(scene:destroy(ship))
  assert(#everything:all() == 0)
  everything.material = ghost
end
)lua",
      RunIn::kSceneMutation);
  }

  NOLINT_TEST_F(SceneAppearanceTest, SelectionSaysWhatIsWrong)
  {
    RunScript(R"lua(
function on_scene_mutation()
  local ship = oxygen.scene:create("Ship", { geometry = "cube" })
  local everything = ship:surfaces()
  refuses("SurfaceSelection: 'material' can only be set",
    function() return everything.material end)
  refuses("SurfaceSelection.material: must be a material or its reference",
    function() everything.material = "rusty red" end)
  refuses("SurfaceSelection.material: must be a string | MaterialAsset, and not nil",
    function() everything.material = nil end)
  refuses("SurfaceSelection.visible: must be", function() everything.visible = nil end)
  refuses("SurfaceSelection.casts_shadows: must be",
    function() everything.casts_shadows = nil end)
  refuses("SceneNode:surfaces: 'material' is nil", function() ship:surfaces(nil) end)
  refuses("SceneNode:surfaces: 'material' must be a material",
    function() ship:surfaces("Hull") end)
  refuses("Did you mean 'casts_shadows'?",
    function() everything.cast_shadows = false end)
end
)lua",
      RunIn::kSceneMutation);
  }

  //! The material that an author has put on a thing is its own, and not the one
  //! of the shape below. It is found by it, read, and set again after another.
  //! Nothing that a script does brings back the shape as it was imported.
  NOLINT_TEST_F(SceneAppearanceTest, AuthorsMaterialIsTheOwnOne)
  {
    RunScript(R"lua(
function on_scene_mutation()
  local paint = oxygen.assets.create_debug_material()
  local red = oxygen.assets.create_default_material()
  local lamp = oxygen.scene:create("Lamp", { geometry = "cube", material = paint })
  assert(#lamp:surfaces(paint):all() == 1)

  local surface = lamp:surfaces():all()[1]
  local own = surface.material
  assert(own:guid() == paint:guid())
  surface.material = red
  assert(surface.material:guid() == red:guid())
  surface.material = own
  assert(surface.material:guid() == paint:guid())

  refuses("Surface.material: must be a string | MaterialAsset, and not nil",
    function() surface.material = nil end)
  refuses("Surface.visible: must be", function() surface.visible = nil end)
  refuses("Surface.casts_shadows: must be", function() surface.casts_shadows = nil end)
  assert(surface.material:guid() == paint:guid(), "a mistake changes nothing")
end
)lua",
      RunIn::kSceneMutation);
  }

  //! A surface is one thing: it can be compared, and be the key of a table. It
  //! is gone when its node shows nothing.
  NOLINT_TEST_F(SceneAppearanceTest, SurfaceIsPartOfItsNode)
  {
    RunScript(R"lua(
function on_scene_mutation()
  local ship = oxygen.scene:create("Ship", { geometry = "cube" })
  local hull = ship:surfaces():all()[1]
  assert(hull.node == ship and #hull.id == 36 and type(hull.name) == "string")
  assert(hull == ship:surfaces():all()[1])
  local seen = { [hull] = true }
  assert(seen[ship:surfaces():all()[1]])

  hull.visible = false
  assert(not hull.visible and not hull.casts_shadows, "hidden, it throws none")
  hull.visible = true
  assert(hull.visible and hull.casts_shadows)
  refuses("Surface: 'id' can only be read", function() hull.id = "a" end)

  ship.geometry = nil
  assert(hull.material == nil and hull.id == nil and hull.visible == nil)
  hull.visible = true
  assert(tostring(hull) == "Surface, gone")
end
)lua",
      RunIn::kSceneMutation);
  }

  NOLINT_TEST_F(SceneAppearanceTest, LevelOfDetailHasAPolicy)
  {
    RunScript(R"lua(
function on_scene_mutation()
  local tower = oxygen.scene:create("Tower", { geometry = "cylinder" })
  assert(tower.lod_policy.kind == "fixed" and tower.lod_policy.index == 1)

  tower.lod_policy = { kind = "distance", thresholds = { 10, 25 }, hysteresis_ratio = 0.25 }
  local policy = tower.lod_policy
  assert(policy.kind == "distance" and policy.thresholds[2] == 25)
  assert(policy.hysteresis_ratio == 0.25 and policy.index == nil)
  tower.lod_policy = { kind = "screen_space_error", enter_finer_sse = { 120 },
    exit_coarser_sse = { 100 } }
  assert(tower.lod_policy.exit_coarser_sse[1] == 100)
  tower.lod_policy = { index = 2 }
  assert(tower.lod_policy.kind == "fixed" and tower.lod_policy.index == 2)
  refuses("SceneNode.lod_policy: must be", function() tower.lod_policy = nil end)
  assert(tower.lod_policy.index == 2, "a mistake changes nothing")

  refuses("SceneNode.lod_policy: 'index' must be at least 1",
    function() tower.lod_policy = { index = 0 } end)
  refuses("'thresholds' must be given", function() tower.lod_policy = { kind = "distance" } end)
  refuses("'thresholds' is not a setting", function() tower.lod_policy = { thresholds = { 1 } } end)
  refuses("'thresholds[2]' must be a number",
    function() tower.lod_policy = { kind = "distance", thresholds = { 1, "far" } } end)
end
)lua",
      RunIn::kSceneMutation);
  }

  //! A parameter gives a script the reference of an asset, as a text.
  NOLINT_TEST_F(SceneAppearanceTest, ReferenceMeansTheLoadedAsset)
  {
    class MaterialLoader final : public content::testing::StubAssetLoader {
    public:
      explicit MaterialLoader(std::shared_ptr<data::MaterialAsset> asset)
        : asset_(std::move(asset))
      {
      }
      using StubAssetLoader::GetMaterialAsset;
      auto GetMaterialAsset(const data::AssetKey& key)
        -> std::shared_ptr<data::MaterialAsset> override
      {
        return key == asset_->GetAssetKey() ? asset_ : nullptr;
      }

    private:
      std::shared_ptr<data::MaterialAsset> asset_;
    };
    const auto paint = std::make_shared<data::MaterialAsset>(
      data::AssetKey::FromVirtualPath("/Game/Paint.omat"),
      data::pak::render::MaterialAssetDesc {});
    auto loader = MaterialLoader { paint };
    FakeEngine().SetAssetLoader(
      observer_ptr<content::IAssetLoader> { &loader });

    RunScript(fmt::format("local PAINT = \"{}\"\n{}",
                data::to_string(paint->GetAssetKey()), R"lua(
function on_scene_mutation()
  local ship = oxygen.scene:create("Ship", { geometry = "cube" })
  ship:surfaces().material = PAINT
  assert(ship:surfaces():all()[1].material:guid() == PAINT)
  refuses("is a material that is not loaded", function()
    ship:surfaces().material = "01234567-89ab-cdef-0123-456789abcdef"
  end)
end
)lua"),
      RunIn::kSceneMutation);
  }

  //! Counts the instances of a script that have started, on what nodes.
  constexpr auto kEnemy = std::string_view { R"lua(
local Enemy = oxygen.script {}
_G.started = _G.started or {}
function Enemy:on_start()
  assert(self.lives == nil, "nothing of another instance")
  self.lives = 3
  _G.started[self.node.name] = true
end
function Enemy:on_scene_mutation()
  if self.node.name == "Enemy" and not self.has_copied then
    self.has_copied = true
    assert(oxygen.scene:copy(self.node, { name = "Other" }) ~= nil)
  end
  if _G.started.Other then _G.both = true end
end
function Enemy:on_gameplay()
  if _G.both then self.node.name = "Both" end
end
return Enemy
)lua" };

  //! A copied enemy thinks for itself.
  NOLINT_TEST_F(SceneAppearanceTest, ScriptsOfACopyStart)
  {
    auto module = MakeModule();
    ASSERT_TRUE(AttachModule(module));
    const auto executable = CompileSlotExecutable(kEnemy, SlotTestHash(1));
    ASSERT_NE(executable, nullptr);
    const auto scene = MakeSceneWithExecutableSlot("harbour", executable);
    ASSERT_NE(scene, nullptr);
    ASSERT_TRUE(scene->GetRootNodes().front().SetName("Enemy"));

    auto frame = engine::FrameContext {};
    frame.SetScene(observer_ptr { scene.get() });
    constexpr auto kFrames = 4U;
    for (auto number = 1U; number <= kFrames; ++number) {
      frame.SetFrameSequenceNumber(
        frame::SequenceNumber { number }, Tag::Get());
      RunSlotHooks(module, frame);
      scene->SyncObservers();
      scene->Update();
    }

    EXPECT_FALSE(frame.HasErrors())
      << (frame.HasErrors() ? frame.GetErrors().front().message : "");
    const auto roots = scene->GetRootNodes();
    ASSERT_EQ(roots.size(), 2U);
    EXPECT_EQ(roots.front().GetName(), "Both");
    EXPECT_EQ(roots.back().GetName(), "Both");
  }

} // namespace

} // namespace oxygen::scripting::test
