# ===-----------------------------------------------------------------------===#
# Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
# copy at https://opensource.org/licenses/BSD-3-Clause.
# SPDX-License-Identifier: BSD-3-Clause
# ===-----------------------------------------------------------------------===#

find_package(GTest REQUIRED CONFIG)
find_package(nlohmann_json_schema_validator REQUIRED)

include(GTestHelpers)
include(JsonSchemaHelpers)

gtest_program(
  "${META_MODULE_NAME}.Tests"
  SOURCES
    "GameRoute_test.cpp"
    "LaunchFile_test.cpp"
    "PlayerProtocol_test.cpp"
    "TimelineScale_test.cpp"
  DEPS
    nlohmann_json_schema_validator
    oxygen-player-core
    oxygen::testing
)
oxygen_embed_json_schemas(
  TARGET "${META_MODULE_NAME}.Tests"
  OUTPUT_HEADER
    "${CMAKE_BINARY_DIR}/generated/Oxygen/Player/test/PlayerProtocol_schema.h"
  NAMESPACE "oxygen::player::testing"
  INCLUDE_BASE_DIR "${CMAKE_BINARY_DIR}/generated"
  CHUNK_SIZE 8192
  SCHEMAS
    kPlayerProtocolSchema
    "${CMAKE_CURRENT_SOURCE_DIR}/../Schemas/oxygen.player-protocol.schema.json"
)

# Runs whole players with the headless backend, one after the other.
gtest_program(
  "${META_MODULE_NAME}.PlaySession.Tests"
  SOURCES
    "PlaySession_test.cpp"
  DEPS
    oxygen-player-core
    oxygen::testing
)
add_dependencies(
  "${META_MODULE_NAME}.PlaySession.Tests"
  oxygen-graphics-headless
)
