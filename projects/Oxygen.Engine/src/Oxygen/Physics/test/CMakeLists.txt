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

# -- Library Link Test ---------------------------------------------------------

set(link_test_target "Oxygen.Physics.LinkTest")
add_executable(${link_test_target} "Link_test.cpp")
set_target_properties(
  ${link_test_target}
  PROPERTIES
    FOLDER
      "Testing"
)
target_link_libraries(${link_test_target} PRIVATE oxygen::physics)
add_test(NAME ${link_test_target} COMMAND ${link_test_target})

# -- GTest Test Programs -------------------------------------------------------

include(GTestHelpers)

m_gtest_program(
  Basic
  SOURCES
    "TestBlobBuilders.h"
    "TestBlobBuilders.cpp"
    "Physics_test.cpp"
    "Physics_source_contract_test.cpp"
)

if(OXYGEN_PHYSICS_BACKEND STREQUAL "jolt")
  m_gtest_program(
    Jolt
    SOURCES
      "Jolt/Jolt_test_fixture.h"
      "Jolt/JoltSettings.h"
      "TestBlobBuilders.h"
      "TestBlobBuilders.cpp"
      "Jolt/Body/Jolt_body_basic_test.cpp"
      "Jolt/Body/Jolt_body_contract_test.cpp"
      "Jolt/Body/Jolt_body_domain_test.cpp"
      "Jolt/Aggregate/Jolt_aggregate_basic_test.cpp"
      "Jolt/Aggregate/Jolt_aggregate_contract_test.cpp"
      "Jolt/Aggregate/Jolt_aggregate_domain_test.cpp"
      "Jolt/Articulation/Jolt_articulation_basic_test.cpp"
      "Jolt/Articulation/Jolt_articulation_contract_test.cpp"
      "Jolt/Articulation/Jolt_articulation_domain_test.cpp"
      "Jolt/Area/Jolt_area_basic_test.cpp"
      "Jolt/Area/Jolt_area_contract_test.cpp"
      "Jolt/Area/Jolt_area_domain_test.cpp"
      "Jolt/Character/Jolt_character_basic_test.cpp"
      "Jolt/Character/Jolt_character_contract_test.cpp"
      "Jolt/Character/Jolt_character_domain_test.cpp"
      "Jolt/Character/Jolt_character_movement_test.cpp"
      "Jolt/Event/Jolt_event_basic_test.cpp"
      "Jolt/Event/Jolt_event_contract_test.cpp"
      "Jolt/Event/Jolt_event_domain_test.cpp"
      "Jolt/Joint/Jolt_joint_basic_test.cpp"
      "Jolt/Joint/Jolt_joint_blob_contract_test.cpp"
      "Jolt/Joint/Jolt_joint_contract_test.cpp"
      "Jolt/Joint/Jolt_joint_domain_test.cpp"
      "Jolt/Query/Jolt_query_basic_test.cpp"
      "Jolt/Query/Jolt_query_contract_test.cpp"
      "Jolt/Query/Jolt_query_domain_test.cpp"
      "Jolt/Shape/Jolt_shape_basic_test.cpp"
      "Jolt/Shape/Jolt_shape_contract_test.cpp"
      "Jolt/Shape/Jolt_shape_domain_test.cpp"
      "Jolt/Shape/Jolt_shape_axis_test.cpp"
      "Jolt/SoftBody/Jolt_softbody_basic_test.cpp"
      "Jolt/SoftBody/Jolt_softbody_blob_contract_test.cpp"
      "Jolt/SoftBody/Jolt_softbody_collision_contract_test.cpp"
      "Jolt/SoftBody/Jolt_softbody_contract_test.cpp"
      "Jolt/SoftBody/Jolt_softbody_domain_test.cpp"
      "Jolt/SoftBody/Jolt_softbody_floor_regression_test.cpp"
      "Jolt/Vehicle/Jolt_vehicle_basic_test.cpp"
      "Jolt/Vehicle/Jolt_vehicle_blob_contract_test.cpp"
      "Jolt/Vehicle/Jolt_vehicle_contract_test.cpp"
      "Jolt/Vehicle/Jolt_vehicle_domain_test.cpp"
      "Jolt/World/Jolt_world_basic_test.cpp"
      "Jolt/World/Jolt_world_contract_test.cpp"
      "Jolt/World/Jolt_world_domain_test.cpp"
  )
  target_link_libraries(Oxygen.Physics.Jolt.Tests PRIVATE oxygen::data)
endif()
