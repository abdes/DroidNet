# ===-----------------------------------------------------------------------===#
# Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
# copy at https://opensource.org/licenses/BSD-3-Clause.
# SPDX-License-Identifier: BSD-3-Clause
# ===-----------------------------------------------------------------------===#

# ------------------------------------------------------------------------------
# Meta information about the this module
# ------------------------------------------------------------------------------

asap_module_declare(
  MODULE_NAME "Oxygen.PhysicsModule"
  DESCRIPTION
    [=[
The Oxygen PhysicsModule acts as a bridge between the Scene and Physics
modules. It synchronizes SceneNode transforms with their corresponding physical
bodies and handles the propagation of collision events and state changes between
the two systems.
]=]
)
asap_push_module("${META_MODULE_NAME}")

# ==============================================================================
# Build instructions
# ==============================================================================

# ------------------------------------------------------------------------------
# Main module target
# ------------------------------------------------------------------------------

add_library(${META_MODULE_TARGET})
add_library(${META_MODULE_TARGET_ALIAS} ALIAS ${META_MODULE_TARGET})
set_target_properties(
  ${META_MODULE_TARGET}
  PROPERTIES
    DEFINE_SYMBOL
      "OXGN_PHSYNC_EXPORTS"
    OUTPUT_NAME
      $<IF:$<BOOL:${BUILD_SHARED_LIBS}>,${META_MODULE_NAME},${META_MODULE_NAME}-static>
    VERSION
      ${META_VERSION}
    SOVERSION
      ${META_VERSION_MAJOR}
    PROJECT_LABEL
      ${META_MODULE_NAME}
)

# TODO: do not export internal headers
set(
  OXYGEN_PHYSICS_MODULE_HEADERS
  "api_export.h"
  "CookedScenePhysics.h"
  "CookedShape.h"
  "PhysicsModule.h"
  "ScenePhysics.h"
)

set(
  OXYGEN_PHYSICS_MODULE_PRIVATE_SOURCES
  "CookedScenePhysics.cpp"
  "CookedShape.cpp"
  "Internal/NodePlace.cpp"
  "Internal/NodePlace.h"
  "Internal/SceneCreation.cpp"
  "Internal/SceneCreation.h"
  "PhysicsModule.cpp"
  "ScenePhysics.cpp"
)

target_sources(
  ${META_MODULE_TARGET}
  PRIVATE
    ${OXYGEN_PHYSICS_MODULE_PRIVATE_SOURCES}
    ${OXYGEN_PHYSICS_MODULE_HEADERS}
  PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${OXYGEN_SOURCE_DIR}"
    FILES ${OXYGEN_PHYSICS_MODULE_HEADERS}
)

arrange_target_files_for_ide(${META_MODULE_TARGET})

target_compile_definitions(
  ${META_MODULE_TARGET}
  PRIVATE
    $<$<PLATFORM_ID:Windows>:WIN32_LEAN_AND_MEAN>
    $<$<PLATFORM_ID:Windows>:NOMINMAX>
  PUBLIC
    $<$<NOT:$<BOOL:${BUILD_SHARED_LIBS}>>:OXGN_PHSYNC_STATIC>
)

target_link_libraries(
  ${META_MODULE_TARGET}
  PUBLIC
    oxygen::base
    oxygen::content
    oxygen::core
    oxygen::data
    oxygen::engine
    oxygen::scene
    oxygen::physics
)

# ------------------------------------------------------------------------------
# Tests
# ------------------------------------------------------------------------------

if(OXYGEN_BUILD_TESTS AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/test")
  add_subdirectory("test")
endif()

# ==============================================================================
# Deployment instructions
# ==============================================================================

oxygen_module_install(
  EXPORT ${META_MODULE_NAMESPACE}
  TARGETS
    ${META_MODULE_TARGET}
)

asap_pop_module("${META_MODULE_NAME}")
