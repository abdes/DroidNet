//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "ScriptingModule_test_fixture.h"
#include <fmt/format.h>
#include <lua.h>
#include <lualib.h>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Content/IAssetLoader.h>
#include <Oxygen/Content/test/Fakes/StubAssetLoader.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/PhaseRegistry.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/CollisionShapeAsset.h>
#include <Oxygen/Data/PakFormat_physics.h>
#include <Oxygen/OxCo/Run.h>
#include <Oxygen/OxCo/test/Utils/TestEventLoop.h>
#include <Oxygen/Physics/Physics.h>
#include <Oxygen/Physics/Shape.h>
#include <Oxygen/PhysicsModule/PhysicsModule.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scripting/Api/Physics/PhysicsBindingsCommon.h>
#include <Oxygen/Scripting/Module/ScriptingModule.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::scripting::test {

class PhysicsShapeBindingsTest : public ScriptingModuleTest { };

namespace {
  using oxygen::physics::BoxShape;
  using oxygen::physics::CapsuleShape;
  using oxygen::physics::CollisionShape;
  using oxygen::physics::CompoundShape;
  using oxygen::physics::ConeShape;
  using oxygen::physics::CylinderShape;
  using oxygen::physics::PlaneShape;
  using oxygen::physics::SphereShape;
  using oxygen::physics::WorldBoundaryMode;
  using oxygen::physics::WorldBoundaryShape;
  using oxygen::scripting::bindings::ParseCollisionShape;

  //! Pushes a compound child table whose shape is a `type` with its
  //! defaults; a compound child shape has no children.
  auto PushChild(lua_State* state, const char* type) -> void
  {
    lua_newtable(state);
    lua_newtable(state);
    lua_pushstring(state, type);
    lua_setfield(state, -2, "type");
    lua_setfield(state, -2, "shape");
  }

  auto LuaParseShapeForPCall(lua_State* state) -> int
  {
    (void)ParseCollisionShape(state, 1);
    return 0;
  }
} // namespace

NOLINT_TEST_F(
  PhysicsShapeBindingsTest, ParseCollisionShapeSupportsAllShapeTypes)
{
  lua_State* state = luaL_newstate();
  ASSERT_NE(state, nullptr);

  lua_newtable(state);
  lua_pushstring(state, "sphere");
  lua_setfield(state, -2, "type");
  lua_pushnumber(state, 0.75);
  lua_setfield(state, -2, "radius");
  {
    const CollisionShape shape = ParseCollisionShape(state, -1);
    ASSERT_TRUE(std::holds_alternative<SphereShape>(shape));
    EXPECT_FLOAT_EQ(std::get<SphereShape>(shape).radius, 0.75F);
  }
  lua_pop(state, 1);

  lua_newtable(state);
  lua_pushstring(state, "box");
  lua_setfield(state, -2, "type");
  {
    const CollisionShape shape = ParseCollisionShape(state, -1);
    ASSERT_TRUE(std::holds_alternative<BoxShape>(shape));
    const auto& box = std::get<BoxShape>(shape);
    EXPECT_FLOAT_EQ(box.extents.x, 0.5F);
    EXPECT_FLOAT_EQ(box.extents.y, 0.5F);
    EXPECT_FLOAT_EQ(box.extents.z, 0.5F);
  }
  lua_pop(state, 1);

  lua_newtable(state);
  lua_pushstring(state, "capsule");
  lua_setfield(state, -2, "type");
  lua_pushnumber(state, 0.2);
  lua_setfield(state, -2, "radius");
  lua_pushnumber(state, 1.5);
  lua_setfield(state, -2, "half_height");
  {
    const CollisionShape shape = ParseCollisionShape(state, -1);
    ASSERT_TRUE(std::holds_alternative<CapsuleShape>(shape));
    const auto& capsule = std::get<CapsuleShape>(shape);
    EXPECT_FLOAT_EQ(capsule.radius, 0.2F);
    EXPECT_FLOAT_EQ(capsule.half_height, 1.5F);
  }
  lua_pop(state, 1);

  lua_newtable(state);
  lua_pushstring(state, "cylinder");
  lua_setfield(state, -2, "type");
  lua_pushnumber(state, 0.4);
  lua_setfield(state, -2, "radius");
  lua_pushnumber(state, 1.25);
  lua_setfield(state, -2, "half_height");
  {
    const CollisionShape shape = ParseCollisionShape(state, -1);
    ASSERT_TRUE(std::holds_alternative<CylinderShape>(shape));
    const auto& cylinder = std::get<CylinderShape>(shape);
    EXPECT_FLOAT_EQ(cylinder.radius, 0.4F);
    EXPECT_FLOAT_EQ(cylinder.half_height, 1.25F);
  }
  lua_pop(state, 1);

  lua_newtable(state);
  lua_pushstring(state, "cone");
  lua_setfield(state, -2, "type");
  lua_pushnumber(state, 0.3);
  lua_setfield(state, -2, "radius");
  lua_pushnumber(state, 0.9);
  lua_setfield(state, -2, "half_height");
  {
    const CollisionShape shape = ParseCollisionShape(state, -1);
    ASSERT_TRUE(std::holds_alternative<ConeShape>(shape));
    const auto& cone = std::get<ConeShape>(shape);
    EXPECT_FLOAT_EQ(cone.radius, 0.3F);
    EXPECT_FLOAT_EQ(cone.half_height, 0.9F);
  }
  lua_pop(state, 1);

  lua_newtable(state);
  lua_pushstring(state, "plane");
  lua_setfield(state, -2, "type");
  lua_pushnumber(state, 2.5);
  lua_setfield(state, -2, "distance");
  {
    const CollisionShape shape = ParseCollisionShape(state, -1);
    ASSERT_TRUE(std::holds_alternative<PlaneShape>(shape));
    EXPECT_FLOAT_EQ(std::get<PlaneShape>(shape).distance, 2.5F);
  }
  lua_pop(state, 1);

  lua_newtable(state);
  lua_pushstring(state, "world_boundary");
  lua_setfield(state, -2, "type");
  lua_pushstring(state, "aabb_clamp");
  lua_setfield(state, -2, "boundary_mode");
  lua_pushvector(state, -10.0F, -10.0F, -1.0F);
  lua_setfield(state, -2, "limits_min");
  lua_pushvector(state, 10.0F, 10.0F, 4.0F);
  lua_setfield(state, -2, "limits_max");
  {
    const CollisionShape shape = ParseCollisionShape(state, -1);
    ASSERT_TRUE(std::holds_alternative<WorldBoundaryShape>(shape));
    const auto& wb = std::get<WorldBoundaryShape>(shape);
    EXPECT_EQ(wb.mode, WorldBoundaryMode::kAabbClamp);
    EXPECT_FLOAT_EQ(wb.limits_min.x, -10.0F);
    EXPECT_FLOAT_EQ(wb.limits_max.z, 4.0F);
  }
  lua_pop(state, 1);

  lua_newtable(state);
  lua_pushstring(state, "compound");
  lua_setfield(state, -2, "type");
  lua_newtable(state);
  PushChild(state, "sphere");
  lua_rawseti(state, -2, 1);
  PushChild(state, "cone");
  lua_rawseti(state, -2, 2);
  lua_setfield(state, -2, "children");
  {
    const CollisionShape shape = ParseCollisionShape(state, -1);
    ASSERT_TRUE(std::holds_alternative<CompoundShape>(shape));
    const auto& compound = std::get<CompoundShape>(shape);
    ASSERT_EQ(compound.children.size(), 2U);
    EXPECT_TRUE(
      std::holds_alternative<SphereShape>(compound.children.at(0).shape));
    EXPECT_TRUE(
      std::holds_alternative<ConeShape>(compound.children.at(1).shape));
    EXPECT_EQ(compound.children.at(1).local_scale, (oxygen::Vec3 { 1, 1, 1 }));
  }
  lua_pop(state, 1);

  lua_close(state);
}

NOLINT_TEST_F(
  PhysicsShapeBindingsTest, ParseCollisionShapeRejectsInvalidContracts)
{
  lua_State* state = luaL_newstate();
  ASSERT_NE(state, nullptr);

  auto ExpectParseError = [state](const std::function<void()>& push_shape,
                            const char* expected_substring) {
    lua_pushcfunction(state, LuaParseShapeForPCall, "parse_shape_for_pcall");
    push_shape();
    const int status = lua_pcall(state, 1, 0, 0);
    ASSERT_NE(status, LUA_OK);
    const auto* message = lua_tostring(state, -1);
    ASSERT_NE(message, nullptr);
    EXPECT_NE(std::string_view(message).find(expected_substring),
      std::string_view::npos);
    lua_pop(state, 1);
  };

  for (const auto* const cooked_only :
    { "convex_hull", "triangle_mesh", "height_field" }) {
    ExpectParseError(
      [state, cooked_only] {
        lua_newtable(state);
        lua_pushstring(state, cooked_only);
        lua_setfield(state, -2, "type");
        lua_pushstring(state, "abc");
        lua_setfield(state, -2, "cooked_payload");
      },
      "made by the cook");
  }

  ExpectParseError(
    [state] {
      lua_newtable(state);
      lua_pushstring(state, "compound");
      lua_setfield(state, -2, "type");
    },
    "requires a 'children' array");

  ExpectParseError(
    [state] {
      lua_newtable(state);
      lua_pushstring(state, "compound");
      lua_setfield(state, -2, "type");
      lua_newtable(state);
      lua_newtable(state); // the nested compound child
      lua_newtable(state);
      lua_pushstring(state, "compound");
      lua_setfield(state, -2, "type");
      lua_newtable(state);
      PushChild(state, "sphere");
      lua_rawseti(state, -2, 1);
      lua_setfield(state, -2, "children");
      lua_setfield(state, -2, "shape");
      lua_rawseti(state, -2, 1);
      lua_setfield(state, -2, "children");
    },
    "cannot be a compound");

  ExpectParseError(
    [state] {
      lua_newtable(state);
      lua_pushstring(state, "not_a_shape");
      lua_setfield(state, -2, "type");
    },
    "unsupported shape.type");

  lua_close(state);
}

namespace {
  //! Has one cooked shape in memory.
  class ShapeLoader final : public content::testing::StubAssetLoader {
  public:
    explicit ShapeLoader(std::shared_ptr<data::CollisionShapeAsset> shape)
      : shape_(std::move(shape))
    {
    }

    [[nodiscard]] auto GetCollisionShapeAsset(const data::AssetKey& key)
      -> std::shared_ptr<data::CollisionShapeAsset> override
    {
      return key == shape_->GetAssetKey() ? shape_ : nullptr;
    }

  private:
    std::shared_ptr<data::CollisionShapeAsset> shape_;
  };

  //! Runs scripts with the real physics engine.
  class ScriptWithPhysicsTest : public ScriptingModuleTest {
  protected:
    auto SetUp() -> void override
    {
      ScriptingModuleTest::SetUp();
      auto backend = physics::CreatePhysicsSystem(
        FakeEngine().GetEngineConfig().physics.backend);
      if (!backend.has_value()) {
        GTEST_SKIP() << "No physics backend available.";
      }
      physics_ = std::make_unique<physics::PhysicsModule>(
        engine::kPhysicsModulePriority, std::move(backend).value());
      FakeEngine().AddModule(*physics_);
      ASSERT_TRUE(AttachModule(module_));
      context_.SetScene(observer_ptr { scene_.get() });
    }

    auto TearDown() -> void override
    {
      if (physics_ != nullptr) {
        physics_->OnShutdown();
      }
      ScriptingModuleTest::TearDown();
    }

    auto Load(const std::string& source) -> void
    {
      const auto result = module_.ExecuteScript(ScriptExecutionRequest {
        .source_text = ScriptSourceText { source },
        .chunk_name = ScriptChunkName { "script_with_physics" },
      });
      ASSERT_TRUE(result.ok) << result.message;
    }

    //! Runs `on_gameplay` of the script, in a frame of its own.
    auto RunFrame() -> void
    {
      ++frame_;
      context_.SetFrameSequenceNumber(
        frame::SequenceNumber { frame_ }, Tag::Get());
      context_.SetCurrentPhase(core::PhaseId::kFrameStart, Tag::Get());
      physics_->OnFrameStart(observer_ptr { &context_ });
      context_.SetCurrentPhase(core::PhaseId::kGameplay, Tag::Get());
      auto loop = co::testing::TestEventLoop {};
      co::Run(loop, module_.OnGameplay(observer_ptr { &context_ }));
      for (const auto& error : context_.GetErrors()) {
        ADD_FAILURE() << error.message;
      }
      scene_->Update();
    }

    [[nodiscard]] auto Scene() -> scene::Scene& { return *scene_; }

  private:
    ScriptingModule module_ { MakeModule() };
    std::shared_ptr<scene::Scene> scene_
      = std::make_shared<scene::Scene>("harbour");
    engine::FrameContext context_;
    std::unique_ptr<physics::PhysicsModule> physics_;
    std::uint64_t frame_ { 0U };
  };
} // namespace

//! A script names a cooked shape by its reference. It cannot give the prepared
//! data of one itself.
NOLINT_TEST_F(ScriptWithPhysicsTest, ShapeIsNamedByItsReference)
{
  const auto key = data::AssetKey::FromVirtualPath("/Content/Crate.oshape");
  auto desc = data::pak::physics::CollisionShapeAssetDesc {};
  desc.shape_type = data::pak::physics::ShapeType::kBox;
  desc.shape_params.box = { .half_extents = { 1.0F, 1.0F, 1.0F } };
  desc.local_position[2] = 1.0F;
  auto loader = ShapeLoader { std::make_shared<data::CollisionShapeAsset>(
    key, desc, std::vector<data::pak::physics::CompoundShapeChildDesc> {}) };
  FakeEngine().SetAssetLoader(observer_ptr<content::IAssetLoader> { &loader });

  for (const auto* const name : { "Crate", "Barrel", "Sailor" }) {
    ASSERT_TRUE(Scene().CreateNode(name).IsValid());
  }
  Scene().Update();
  Load(fmt::format(R"lua(
local crate_shape, unknown = "{}", "{}"
function on_gameplay()
  local scene, physics = oxygen.scene, oxygen.physics
  local crate, barrel = scene:query("Crate"):first(), scene:query("Barrel"):first()
  local sailor = scene:query("Sailor"):first()

  assert(physics.body.attach(barrel, {{ shape = unknown }}) == nil, "not loaded")
  assert(physics.shape.create({{ shape = unknown }}) == nil)
  assert(not pcall(physics.body.attach, barrel, {{ shape = "Crate" }}))
  assert(not pcall(physics.body.attach, barrel,
    {{ shape = {{ type = "convex_hull", cooked_payload = "abc" }} }}))
  assert(physics.body.get(barrel) == nil)

  local body = physics.body.attach(crate, {{ shape = crate_shape }})
  assert(body ~= nil)
  assert(physics.character.attach(sailor, {{ shape = crate_shape }}) ~= nil)

  local id = physics.shape.create({{ shape = crate_shape }})
  local made = physics.shape.get(id)
  assert(made.shape.type == "box")
  assert(made.local_position == vector.create(0, 0, 1))
  assert(physics.body.attach(barrel, {{ shape_id = id }}) ~= nil)
end
)lua",
    data::to_string(key),
    data::to_string(data::AssetKey::FromVirtualPath("/Content/No.oshape"))));
  RunFrame();
}

NOLINT_TEST_F(ScriptWithPhysicsTest, JointWhoseBodyIsGoneIsHarmless)
{
  auto hook = Scene().CreateNode("Hook");
  ASSERT_TRUE(hook.IsValid());
  ASSERT_TRUE(Scene().CreateNode("Crate").IsValid());
  Scene().Update();
  Load(R"lua(
local joint
function on_gameplay()
  local scene, physics = oxygen.scene, oxygen.physics
  if joint == nil then
    local hook = physics.body.attach(
      scene:query("Hook"):first(), { body_type = "dynamic" })
    local crate = physics.body.attach(
      scene:query("Crate"):first(), { body_type = "dynamic" })
    joint = physics.joint.create({
      type = "fixed",
      body_a_id = hook,
      body_b_id = crate,
    })
    assert(joint ~= nil and physics.joint.set_enabled(joint, true))
    return
  end
  assert(physics.joint.set_enabled(joint, false) == false)
  assert(physics.joint.destroy(joint) == false)
end
)lua");
  RunFrame();

  // The body goes with its node.
  ASSERT_TRUE(Scene().DestroyNode(hook));
  Scene().SyncObservers();
  RunFrame();
}

} // namespace oxygen::scripting::test
