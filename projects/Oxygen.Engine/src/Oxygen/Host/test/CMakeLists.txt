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

add_executable("Oxygen.Host.LinkTest" "Link_test.cpp")
set_target_properties(
  "Oxygen.Host.LinkTest"
  PROPERTIES
    FOLDER
      "Testing"
)
target_link_libraries("Oxygen.Host.LinkTest" PRIVATE oxygen::host)
add_test(NAME "Oxygen.Host.LinkTest" COMMAND "Oxygen.Host.LinkTest")

# -- GTest Test Programs -------------------------------------------------------

include(GTestHelpers)

m_gtest_program(
  Host
  SOURCES
    "InputCommands_test.cpp"
    "MainViewOptions_test.cpp"
    "PersistenceLock_test.cpp"
    "PngEncoder_test.cpp"
    "RuntimeCli_test.cpp"
    "SceneInput_test.cpp"
    "SceneStage_test.cpp"
    "SnapshotCommand_test.cpp"
    "ViewPublisher_test.cpp"
    "ViewSnapshots_test.cpp"
)
target_link_libraries(
  Oxygen.Host.Host.Tests
  PRIVATE
    oxygen::data
    oxygen::input
    oxygen::platform-input
    spng::spng_static
)
add_dependencies(Oxygen.Host.Host.Tests oxygen-graphics-headless)

# Runs whole programs with the headless backend, one after the other.
m_gtest_program(RunHost SOURCES "RunHost_test.cpp")
add_dependencies(Oxygen.Host.RunHost.Tests oxygen-graphics-headless)

m_gtest_program(WindowlessHost GPU SOURCES "WindowlessHost_test.cpp")
add_dependencies(Oxygen.Host.WindowlessHost.Tests oxygen-graphics-direct3d12)
