# ===-----------------------------------------------------------------------===#
# Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
# copy at https://opensource.org/licenses/BSD-3-Clause.
# SPDX-License-Identifier: BSD-3-Clause
# ===-----------------------------------------------------------------------===#

# ------------------------------------------------------------------------------
# Dependencies
# ------------------------------------------------------------------------------

find_package(GTest REQUIRED CONFIG)

# ==============================================================================
# Build instructions
# ==============================================================================

# -- GTest Test Programs -------------------------------------------------------

include(GTestHelpers)

m_gtest_program(
  Sync
  SOURCES
    "EngineTag_test_impl.cpp"
    "PhysicsModule_backend_smoke_test.cpp"
    "PhysicsModule_kinematic_motion_test.cpp"
    "PhysicsModule_stress_test.cpp"
    "PhysicsModule_test_fixture.h"
    "Fakes/BackendState.h"
    "Fakes/FakeAggregateApi.h"
    "Fakes/FakeAreaApi.h"
    "Fakes/FakeBodyApi.h"
    "Fakes/FakeCharacterApi.h"
    "Fakes/FakeEventApi.h"
    "Fakes/FakeJointApi.h"
    "Fakes/FakePhysicsSystem.h"
    "Fakes/FakeQueryApi.h"
    "Fakes/FakeShapeApi.h"
    "Fakes/FakeSoftBodyApi.h"
    "Fakes/FakeVehicleApi.h"
    "Fakes/FakeWorldApi.h"
    "PhysicsModule_sync_test.cpp"
)
m_gtest_program(CookedShape SOURCES "CookedShape_test.cpp")
target_link_libraries(
  Oxygen.PhysicsModule.CookedShape.Tests
  PRIVATE
    oxygen::serio::testing
)

m_gtest_program(
  SceneStart
  SOURCES
    "CookedScenePhysics_test.cpp"
    "EngineTag_test_impl.cpp"
    "PhysicsModule_scene_start_test.cpp"
    "PhysicsModule_test_fixture.h"
)
target_link_libraries(
  Oxygen.PhysicsModule.SceneStart.Tests
  PRIVATE
    oxygen::cooker::testing
    oxygen::serio::testing
)

# Cooks a scene and its physics from their documents, and simulates it.
m_gtest_program(CookedScene SOURCES "CookedScene_functional_test.cpp")
target_link_libraries(
  Oxygen.PhysicsModule.CookedScene.Tests
  PRIVATE
    Oxygen.Cooker.TestSupport
    oxygen::sceneinstantiation
)
