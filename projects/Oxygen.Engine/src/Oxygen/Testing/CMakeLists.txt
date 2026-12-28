# ===-----------------------------------------------------------------------===#
# Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
# copy at https://opensource.org/licenses/BSD-3-Clause.
# SPDX-License-Identifier: BSD-3-Clause
# ===-----------------------------------------------------------------------===#

# ------------------------------------------------------------------------------
# Meta information about the this module
# ------------------------------------------------------------------------------

asap_module_declare(
  MODULE_NAME "Oxygen.Testing"
  DESCRIPTION "Testing helpers for unit test code writing"
)
asap_push_module("${META_MODULE_NAME}")

# ------------------------------------------------------------------------------
# Dependencies
# ------------------------------------------------------------------------------

find_package(GTest REQUIRED CONFIG)

# ==============================================================================
# Build instructions
# ==============================================================================

# ------------------------------------------------------------------------------
# Main module target - Alway static
# ------------------------------------------------------------------------------

add_library(${META_MODULE_TARGET} STATIC)
add_library(${META_MODULE_TARGET_ALIAS} ALIAS ${META_MODULE_TARGET})
set_target_properties(
  ${META_MODULE_TARGET}
  PROPERTIES
    OUTPUT_NAME
      $<IF:$<BOOL:${BUILD_SHARED_LIBS}>,${META_MODULE_NAME},${META_MODULE_NAME}-static>
    VERSION
      ${META_VERSION}
    SOVERSION
      ${META_VERSION_MAJOR}
    PROJECT_LABEL
      ${META_MODULE_NAME}
)

target_sources(
  ${META_MODULE_TARGET}
  PRIVATE
    "gtest_main.cpp"
    "LoadedModule.cpp"
    "ScopedTempDir.cpp"
  INTERFACE
    FILE_SET HEADERS
    TYPE HEADERS
    BASE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}
    FILES
      "GTest.h"
      "LoadedModule.h"
      "ScopedLogCapture.h"
      "ScopedStreamCapture.h"
      "ScopedTempDir.h"
      "TempDirTest.h"
      "TestPathFinder.h"
)

# Set include directories
target_include_directories(
  ${META_MODULE_TARGET}
  INTERFACE
    # Includes will have the following format: #include <Oxygen/OxCo/Logging.h>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/../..>
    $<INSTALL_INTERFACE:include>
)

set_target_properties(
  ${META_MODULE_TARGET}
  PROPERTIES
    FOLDER
      "Testing"
    OUTPUT_NAME
      "${META_MODULE_NAME}"
)

target_compile_features(${META_MODULE_TARGET} INTERFACE cxx_std_20)
target_compile_options(
  ${META_MODULE_TARGET}
  PRIVATE
    $<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/wd4702> # Unreachable code
)
target_link_libraries(
  ${META_MODULE_TARGET}
  PUBLIC
    oxygen::base
    GTest::gtest
    GTest::gmock
    ${CMAKE_DL_LIBS}
)

# ==============================================================================
# Deployment instructions
# ==============================================================================

# oxygen_module_install(
#   EXPORT ${META_MODULE_NAMESPACE}
#   TARGETS
#     ${META_MODULE_TARGET}
# )

asap_pop_module("${META_MODULE_NAME}")
