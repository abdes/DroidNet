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

add_executable("Oxygen.Engine.LinkTest" "Link_test.cpp")
set_target_properties(
  "Oxygen.Engine.LinkTest"
  PROPERTIES
    FOLDER
      "Testing"
)
target_link_libraries(
  "Oxygen.Engine.LinkTest"
  PRIVATE
    oxygen::engine
    oxygen::loader
)
add_test(NAME "Oxygen.Engine.LinkTest" COMMAND "Oxygen.Engine.LinkTest")

# -- GTest Test Programs -------------------------------------------------------

include(GTestHelpers)

m_gtest_program(InputHandler SOURCES "InputHandler_test.cpp")
m_gtest_program(EngineModule SOURCES "EngineModule_test.cpp")
m_gtest_program(FrameContext SOURCES "FrameContext_test.cpp")
m_gtest_program(TimeManager SOURCES "TimeManager_test.cpp")
m_gtest_program(ScriptingLruEviction SOURCES "Scripting_LruEviction_test.cpp")
m_gtest_program(ScriptFileChanges SOURCES "ScriptFileChanges_test.cpp")
target_link_libraries(
  Oxygen.Engine.ScriptFileChanges.Tests
  PRIVATE
    oxygen::testing
)
m_gtest_program(
  ScriptingContracts
  SOURCES
    "ScriptCompileMode_contract_test.cpp"
)
m_gtest_program(
  ModuleManager
  SOURCES
    "ModuleManager_helpers.h"
    "ModuleManager_test.cpp"
    "ModuleManager_error_test.cpp"
    "ModuleManager_shutdown_test.cpp"
    "ModuleManager_subscribe_test.cpp"
    "AsyncEngine_api_test.cpp"
)

# Run the engine through real frames on the headless graphics backend.
# RunState checks pause, frame step and play sessions; EngineLoop checks
# pacing, timings and the removal of a failed module; Tick checks that a game
# with physics comes out the same at any number of pictures.
m_gtest_program(
  RunState
  SOURCES
    "EngineLoop_fixture.h"
    "HeadlessEngine.h"
    "RunState_test.cpp"
)
m_gtest_program(
  EngineLoop
  SOURCES
    "EngineLoop_fixture.h"
    "EngineLoop_test.cpp"
    "HeadlessEngine.h"
)
m_gtest_program(
  Tick
  SOURCES
    "EngineLoop_fixture.h"
    "HeadlessEngine.h"
    "Tick_test.cpp"
    "TicksOfFrames.h"
)
foreach(program IN ITEMS RunState EngineLoop Tick)
  target_link_libraries(
    Oxygen.Engine.${program}.Tests
    PRIVATE
      oxygen::input
      oxygen::loader
      oxygen::platform
  )
  add_dependencies(Oxygen.Engine.${program}.Tests oxygen-graphics-headless)
endforeach()
target_link_libraries(Oxygen.Engine.RunState.Tests PRIVATE oxygen::scene)
target_link_libraries(
  Oxygen.Engine.Tick.Tests
  PRIVATE
    oxygen::physicsmodule
    oxygen::scene
    oxygen::scenesync
)
