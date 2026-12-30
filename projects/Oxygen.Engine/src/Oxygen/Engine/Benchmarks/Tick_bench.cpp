//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string_view>
#include <utility>

#include <benchmark/benchmark.h>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Composition/TypedObject.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/PhaseRegistry.h>
#include <Oxygen/Engine/AsyncEngine.h>
#include <Oxygen/Engine/test/HeadlessEngine.h>
#include <Oxygen/Engine/test/TicksOfFrames.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Physics/Body/BodyDesc.h>
#include <Oxygen/Physics/Shape.h>
#include <Oxygen/Physics/System/IBodyApi.h>
#include <Oxygen/PhysicsModule/PhysicsModule.h>
#include <Oxygen/PhysicsModule/ScenePhysics.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/SceneSync/SceneObserverSyncModule.h>

namespace oxygen::engine {
namespace {

  using core::PhaseId;
  using physics::PhysicsModule;
  using std::chrono::microseconds;

  constexpr auto kCratesInRow = 80U;
  constexpr auto kCrateCount = 4'000U;
  constexpr auto kGap = 2.0F;
  //! Before physics, as scripts are.
  constexpr auto kRulesPriority = ModulePriority { 100U };
  //! Crates that nobody pushes are asleep after these, and all memory is there.
  constexpr auto kWarmUpTicks = 120U;
  constexpr auto kMeasuredTicks = 360U;

  //! The time that the main thread has spent in the phases of all frames that
  //! are measured.
  struct Measurement {
    EnumIndexedArray<PhaseId, microseconds> phases {};
    std::uint32_t frame_count { 0U };
  };

  //! Crates on a floor of ice. Some slide for ever, and the others lie still.
  class CratesOnIce final : public EngineModule {
    OXYGEN_TYPED(CratesOnIce)

  public:
    CratesOnIce(const test::TicksOfFrames ticks, const std::uint32_t moving,
      const observer_ptr<PhysicsModule> physics,
      const observer_ptr<const test::HeadlessEngine> headless,
      const observer_ptr<Measurement> measurement)
      : schedule_(ticks)
      , moving_(moving)
      , physics_(physics)
      , headless_(headless)
      , measurement_(measurement)
    {
    }

    [[nodiscard]] auto GetName() const noexcept -> std::string_view override
    {
      return "CratesOnIce";
    }

    [[nodiscard]] auto GetPriority() const noexcept -> ModulePriority override
    {
      return kRulesPriority;
    }

    [[nodiscard]] auto GetSupportedPhases() const noexcept
      -> ModulePhaseMask override
    {
      return MakeModuleMask<PhaseId::kFrameStart, PhaseId::kFixedSimulation,
        PhaseId::kPreRender>();
    }

    auto OnAttached(observer_ptr<IAsyncEngine> /*engine*/) noexcept
      -> bool override
    {
      return true;
    }

    auto OnFrameStart(const observer_ptr<FrameContext> context) -> void override
    {
      context->SetScene(observer_ptr { scene_.get() });
      schedule_.PlanNextFrame(headless_->Engine().GetSimulationClock());
      // The times are those of the frame before this one.
      if (tick_ > kWarmUpTicks) {
        const auto& timing = context->GetFrameTiming();
        for (const auto phase : enum_as_index<PhaseId>) {
          measurement_->phases.at(phase) += timing.stage_timings.at(phase);
        }
        ++measurement_->frame_count;
      }
    }

    auto OnFixedSimulation(observer_ptr<FrameContext> /*context*/)
      -> co::Co<> override
    {
      if (tick_ == 0U) {
        MakeCrates();
      }
      ++tick_;
      co_return;
    }

    //! Stands for the renderer, which prepares the scene in this phase.
    auto OnPreRender(observer_ptr<FrameContext> /*context*/)
      -> co::Co<> override
    {
      scene_->Update();
      scene_->SyncObservers();
      co_return;
    }

  private:
    auto MakeCrates() -> void
    {
      auto floor = scene_->CreateNode("floor");
      scene_->Update();
      const auto floor_body
        = physics::ScenePhysics::AttachRigidBody(physics_, floor,
          physics::body::BodySettings {
            .type = physics::body::BodyType::kStatic,
            .shape
            = physics::BoxShape { .extents = { 1'000.0F, 1'000.0F, 0.5F } },
            .friction = 0.0F,
          });
      CHECK_F(floor_body.has_value());

      const auto settings = physics::body::BodySettings {
        .type = physics::body::BodyType::kDynamic,
        .shape = physics::BoxShape { .extents = { 0.5F, 0.5F, 0.5F } },
        .linear_damping = 0.0F,
        .friction = 0.0F,
      };
      for (auto i = 0U; i < kCrateCount; ++i) {
        const auto column = static_cast<float>(i % kCratesInRow);
        const auto row = static_cast<float>(i / kCratesInRow);
        auto node = scene_->CreateNode("crate");
        CHECK_F(node.GetTransform().SetLocalPosition(
          { kGap * column, kGap * row, 1.0F }));
        // Whole rows slide, so that no crate meets another one.
        const auto body
          = physics::ScenePhysics::AttachRigidBody(physics_, node, settings);
        CHECK_F(body.has_value());
        if (i < moving_) {
          const auto is_pushed = physics_->Bodies()
                                   .SetLinearVelocity(physics_->GetWorldId(),
                                     *body, { 1.0F, 0.0F, 0.0F })
                                   .has_value();
          CHECK_F(is_pushed);
        }
      }
    }

    test::TickSchedule schedule_;
    std::uint32_t moving_;
    observer_ptr<PhysicsModule> physics_;
    observer_ptr<const test::HeadlessEngine> headless_;
    observer_ptr<Measurement> measurement_;
    std::shared_ptr<scene::Scene> scene_
      = std::make_shared<scene::Scene>("ice");
    std::uint32_t tick_ { 0U };
  };

  auto GetTicksAt(const std::int64_t pictures_per_second) -> test::TicksOfFrames
  {
    switch (pictures_per_second) {
    case 25:
      return test::kTicksAt25;
    case 60:
      return test::kTicksAt60;
    case 144:
      return test::kTicksAt144;
    default:
      ABORT_F("no ticks for {} pictures a second", pictures_per_second);
    }
  }

  //! The mean time of the main thread in a frame, and in the phases that have
  //! the simulation and the places. Nothing is drawn.
  void FrameOfCrates(benchmark::State& state)
  {
    const auto ticks = GetTicksAt(state.range(0));
    const auto moving = static_cast<std::uint32_t>(state.range(1));

    for (auto _ : state) {
      auto measurement = Measurement {};
      test::HeadlessEngine headless;
      auto physics = std::make_unique<PhysicsModule>(kPhysicsModulePriority);
      headless.AddModule(std::make_unique<CratesOnIce>(ticks, moving,
        observer_ptr { physics.get() }, observer_ptr { &headless },
        observer_ptr { &measurement }));
      headless.AddModule(std::move(physics));
      headless.AddModule(std::make_unique<scenesync::SceneObserverSyncModule>(
        kSceneObserverSyncModulePriority));

      const auto result = headless.Run(
        test::TickSchedule { ticks }.MakeConfig(kWarmUpTicks + kMeasuredTicks));
      CHECK_EQ_F(result, EXIT_SUCCESS);
      CHECK_GT_F(measurement.frame_count, 0U);

      const auto in_one_frame = [&](const microseconds time) -> double {
        return static_cast<double>(time.count()) / measurement.frame_count;
      };
      auto whole = microseconds { 0 };
      for (const auto phase : enum_as_index<PhaseId>) {
        whole += measurement.phases.at(phase);
      }
      state.SetIterationTime(in_one_frame(whole) * 1.0e-6);
      const auto& phases = measurement.phases;
      state.counters["rules_us"]
        = in_one_frame(phases.at(PhaseId::kFixedSimulation)
          + phases.at(PhaseId::kFixedSceneMutation));
      state.counters["physics_us"]
        = in_one_frame(phases.at(PhaseId::kPhysicsStep));
      state.counters["places_us"]
        = in_one_frame(phases.at(PhaseId::kTransformPropagation)
          + phases.at(PhaseId::kPreRender));
    }
  }

  // NOLINTNEXTLINE(*-owning-memory, *-avoid-non-const-global-variables)
  BENCHMARK(FrameOfCrates)
    ->ArgNames({ "pictures", "moving" })
    ->ArgsProduct({ { 25, 60, 144 }, { 80, 4'000 } })
    ->Iterations(1)
    ->Repetitions(5)
    ->UseManualTime()
    ->Unit(benchmark::kMicrosecond);

} // namespace
} // namespace oxygen::engine
