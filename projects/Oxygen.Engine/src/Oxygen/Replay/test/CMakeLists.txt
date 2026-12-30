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

# -- GTest Test Programs -------------------------------------------------------

include(GTestHelpers)

m_gtest_program(ReplayModule SOURCES "ReplayModule_test.cpp")
target_link_libraries(
  Oxygen.Replay.ReplayModule.Tests
  PRIVATE
    oxygen::loader
    oxygen::platform
    oxygen::scene
)
add_dependencies(Oxygen.Replay.ReplayModule.Tests oxygen-graphics-headless)

m_gtest_program(Recorder SOURCES "Recorder_test.cpp")
target_link_libraries(Oxygen.Replay.Recorder.Tests PRIVATE oxygen::serio)
