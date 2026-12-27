# ===-----------------------------------------------------------------------===#
# Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
# copy at https://opensource.org/licenses/BSD-3-Clause.
# SPDX-License-Identifier: BSD-3-Clause
# ===-----------------------------------------------------------------------===#

find_package(GTest REQUIRED CONFIG)

include(GTestHelpers)

m_gtest_program(
  RuntimeMotionProducerModule
  SOURCES
    "RuntimeMotionProducerModule_test.cpp"
)

# Runs the module among others, by the rules of the engine loop.
m_gtest_program(
  SceneObserverSyncModule
  SOURCES
    "SceneObserverSyncModule_test.cpp"
)
target_link_libraries(
  ${META_MODULE_NAME}.SceneObserverSyncModule.Tests
  PRIVATE
    oxygen::engine
)
