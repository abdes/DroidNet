# ===-----------------------------------------------------------------------===#
# Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
# copy at https://opensource.org/licenses/BSD-3-Clause.
# SPDX-License-Identifier: BSD-3-Clause
# ===-----------------------------------------------------------------------===#

# ------------------------------------------------------------------------------
# Meta information about the this module
# ------------------------------------------------------------------------------

asap_module_declare(
  MODULE_NAME "Oxygen.Scene"
  DESCRIPTION
    [=[
The Oxygen Scene module implements a scene-graph (core Scene and SceneNode
types) with transform and renderable components, node factories, reparenting
and flag handling; it provides traversal and query systems (sync/async, batch),
camera projections (orthographic/perspective), light/renderable utilities,
pretty-printing/string converters, and comprehensive tests and docs to support
rendering and editor workflows.
]=]
)
asap_push_module("${META_MODULE_NAME}")

# ------------------------------------------------------------------------------
# Dependencies
# ------------------------------------------------------------------------------

find_package(fmt CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)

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
      "OXGN_SCN_EXPORTS"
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
  OXYGEN_SCENE_HEADERS
  "api_export.h"
  "Scene.h"
  "SceneFlags.h"
  "SceneNode.h"
  "SceneInstanceComponent.h"
  "SceneNodeImpl.h"
  "ScenePrettyPrinter.h"
  "EditError.h"
  "ExposureSettings.h"
  "HighlightComponent.h"
  "Scripting/ScriptingComponent.h"
  "SceneQuery.h"
  "SceneTraversal.h"
  "SceneTraversalAsync.h"
  "SceneTraversalBase.h"
  "SettingsInterface.h"
  "Camera/CameraExposure.h"
  "Camera/CameraType.h"
  "Camera/Orthographic.h"
  "Camera/Perspective.h"
  "Environment/EnvironmentInterfaces.h"
  "Environment/EnvironmentSystem.h"
  "Environment/Background.h"
  "Environment/Fog.h"
  "Environment/LocalFogVolume.h"
  "Environment/PostProcessVolume.h"
  "Environment/SceneEnvironment.h"
  "Environment/SkyAtmosphere.h"
  "Environment/SkyLight.h"
  "Environment/SkySphere.h"
  "Environment/VolumetricClouds.h"
  "Light/DirectionalLight.h"
  "Light/DirectionalLightResolver.h"
  "Light/LightCommon.h"
  "Light/PointLight.h"
  "Light/SpotLight.h"
  "Detail/CameraSettingsOwner.h"
  "Detail/CameraSight.h"
  "Detail/GraphData.h"
  "Detail/LightSettingsOwner.h"
  "Detail/NodeData.h"
  "Detail/PathMatcher.h"
  "Detail/PathParser.h"
  "Detail/Places.h"
  "Detail/RenderableComponent.h"
  "Detail/RevisionCounter.h"
  "Detail/SceneNode_safecall_impl.h"
  "Detail/Scene_safecall_impl.h"
  "Detail/SettingsOwner.h"
  "Detail/TransformComponent.h"
  "Detail/WriteKey.h"
  "Types/Flags.h"
  "Types/NodeHandle.h"
  "Types/RenderablePolicies.h"
  "Types/Revisions.h"
  "Types/RuntimeScriptSlotId.h"
  "Types/SceneFlagEnum.h"
  "Types/SurfaceEffect.h"
  "Types/Traversal.h"
  "Types/WorldPlace.h"
)

set(
  OXYGEN_SCENE_PRIVATE_SOURCES
  "Scene.cpp"
  "Scene_node_factory.cpp"
  "HighlightComponent.cpp"
  "Types/SurfaceEffect.cpp"
  "Scene_reparent.cpp"
  "Scene_drawn_places.cpp"
  "Scene_update.cpp"
  "SceneFlags.cpp"
  "SceneNode_Instance.cpp"
  "SceneNode_Renderable.cpp"
  "SceneNode_Transform.cpp"
  "SceneNode.cpp"
  "SceneNodeImpl.cpp"
  "ScenePrettyPrinter.cpp"
  "Scripting/ScriptingComponent.cpp"
  "SettingsInterface.cpp"
  "SceneQuery.cpp"
  "SceneQueryBatch.cpp"
  "Camera/CameraValidation.cpp"
  "Camera/Orthographic.cpp"
  "Camera/Perspective.cpp"
  "Light/LightValidation.cpp"
  "Light/DirectionalLightResolver.cpp"
  "Detail/CameraSight.cpp"
  "Detail/PathParser.cpp"
  "Detail/Places.cpp"
  "Detail/RenderableComponent.cpp"
  "Detail/RenderablePolicies.cpp"
  "Detail/Scene_safecall_impl.cpp"
  "Detail/StringConverters.cpp"
  "Detail/TransformComponent.cpp"
  "Internal/ComponentKinds.h"
  "Internal/IMutationCollector.h"
  "Internal/MutationDispatcher.cpp"
  "Internal/MutationDispatcher.h"
  "Internal/MutationCollector.cpp"
  "Internal/MutationCollector.h"
  "Internal/MutationTraits.h"
  "Internal/MutationTypes.h"
  "Internal/ScriptSlotMutationProcessor.cpp"
  "Internal/ScriptSlotMutationProcessor.h"
  "Internal/SettingsRules.h"
  "Environment/EnvironmentValidation.cpp"
  "Environment/LocalFogVolume.cpp"
  "ExposureSettings.cpp"
)

target_sources(
  ${META_MODULE_TARGET}
  PRIVATE
    ${OXYGEN_SCENE_PRIVATE_SOURCES}
    ${OXYGEN_SCENE_HEADERS}
  PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${OXYGEN_SOURCE_DIR}"
    FILES ${OXYGEN_SCENE_HEADERS}
)

arrange_target_files_for_ide(${META_MODULE_TARGET})

target_compile_definitions(
  ${META_MODULE_TARGET}
  PRIVATE
    $<$<PLATFORM_ID:Windows>:WIN32_LEAN_AND_MEAN>
    $<$<PLATFORM_ID:Windows>:NOMINMAX>
  PUBLIC
    $<$<NOT:$<BOOL:${BUILD_SHARED_LIBS}>>:OXGN_SCN_STATIC>
)

target_link_libraries(
  ${META_MODULE_TARGET}
  PUBLIC
    glm::glm
    oxygen::base
    oxygen::composition
    oxygen::core
    oxygen::data
    oxygen::oxco
  PRIVATE
    oxygen::profiling-cpu
)

# ------------------------------------------------------------------------------
# Tests
# ------------------------------------------------------------------------------

if(OXYGEN_BUILD_TESTS)
  add_subdirectory("test")
endif()
if(OXYGEN_BUILD_BENCHMARKS)
  add_subdirectory("Benchmarks")
endif()

# ------------------------------------------------------------------------------
# API Documentation
# ------------------------------------------------------------------------------

if(OXYGEN_BUILD_DOCS AND OXYGEN_WITH_DOXYGEN)
  asap_with_doxygen(
    MODULE_NAME ${META_MODULE_TARGET}
    VERSION ${META_VERSION}
    TITLE "\"Scene\""
    BRIEF "\"Scene management for Oxygen\""
    INPUT_PATH
      "${CMAKE_CURRENT_SOURCE_DIR}"
  )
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
