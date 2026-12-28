# ===-----------------------------------------------------------------------===#
# Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
# copy at https://opensource.org/licenses/BSD-3-Clause.
# SPDX-License-Identifier: BSD-3-Clause
# ===-----------------------------------------------------------------------===#

# ------------------------------------------------------------------------------
# Meta information about the this module
# ------------------------------------------------------------------------------

asap_module_declare(
  MODULE_NAME "Oxygen.Base"
  DESCRIPTION "Common utilities and classes for Oxygen modules"
)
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
      "OXYGEN_BASE_EXPORTS"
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
  OXYGEN_BASE_HEADERS
  "api_export.h"
  "AlwaysFalse.h"
  "Compilers.h"
  "Concepts.h"
  "Crc32.h"
  "Crtp.h"
  "Detail/LogWithAdapters.h"
  "Detail/NamedType_impl.h"
  "Detail/NamedType_skills.h"
  "Detail/signal.hpp"
  "Detail/TableChecks.h"
  "Endian.h"
  "EnumIndexedArray.h"
  "Finally.h"
  "Filesystem.h"
  "Hash.h"
  "Hex.h"
  "Logging.h"
  "Macros.h"
  "NamedType.h"
  "NoInline.h"
  "NoStd.h"
  "ObserverPtr.h"
  "Platforms.h"
  "ReadingDomain.h"
  "Resource.h"
  "ResourceHandle.h"
  "ResourceTable.h"
  "Result.h"
  "ReturnAddress.h"
  "ScopeGuard.h"
  "Signals.h"
  "Sha256.h"
  "Span.h"
  "StateMachine.h"
  "StaticVector.h"
  "StringTypes.h"
  "StringUtils.h"
  "SystemError.h"
  "TrulyGlobal.h"
  "TypeList.h"
  "Types/Geometry.h"
  "Types/Overload.h"
  "Unreachable.h"
  "Uuid.h"
  "VariantHelpers.h"
  "Windows/ComError.h"
  "Windows/Exceptions.h"
)
set(
  OXYGEN_BASE_PRIVATE_SOURCES
  "Crc32.cpp"
  "Detail/loguru.cpp"
  "Detail/TableChecks.cpp"
  "Filesystem.cpp"
  "Hex.cpp"
  "ReadingDomain.cpp"
  "Sha256.cpp"
  "StringUtils.cpp"
  "SystemError.cpp"
  "TrulyGlobal.cpp"
  "Uuid.cpp"
)
set(
  OXYGEN_BASE_WINDOWS_SOURCES
  "Windows/ComError.cpp"
  "Windows/Exceptions.cpp"
)
set(
  OXYGEN_BASE_WINDOWS_HEADERS
  "Windows/ComError.h"
  "Windows/Exceptions.h"
)
# Keep every module file visible in IDE project trees on all platforms.
# Off-platform Windows sources are listed header-only so they are neither
# compiled nor (being outside FILE_SET HEADERS) installed.
set_source_files_properties(
  ${OXYGEN_BASE_WINDOWS_SOURCES}
  ${OXYGEN_BASE_WINDOWS_HEADERS}
  PROPERTIES
    HEADER_FILE_ONLY
      TRUE
)
if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
  set_source_files_properties(
    ${OXYGEN_BASE_WINDOWS_SOURCES}
    PROPERTIES
      HEADER_FILE_ONLY
        FALSE
  )
  list(APPEND OXYGEN_BASE_PRIVATE_SOURCES ${OXYGEN_BASE_WINDOWS_SOURCES})
  list(APPEND OXYGEN_BASE_HEADERS ${OXYGEN_BASE_WINDOWS_HEADERS})
else()
  list(
    APPEND
    OXYGEN_BASE_PRIVATE_SOURCES
    ${OXYGEN_BASE_WINDOWS_SOURCES}
    ${OXYGEN_BASE_WINDOWS_HEADERS}
  )
endif()

target_sources(
  ${META_MODULE_TARGET}
  PRIVATE
    ${OXYGEN_BASE_PRIVATE_SOURCES}
    ${OXYGEN_BASE_HEADERS}
  PUBLIC
    FILE_SET HEADERS
    BASE_DIRS ${OXYGEN_SOURCE_DIR}
    FILES ${OXYGEN_BASE_HEADERS}
)

arrange_target_files_for_ide(${META_MODULE_TARGET})

target_compile_features(${META_MODULE_TARGET} PUBLIC cxx_std_23)
target_compile_definitions(
  ${META_MODULE_TARGET}
  PUBLIC
    $<$<NOT:$<BOOL:${BUILD_SHARED_LIBS}>>:OXYGEN_BASE_STATIC>
)

target_compile_definitions(
  ${META_MODULE_TARGET}
  PUBLIC
    "LOGURU_USE_FMTLIB=1"
    $<$<PLATFORM_ID:Windows>:NOMINMAX>
  PRIVATE
    $<$<PLATFORM_ID:Windows>:WIN32_LEAN_AND_MEAN>
)

target_link_libraries(
  ${META_MODULE_TARGET}
  PUBLIC
    fmt::fmt-header-only
  PRIVATE
    ${CMAKE_DL_LIBS}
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
# Examples
# ------------------------------------------------------------------------------

if(OXYGEN_BUILD_EXAMPLES)
  add_subdirectory("Examples")
endif()

# ------------------------------------------------------------------------------
# API Documentation
# ------------------------------------------------------------------------------

if(OXYGEN_BUILD_DOCS AND OXYGEN_WITH_DOXYGEN)
  asap_with_doxygen(
    MODULE_NAME ${META_MODULE_TARGET}
    VERSION ${META_VERSION}
    TITLE "\"Base\""
    BRIEF "\"Base infrastructure for Oxygen\""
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
