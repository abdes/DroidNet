# ===-----------------------------------------------------------------------===#
# Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
# copy at https://opensource.org/licenses/BSD-3-Clause.
# SPDX-License-Identifier: BSD-3-Clause
# ===-----------------------------------------------------------------------===#

# ------------------------------------------------------------------------------
# Meta information about the this module
# ------------------------------------------------------------------------------

asap_module_declare(
  MODULE_NAME "Oxygen.Composition"
  DESCRIPTION
    "Basic infrastructure to support object composition and non-RTTI type system"
)
asap_push_module("${META_MODULE_NAME}")

# ------------------------------------------------------------------------------
# Dependencies
# ------------------------------------------------------------------------------

find_package(fmt CONFIG REQUIRED)

# ==============================================================================
# Build instructions
# ==============================================================================

# Composition is only there as one DLL, also where the rest of the engine is
# linked statically. A second copy of its code would bring a second registry of
# types into the program, and is refused when the program runs.

# ------------------------------------------------------------------------------
# Main module target
# ------------------------------------------------------------------------------

add_library(${META_MODULE_TARGET} SHARED)
add_library(${META_MODULE_TARGET_ALIAS} ALIAS ${META_MODULE_TARGET})
set_target_properties(
  ${META_MODULE_TARGET}
  PROPERTIES
    DEFINE_SYMBOL
      "OXGN_COM_EXPORTS"
    OUTPUT_NAME
      ${META_MODULE_NAME}
    VERSION
      ${META_VERSION}
    SOVERSION
      ${META_VERSION_MAJOR}
    PROJECT_LABEL
      ${META_MODULE_NAME}
)

set(
  OXYGEN_COMPOSITION_HEADERS
  "api_export.h"
  "Detail/TypeSignature.h"
  "Component.h"
  "ComponentMacros.h"
  "Composition.h"
  "ComponentHome.h"
  "ComponentsApart.h"
  "ComponentStore.h"
  "ComponentTable.h"
  "Named.h"
  "Object.h"
  "ObjectMetadata.h"
  "TypeErased.h"
  "TypeQueries.h"
  "Typed.h"
  "TypedObject.h"
  "TypeSystem.h"
)
set(
  OXYGEN_COMPOSITION_PRIVATE_SOURCES
  "Composition.cpp"
  "Object.cpp"
  "ObjectMetadata.cpp"
  "TypeSystem.cpp"
  "ComponentsApart.cpp"
  "ComponentStore.cpp"
  "Internal/FastIntMap.h"
)

target_sources(
  ${META_MODULE_TARGET}
  PRIVATE
    ${OXYGEN_COMPOSITION_PRIVATE_SOURCES}
    ${OXYGEN_COMPOSITION_HEADERS}
  PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${OXYGEN_SOURCE_DIR}"
    FILES ${OXYGEN_COMPOSITION_HEADERS}
)

arrange_target_files_for_ide(${META_MODULE_TARGET})

target_compile_features(${META_MODULE_TARGET} PUBLIC cxx_std_20)

target_link_libraries(${META_MODULE_TARGET} PUBLIC oxygen::base)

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
    TITLE "\"Composition\""
    BRIEF "\"Composition System for Oxygen\""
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
