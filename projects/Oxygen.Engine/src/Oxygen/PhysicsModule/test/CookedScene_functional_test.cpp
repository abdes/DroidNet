//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// The physics of a scene, from the documents that an author writes to the
// simulation: they are cooked, loaded, built and started as a program does it.

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <glm/geometric.hpp>
#include <nlohmann/json.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Content/AssetLoader.h>
#include <Oxygen/Content/ResidencyPolicy.h>
#include <Oxygen/Cooker/Import/ImportRequest.h>
#include <Oxygen/Cooker/Import/PhysicsImportSettings.h>
#include <Oxygen/Cooker/test/Support/AuthoredFiles.h>
#include <Oxygen/Cooker/test/Support/Diagnostics.h>
#include <Oxygen/Cooker/test/Support/ImportHarness.h>
#include <Oxygen/Cooker/test/Support/TestPaths.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Core/EngineTag.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/PhaseRegistry.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/SceneAsset.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Nursery.h>
#include <Oxygen/OxCo/Run.h>
#include <Oxygen/OxCo/ThreadPool.h>
#include <Oxygen/OxCo/test/Utils/TestEventLoop.h>
#include <Oxygen/Physics/Handles.h>
#include <Oxygen/Physics/Physics.h>
#include <Oxygen/Physics/System/IBodyApi.h>
#include <Oxygen/Physics/System/ISoftBodyApi.h>
#include <Oxygen/Physics/System/IVehicleApi.h>
#include <Oxygen/Physics/Vehicle/VehicleDesc.h>
#include <Oxygen/PhysicsModule/CookedScenePhysics.h>
#include <Oxygen/PhysicsModule/PhysicsModule.h>
#include <Oxygen/PhysicsModule/ScenePhysics.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/SceneInstantiation/SceneInstantiation.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::engine::internal {
struct EngineTagFactory {
  static auto Get() noexcept -> EngineTag { return EngineTag {}; }
};
} // namespace oxygen::engine::internal

namespace oxygen::physics::test {

namespace {

  using content::import::ImportRequest;
  using cooker::test::CollisionShapeDescriptor;
  using cooker::test::GeometryDescriptor;
  using cooker::test::MaterialDescriptor;
  using cooker::test::PhysicsMaterialDescriptor;
  using cooker::test::PhysicsSidecar;
  using cooker::test::SceneDescriptor;
  using nlohmann::json;
  using Tag = engine::internal::EngineTagFactory;

  constexpr auto kScene = std::string_view { "/Cooked/Yard.oscene" };
  constexpr auto kRubber = std::string_view { "/Cooked/Rubber.opmat" };
  constexpr auto kGround = std::string_view { "/Cooked/Ground.ocshape" };
  constexpr auto kCrate = std::string_view { "/Cooked/Crate.ocshape" };
  constexpr auto kChassis = std::string_view { "/Cooked/Chassis.ocshape" };
  constexpr auto kWheel = std::string_view { "/Cooked/Wheel.ocshape" };
  constexpr auto kSkin = std::string_view { "/Cooked/Skin.omat" };
  constexpr auto kBall = std::string_view { "/Cooked/Ball.ogeo" };

  constexpr auto kStepsPerSecond = 60U;
  constexpr auto kStep
    = std::chrono::nanoseconds { std::chrono::seconds { 1 } } / kStepsPerSecond;
  constexpr auto kTolerance = 1.0e-3F;

  constexpr auto kShelfPlace = Vec3 { 20.0F, 0.0F, 5.0F };
  constexpr auto kCrateOnShelf = Vec3 { 1.0F, 0.0F, 2.0F };
  constexpr auto kBallPlace = Vec3 { -20.0F, 0.0F, 6.0F };

  auto ToJson(const Vec3& value) -> json
  {
    return json::array({ value.x, value.y, value.z });
  }

  //! A yard with a crate that floats at a shelf, a cart and a soft ball.
  class CookedSceneTest : public cooker::test::ImportServiceTest {
  protected:
    struct Yard final {
      std::shared_ptr<scene::Scene> scene;
      std::vector<scene::SceneNode> nodes;
      std::shared_ptr<const CookedScenePhysics> physics;
    };

    auto SetUp() -> void override
    {
      auto simulation = CreatePhysicsSystem(GetSelectedBackend());
      if (simulation.has_error()) {
        GTEST_SKIP() << "No physics backend available.";
      }
      module_ = std::make_unique<PhysicsModule>(
        engine::ModulePriority { 100U }, simulation.move_value());

      ASSERT_NO_FATAL_FAILURE(CookShapes());
      ASSERT_NO_FATAL_FAILURE(CookScene());
      ASSERT_NO_FATAL_FAILURE(CookPhysics());
      ASSERT_NO_FATAL_FAILURE(LoadYard());
      const auto started
        = module_->StartScenePhysics(*yard_.scene, yard_.nodes, *yard_.physics);
      ASSERT_FALSE(started.has_error()) << started.error().message;
      yard_.scene->CollectMutationsEnd();
      frame_.SetScene(observer_ptr { yard_.scene.get() });
      auto timing = engine::ModuleTimingData {};
      timing.fixed_delta_time = time::CanonicalDuration { kStep };
      timing.fixed_steps_this_frame = 1U;
      frame_.SetModuleTimingData(timing, Tag::Get());
    }

    auto TearDown() -> void override
    {
      if (module_ != nullptr) {
        module_->OnShutdown();
      }
      // The files of the test go next, and nothing may hold them.
      yard_ = {};
      ImportServiceTest::TearDown();
    }

    //! Runs frames of one step each.
    auto RunFrames(const std::uint32_t count) -> void
    {
      for (auto index = 0U; index < count; ++index) {
        frame_.SetCurrentPhase(core::PhaseId::kFrameStart, Tag::Get());
        module_->OnFrameStart(observer_ptr { &frame_ });
        frame_.SetCurrentPhase(core::PhaseId::kFixedSimulation, Tag::Get());
        co::Run(loop_, module_->OnFixedSimulation(observer_ptr { &frame_ }));
        yard_.scene->SyncObservers();
        frame_.SetCurrentPhase(core::PhaseId::kSceneMutation, Tag::Get());
        co::Run(loop_, module_->OnSceneMutation(observer_ptr { &frame_ }));
        yard_.scene->Update();
        yard_.scene->SyncObservers();
      }
    }

    [[nodiscard]] auto NodeAt(const std::size_t index) const
      -> const scene::SceneNode&
    {
      return yard_.nodes.at(index);
    }

    [[nodiscard]] auto PlaceOfBody(const std::size_t node) const -> Vec3
    {
      const auto body = ScenePhysics::GetRigidBody(
        observer_ptr { module_.get() }, NodeAt(node).GetHandle());
      if (!body.has_value()) {
        ADD_FAILURE() << "node " << node << " has no body";
        return {};
      }
      const auto place
        = module_->Bodies().GetBodyPosition(module_->GetWorldId(), *body);
      EXPECT_TRUE(place.has_value());
      return place.value_or(Vec3 {});
    }

    //! The vehicle, which is found from its chassis.
    [[nodiscard]] auto Cart() const -> AggregateId
    {
      return module_->GetAggregateIdForNode(NodeAt(cart_).GetHandle());
    }

    auto Drive(const vehicle::VehicleControlInput& input) -> void
    {
      EXPECT_TRUE(module_->Vehicles()
          .SetControlInput(module_->GetWorldId(), Cart(), input)
          .has_value());
    }

    [[nodiscard]] auto SpeedOfCart() const -> float
    {
      const auto state
        = module_->Vehicles().GetState(module_->GetWorldId(), Cart());
      if (state.has_error()) {
        ADD_FAILURE() << "the cart has no state";
        return 0.0F;
      }
      return state->forward_speed_mps;
    }

    std::size_t crate_ { 0U };
    std::size_t cart_ { 0U };
    std::size_t ball_ { 0U };
    std::unique_ptr<PhysicsModule> module_;
    Yard yard_;

  private:
    //! Cooks one document, as a request that `describe` completes.
    template <typename Document, typename Describe>
    auto Cook(const Document& document, const Describe& describe) -> void
    {
      auto request = ImportRequest {};
      request.source_path
        = "inline://" + cooker::test::StemOf(document.Identity()) + ".json";
      request.source_mount_path
        = cooker::test::SourceMountPath(request.source_path);
      request.source_mounts = cooker::test::ContentMountTable(TempDir());
      request.cooked_root = CookedRoot();
      describe(request, document.Text());
      const auto report = Import(std::move(request));
      ASSERT_HAS_VALUE(report);
      ASSERT_TRUE(report->success)
        << document.Identity() << '\n'
        << cooker::test::DiagnosticSummary(report->diagnostics);
    }

    auto CookShape(const std::string_view identity, const json& form) -> void
    {
      auto shape
        = CollisionShapeDescriptor { std::string { identity }, kRubber };
      shape.Remove("/half_extents");
      for (const auto& [field, value] : form.items()) {
        shape.Set("/" + field, value);
      }
      Cook(shape, [&](ImportRequest& request, std::string text) -> void {
        request.asset_virtual_path = std::string { identity };
        request.collision_shape_descriptor
          = ImportRequest::CollisionShapeDescriptorPayload {
              .descriptor_json = std::move(text),
            };
      });
    }

    auto CookShapes() -> void
    {
      Cook(PhysicsMaterialDescriptor { std::string { kRubber } },
        [](ImportRequest& request, std::string text) -> void {
          request.asset_virtual_path = std::string { kRubber };
          request.physics_material_descriptor
            = ImportRequest::PhysicsMaterialDescriptorPayload {
                .descriptor_json = std::move(text),
              };
        });
      CookShape(kGround,
        {
          { "half_extents", { 60.0F, 60.0F, 0.5F } },
          { "local_position", { 0.0F, 0.0F, -0.5F } },
        });
      CookShape(kCrate, { { "half_extents", { 0.5F, 0.5F, 0.5F } } });
      CookShape(kChassis, { { "half_extents", { 0.9F, 1.8F, 0.3F } } });
      CookShape(kWheel,
        {
          { "shape_type", "cylinder" },
          { "radius", 0.3F },
          { "half_height", 0.15F },
        });
      Cook(MaterialDescriptor { std::string { kSkin } },
        [](ImportRequest& request, std::string text) -> void {
          request.asset_virtual_path = std::string { kSkin };
          request.material_descriptor
            = ImportRequest::MaterialDescriptorPayload {
                .descriptor_json = std::move(text),
              };
        });
      auto ball = GeometryDescriptor { std::string { kBall } };
      ball.Set("/lods/0/procedural",
        {
          { "generator", "IcoSphere" },
          { "mesh_name", "Ball" },
          { "params", { { "subdivision_level", 2 } } },
        });
      ball.SubmeshMaterial(0U, 0U, kSkin);
      Cook(ball, [](ImportRequest& request, std::string text) -> void {
        request.asset_virtual_path = std::string { kBall };
        request.geometry_descriptor = ImportRequest::GeometryDescriptorPayload {
          .descriptor_json = std::move(text),
        };
      });
    }

    auto CookScene() -> void
    {
      auto scene = SceneDescriptor { std::string { kScene } };
      const auto add
        = [&scene](const std::string_view name, const std::size_t parent,
            const Vec3& place) -> std::size_t {
        const auto node = scene.Node(name, parent);
        scene.Set("/nodes/" + std::to_string(node) + "/transform",
          { { "translation", ToJson(place) } });
        return node;
      };
      ground_ = add("Ground", 0U, {});
      const auto shelf = add("Shelf", 0U, kShelfPlace);
      crate_ = add("Crate", shelf, kCrateOnShelf);
      cart_ = add("Cart", 0U, { 0.0F, 0.0F, 0.3F });
      for (const auto& place : {
             Vec3 { 0.95F, -1.3F, 0.0F },
             Vec3 { -0.95F, -1.3F, 0.0F },
             Vec3 { 0.95F, 1.3F, 0.0F },
             Vec3 { -0.95F, 1.3F, 0.0F },
           }) {
        const auto wheel
          = add("Wheel" + std::to_string(wheels_.size()), cart_, place);
        // It lies on its side, so that its axis goes across the cart.
        scene.Set("/nodes/" + std::to_string(wheel) + "/transform/rotation",
          { 0.0F, 0.7071068F, 0.0F, 0.7071068F });
        wheels_.push_back(wheel);
      }
      ball_ = add("Ball", 0U, kBallPlace);
      Cook(scene, [](ImportRequest& request, std::string text) -> void {
        request.asset_virtual_path = std::string { kScene };
        request.scene_descriptor = ImportRequest::SceneDescriptorPayload {
          .descriptor_json = std::move(text),
        };
      });
    }

    auto CookPhysics() -> void
    {
      auto physics = PhysicsSidecar { "/Cooked/Yard.physics-sidecar.json" };
      const auto add_body
        = [&physics](const std::size_t node, const std::string_view shape,
            json settings) -> void {
        settings["node_index"] = node;
        settings["shape_ref"] = physics.Spell(shape);
        settings["material_ref"] = physics.Spell(kRubber);
        physics.AppendBinding("rigid_bodies", std::move(settings));
      };
      add_body(ground_, kGround, { { "body_type", "static" } });
      add_body(crate_, kCrate,
        { { "body_type", "dynamic" }, { "gravity_factor", 0.0F } });
      add_body(cart_, kChassis, { { "body_type", "dynamic" } });
      auto wheels = json::array();
      for (auto index = std::size_t { 0U }; index < wheels_.size(); ++index) {
        const auto node = wheels_.at(index);
        // The cart rolls on what its wheels find below them, and not on their
        // bodies, which only show where they are.
        add_body(node, kWheel,
          {
            { "body_type", "kinematic" },
            { "is_sensor", true },
            { "collision_mask", 0U },
          });
        wheels.push_back({
          { "node_index", node },
          { "axle_index", index / 2U },
          { "side", index % 2U == 0U ? "left" : "right" },
        });
      }
      physics.AppendBinding("vehicles",
        {
          { "node_index", cart_ },
          { "controller_type", "wheeled" },
          {
            "differentials",
            json::array({
              {
                { "left_wheel_index", 0 },
                { "right_wheel_index", 1 },
              },
            }),
          },
          { "wheels", std::move(wheels) },
        });
      physics.AppendBinding("soft_bodies",
        {
          { "node_index", ball_ },
          { "source_mesh_ref", physics.Spell(kBall) },
          { "collision_layer", 0U },
          { "collision_mask", 65535U },
          { "edge_compliance", 1.0e-4F },
          { "shear_compliance", 1.0e-4F },
          { "bend_compliance", 1.0e-4F },
          { "volume_compliance", 1.0e-4F },
          { "pressure_coefficient", 4.0F },
          { "tether_mode", "none" },
          { "tether_max_distance_multiplier", 1.0F },
          { "global_damping", 0.1F },
          { "restitution", 0.2F },
          { "friction", 0.6F },
          { "vertex_radius", 0.02F },
          { "solver_iteration_count", 8U },
          { "self_collision", false },
          { "pinned_vertices", json::array() },
          { "kinematic_vertices", json::array() },
          { "backend", { { "target", "jolt" } } },
        });
      Cook(physics, [](ImportRequest& request, std::string text) -> void {
        request.physics = content::import::PhysicsImportSettings {
          .target_scene_virtual_path = std::string { kScene },
          .inline_bindings_json = std::move(text),
        };
      });
    }

    auto LoadYard() -> void
    {
      auto pool = co::ThreadPool { loop_, 1 };
      auto loader = content::AssetLoader { Tag::Get(),
        content::AssetLoaderConfig { .thread_pool = observer_ptr { &pool } } };
      loader.AddLooseCookedRoot(CookedRoot());
      auto yard = std::optional<Yard> {};
      co::Run(loop_, [&] -> co::Co<> {
        OXCO_WITH_NURSERY(nursery)
        {
          co_await nursery.Start(&content::AssetLoader::ActivateAsync, &loader);
          loader.Run();
          yard = co_await BuildYard(&loader);
          loader.Stop();
          co_return co::kJoin;
        };
      });
      ASSERT_HAS_VALUE(yard);
      yard_ = *std::move(yard);
    }

    static auto BuildYard(content::AssetLoader* const loader)
      -> co::Co<std::optional<Yard>>
    {
      const auto asset = co_await loader->LoadAssetAsync<data::SceneAsset>(
        data::AssetKey::FromVirtualPath(kScene));
      if (asset == nullptr) {
        ADD_FAILURE() << "the scene does not load";
        co_return std::nullopt;
      }
      const auto physics = co_await LoadScenePhysics(
        observer_ptr<content::IAssetLoader> { loader }, asset,
        content::LoadRequest {});
      if (physics.has_error() || *physics == nullptr) {
        ADD_FAILURE() << "the physics does not load: "
                      << (physics.has_error() ? physics.error().message
                                              : "the scene has none");
        co_return std::nullopt;
      }
      auto scene = std::make_shared<scene::Scene>("Yard");
      scene->CollectMutationsStart();
      auto instance = co_await instantiation::Instantiate(
        instantiation::SceneInstantiationRequest {
          .asset = asset,
          .target = observer_ptr { scene.get() },
        },
        *loader);
      co_return Yard {
        .scene = std::move(scene),
        .nodes = std::move(instance.nodes),
        .physics = *physics,
      };
    }

    co::testing::TestEventLoop loop_;
    engine::FrameContext frame_;
    std::size_t ground_ { 0U };
    std::vector<std::size_t> wheels_;
  };

} // namespace

NOLINT_TEST_F(CookedSceneTest, BodyOfAChildNodeStartsAtItsPlaceInTheWorld)
{
  const auto place = kShelfPlace + kCrateOnShelf;
  EXPECT_LT(glm::distance(PlaceOfBody(crate_), place), kTolerance);

  // No gravity pulls at it, so the simulation leaves it there.
  RunFrames(kStepsPerSecond);

  EXPECT_LT(glm::distance(PlaceOfBody(crate_), place), kTolerance);
  const auto node = NodeAt(crate_).GetTransform().GetWorldPosition();
  ASSERT_HAS_VALUE(node);
  EXPECT_LT(glm::distance(*node, place), kTolerance);
}

NOLINT_TEST_F(CookedSceneTest, GasMovesTheChassis)
{
  RunFrames(kStepsPerSecond);
  const auto before = PlaceOfBody(cart_);

  Drive({ .forward = 1.0F });
  RunFrames(3U * kStepsPerSecond);

  const auto way = PlaceOfBody(cart_) - before;
  EXPECT_GT(glm::dot(way, space::move::Forward), 1.0F);
  const auto node = NodeAt(cart_).GetTransform().GetWorldPosition();
  ASSERT_HAS_VALUE(node);
  EXPECT_LT(glm::distance(*node, PlaceOfBody(cart_)), kTolerance);
}

NOLINT_TEST_F(CookedSceneTest, BrakeActsInTheNextStep)
{
  RunFrames(kStepsPerSecond);
  Drive({ .forward = 1.0F });
  RunFrames(3U * kStepsPerSecond);
  Drive({});
  RunFrames(1U);
  const auto rolling = SpeedOfCart();
  RunFrames(1U);
  const auto lost_rolling = rolling - SpeedOfCart();

  Drive({ .brake = 1.0F });
  const auto braking = SpeedOfCart();
  RunFrames(1U);

  EXPECT_GT(braking - SpeedOfCart(), lost_rolling + 0.01F);
}

NOLINT_TEST_F(CookedSceneTest, SoftBodyFallsFromItsNode)
{
  const auto ball = module_->GetAggregateIdForNode(NodeAt(ball_).GetHandle());
  const auto height = [&] -> float {
    const auto state
      = module_->SoftBodies().GetState(module_->GetWorldId(), ball);
    EXPECT_TRUE(state.has_value());
    return state.has_value() ? state->center_of_mass.z : 0.0F;
  };
  EXPECT_NEAR(height(), kBallPlace.z, 0.1F);

  RunFrames(kStepsPerSecond / 2U);

  EXPECT_LT(height(), kBallPlace.z - 0.5F);
  EXPECT_GT(height(), 0.0F);
  const auto node = NodeAt(ball_).GetTransform().GetWorldPosition();
  ASSERT_HAS_VALUE(node);
  EXPECT_NEAR(node->z, height(), kTolerance);
}

} // namespace oxygen::physics::test
