# ===-----------------------------------------------------------------------===#
# Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
# copy at https://opensource.org/licenses/BSD-3-Clause.
# SPDX-License-Identifier: BSD-3-Clause
# ===-----------------------------------------------------------------------===#

# ------------------------------------------------------------------------------
# Meta information about the this module
# ------------------------------------------------------------------------------

asap_module_declare(MODULE_NAME "Oxygen.Engine" DESCRIPTION "Oxygen engine")
asap_push_module("${META_MODULE_NAME}")

# ------------------------------------------------------------------------------
# Dependencies
# ------------------------------------------------------------------------------

find_package(fmt CONFIG REQUIRED)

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
      "OXGN_NGIN_EXPORTS"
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
  OXYGEN_ENGINE_HEADERS
  "api_export.h"
  "AsyncEngine.h"
  "IAsyncEngine.h"
  "InputHandler.h"
  "ModuleEvent.h"
  "ModuleManager.h"
  "Scripting/IScriptCompilationService.h"
  "Scripting/IScriptCompiler.h"
  "Scripting/ScriptBytecodeBlob.h"
  "Scripting/ScriptSourceBlob.h"
  "Scripting/ScriptCompilationService.h"
  "Scripting/ScriptHotReloadService.h"
  "TimeManager.h"
)
set(
  OXYGEN_ENGINE_PRIVATE_SOURCES
  "AsyncEngine.cpp"
  "Internal/TickSequence.cpp"
  "Internal/TickSequence.h"
  "ModuleManager.cpp"
  "Scripting/ScriptCompilationService.cpp"
  "Scripting/ScriptFileChanges.cpp"
  "Scripting/ScriptFileChanges.h"
  "Scripting/ScriptHotReloadService.cpp"
  "TimeManager.cpp"
)

target_sources(
  ${META_MODULE_TARGET}
  PRIVATE
    ${OXYGEN_ENGINE_PRIVATE_SOURCES}
    ${OXYGEN_ENGINE_HEADERS}
  PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${OXYGEN_SOURCE_DIR}"
    FILES ${OXYGEN_ENGINE_HEADERS}
)

arrange_target_files_for_ide(${META_MODULE_TARGET})

target_compile_definitions(
  ${META_MODULE_TARGET}
  PRIVATE
    $<$<NOT:$<BOOL:${BUILD_SHARED_LIBS}>>:OXYGEN_ENGINE_STATIC>
)

target_link_libraries(
  ${META_MODULE_TARGET}
  PUBLIC
    oxygen::base
    oxygen::console
    oxygen::config
    oxygen::core
    oxygen::data
    oxygen::platform
    oxygen::graphics-common
    oxygen::content
    oxygen::scripting-analysis
  PRIVATE
    oxygen::profiling-cpu
    oxygen::scene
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

# ==============================================================================
# Deployment instructions
# ==============================================================================

oxygen_module_install(
  EXPORT ${META_MODULE_NAMESPACE}
  TARGETS
    ${META_MODULE_TARGET}
)

asap_pop_module("${META_MODULE_NAME}")
