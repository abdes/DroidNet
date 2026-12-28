# ===-----------------------------------------------------------------------===#
# Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
# copy at https://opensource.org/licenses/BSD-3-Clause.
# SPDX-License-Identifier: BSD-3-Clause
# ===-----------------------------------------------------------------------===#

# -- Library Link Test ---------------------------------------------------------

add_executable("Oxygen.Control.LinkTest" "Link_test.cpp")
set_target_properties(
  "Oxygen.Control.LinkTest"
  PROPERTIES
    FOLDER
      "Testing"
)
target_link_libraries("Oxygen.Control.LinkTest" PRIVATE oxygen::control)
add_test(NAME "Oxygen.Control.LinkTest" COMMAND "Oxygen.Control.LinkTest")

# -- GTest Test Programs -------------------------------------------------------

include(GTestHelpers)

m_gtest_program(
  Control
  SOURCES
    "CommandDispatcher_test.cpp"
    "ControlServer_test.cpp"
    "EventLog_test.cpp"
)
target_link_libraries(
  Oxygen.Control.Control.Tests
  PRIVATE
    oxygen::console
    oxygen::engine
    oxygen::serio
    asio::asio
)
