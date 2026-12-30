# ===-----------------------------------------------------------------------===#
# Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
# copy at https://opensource.org/licenses/BSD-3-Clause.
# SPDX-License-Identifier: BSD-3-Clause
# ===-----------------------------------------------------------------------===#

# ------------------------------------------------------------------------------
# Meta information about the this module
# ------------------------------------------------------------------------------

asap_module_declare(
  MODULE_NAME "Oxygen.Core"
  DESCRIPTION
    "Oxygen engine core module, containing shared core types and classes."
)
asap_push_module("${META_MODULE_NAME}")

# ------------------------------------------------------------------------------
# Dependencies
# ------------------------------------------------------------------------------

find_package(fmt CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(xxHash CONFIG REQUIRED)

# ==============================================================================
# Build instructions
# ==============================================================================

# ------------------------------------------------------------------------------
# Bindless generation and Tools integration
# ------------------------------------------------------------------------------

# The generated bindless headers are committed. Only the full engine, which owns
# the GPU binding layouts and the pinned formatter, regenerates them; reusable
# module builds consume the committed outputs.
if(OXYGEN_BUILD_FULL_ENGINE)
  add_subdirectory("Tools")
  add_subdirectory("Bindless")
endif()

# ------------------------------------------------------------------------------
# Main module target
# ------------------------------------------------------------------------------

add_library(${META_MODULE_TARGET})
add_library(${META_MODULE_TARGET_ALIAS} ALIAS ${META_MODULE_TARGET})
oxygen_add_version_metadata(${META_MODULE_TARGET})
set_target_properties(
  ${META_MODULE_TARGET}
  PROPERTIES
    DEFINE_SYMBOL
      "OXGN_CORE_EXPORTS"
    OUTPUT_NAME
      $<IF:$<BOOL:${BUILD_SHARED_LIBS}>,${META_MODULE_NAME},${META_MODULE_NAME}-static>
    VERSION
      ${META_VERSION}
    SOVERSION
      ${META_VERSION_MAJOR}
    PROJECT_LABEL
      ${META_MODULE_NAME}
)

set(
  OXYGEN_CORE_HEADERS
  "api_export.h"
  "AnyCache.h"
  "CachePolicyContract.h"
  "LruEviction.h"
  "Lighting/LightPhotometry.h"
  "RefCountedEviction.h"
  "Bindless/Types.h"
  "Constants.h"
  "Detail/FormatUtils.h"
  "EngineModule.h"
  "EngineTag.h"
  "Epoch.h"
  "FrameContext.h"
  "Phase.h"
  "Tick.h"
  "PhaseRegistry.h"
  "Resources.h"
  "SafeCall.h"
  "Scripting/ScriptExecutable.h"
  "Meta/Physics/Backend.h"
  "Meta/Physics/WorldLimits.h"
  "Meta/Scripting/ScriptCompileMode.h"
  "Types/AssetKey.h"
  "Types/DescriptorExtensions.h"
  "Types/Atmosphere.h"
  "Types/Bool32.h"
  "Types/ByteUnits.h"
  "Types/CameraAspectMode.h"
  "Types/CameraSight.h"
  "Types/ColorSpace.h"
  "Types/Epoch.h"
  "Types/Format.h"
  "Types/Frame.h"
  "Types/Frustum.h"
  "Types/MainPicture.h"
  "Types/PostProcess.h"
  "Types/Ray.h"
  "Types/ResolvedView.h"
  "Types/Scissors.h"
  "Types/ShaderRequestRules.h"
  "Types/ShaderType.h"
  "Types/TextureSampling.h"
  "Types/TextureType.h"
  "Types/View.h"
  "Types/ViewHelpers.h"
  "Types/ViewPort.h"
  "Types/ViewResolver.h"
  "Version.h"
  # Generated headers (Bindless)
  "Bindless/Generated.BindlessAbi.h"
  "Bindless/Generated.Meta.h"
  "Bindless/Generated.PipelineLayout.Vulkan.h"
  "Bindless/Generated.RootSignature.D3D12.h"
  "Bindless/Generated.Strategy.D3D12.h"
  # Time subsystem
  "Time/AuditClock.h"
  "Time/Conversion.h"
  "Time/NetworkClock.h"
  "Time/PhysicalClock.h"
  "Time/PresentationClock.h"
  "Time/SimulationClock.h"
  "Time/Types.h"
  # Transforms manipulation
  "Transforms/Decompose.h"
  "Transforms/IsFinite.h"
  "Transforms/NodeFrame.h"
)
# Remove any headers that do not exist so we only add existing files to the
# target. We modify OXYGEN_CORE_HEADERS in-place rather than creating a new
# list variable.
foreach(_h IN LISTS OXYGEN_CORE_HEADERS)
  if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_h}")
    list(REMOVE_ITEM OXYGEN_CORE_HEADERS "${_h}")
    message(
      VERBOSE
      "Skipping missing header: ${CMAKE_CURRENT_SOURCE_DIR}/${_h}"
    )
  endif()
endforeach()
set(
  OXYGEN_CORE_PRIVATE_SOURCES
  "Detail/FormatUtils.cpp"
  "Detail/ToStringConverters.cpp"
  "FrameContext.cpp"
  "Lighting/LightPhotometry.cpp"
  "Time/AuditClock.cpp"
  "Time/Conversion.cpp"
  "Time/NetworkClock.cpp"
  "Time/PhysicalClock.cpp"
  "Time/PresentationClock.cpp"
  "Time/SimulationClock.cpp"
  "Transforms/Decompose.cpp"
  "Transforms/NodeFrame.cpp"
  "Types/AssetKey.cpp"
  "Types/CameraSight.cpp"
  "Types/Frustum.cpp"
  "Types/ResolvedView.cpp"
  "Types/ShaderRequestRules.cpp"
  "Version.cpp"
)
set(
  OXYGEN_CORE_META_DEFS
  "Meta/Data/AssetType.inc"
  "Meta/Data/ComponentType.inc"
  "Meta/Data/ResourceIndex.h"
  "Meta/Data/ResourceIndex.inc"
  "Meta/Input/ActionState.inc"
  "Meta/Input/ActionTriggers.inc"
  "Meta/Input/ActionValue.inc"
  "Meta/Input/PakFormat.inc"
  "Meta/Physics/PakPhysics.inc"
  "Meta/Physics/PakPhysicsShape.inc"
  "Meta/Scene/Environment.inc"
  "Meta/Scripting/ScriptCompileMode.inc"
)
# Keep .def catalogs visible to IDE/target dependency graph without letting
# MSVC treat them as linker module-definition files.
set_source_files_properties(
  ${OXYGEN_CORE_META_DEFS}
  PROPERTIES
    HEADER_FILE_ONLY
      ON
)

target_sources(
  ${META_MODULE_TARGET}
  PRIVATE
    ${OXYGEN_CORE_PRIVATE_SOURCES}
    ${OXYGEN_CORE_HEADERS}
    ${OXYGEN_CORE_META_DEFS}
  PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${OXYGEN_SOURCE_DIR}"
    FILES ${OXYGEN_CORE_HEADERS} ${OXYGEN_CORE_META_DEFS}
)

arrange_target_files_for_ide(${META_MODULE_TARGET})

target_compile_features(${META_MODULE_TARGET} PUBLIC cxx_std_23)
target_compile_definitions(
  ${META_MODULE_TARGET}
  PRIVATE
  PUBLIC
    $<$<NOT:$<BOOL:${BUILD_SHARED_LIBS}>>:OXGN_CORE_STATIC>
)

target_link_libraries(
  ${META_MODULE_TARGET}
  PUBLIC
    glm::glm
    oxygen::base
    oxygen::oxco
    oxygen::composition
  PRIVATE
    xxHash::xxhash
)

if(TARGET oxygen-core_bindless_gen)
  add_dependencies(${META_MODULE_TARGET} oxygen-core_bindless_gen)
endif()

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

if(OXYGEN_INSTALL)
  # install-sdk: static
  install(
    FILES
      "${CMAKE_CURRENT_SOURCE_DIR}/Meta/Bindless.schema.json"
    DESTINATION "${OXYGEN_INSTALL_SCHEMAS}"
    COMPONENT Oxygen_data
  )
endif()
