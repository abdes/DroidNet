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

add_executable("Oxygen.Config.LinkTest" "Link_test.cpp")
set_target_properties(
  "Oxygen.Config.LinkTest"
  PROPERTIES
    FOLDER
      "Testing"
)
target_link_libraries("Oxygen.Config.LinkTest" PRIVATE oxygen::config)
add_test(NAME "Oxygen.Config.LinkTest" COMMAND "Oxygen.Config.LinkTest")

# -- GTest Test Programs -------------------------------------------------------

include(GTestHelpers)

m_gtest_program(
  Config
  SOURCES
    "EngineConfig_test.cpp"
    "GraphicsConfig_test.cpp"
    "PathFinder_test.cpp"
    "Workspace_test.cpp"
)
