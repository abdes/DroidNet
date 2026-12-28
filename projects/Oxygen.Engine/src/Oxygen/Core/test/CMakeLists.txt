# ===-----------------------------------------------------------------------===#
# Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
# copy at https://opensource.org/licenses/BSD-3-Clause.
# SPDX-License-Identifier: BSD-3-Clause
# ===-----------------------------------------------------------------------===#

# ------------------------------------------------------------------------------
# Dependencies
# ------------------------------------------------------------------------------

find_package(GTest REQUIRED CONFIG)
find_package(nlohmann_json REQUIRED)

# ==============================================================================
# Build instructions
# ==============================================================================

# -- Library Link Test ---------------------------------------------------------

add_executable("Oxygen.Core.LinkTest" "Link_test.cpp")
set_target_properties(
  "Oxygen.Core.LinkTest"
  PROPERTIES
    FOLDER
      "Testing"
)
target_link_libraries("Oxygen.Core.LinkTest" PRIVATE oxygen::core)
add_test(NAME "Oxygen.Core.LinkTest" COMMAND "Oxygen.Core.LinkTest")

# -- GTest Test Programs -------------------------------------------------------

include(GTestHelpers)

m_gtest_program(AssetKey SOURCES "AssetKey_test.cpp")
m_gtest_program(Version SOURCES "Version_test.cpp")
m_gtest_program(SafeCall SOURCES "SafeCall_test.cpp")
m_gtest_program(BindlessHeaps SOURCES "BindlessHeaps_test.cpp")
target_link_libraries(
  "${META_MODULE_NAME}.BindlessHeaps.Tests"
  PRIVATE
    nlohmann_json::nlohmann_json
)
m_gtest_program(
  AnyCache
  SOURCES
    "AnyCache_test.cpp"
    "AnyCache_concurrency_test.cpp"
)
m_gtest_program(AnyCacheBudget SOURCES "AnyCache_Budget_test.cpp")
m_gtest_program(BindlessHandle SOURCES "BindlessHandle_test.cpp")
m_gtest_program(Bool32 SOURCES "Bool32_test.cpp")
m_gtest_program(FormatUtils SOURCES "FormatUtils_test.cpp")
m_gtest_program(Frame SOURCES "Frame_test.cpp")
m_gtest_program(ResolvedView SOURCES "ResolvedView_test.cpp")
m_gtest_program(NodeFrame SOURCES "NodeFrame_test.cpp")
m_gtest_program(PhaseRegistry SOURCES "PhaseRegistry_test.cpp")
m_gtest_program(ScriptCompileMode SOURCES "ScriptCompileMode_test.cpp")
m_gtest_program(ShaderRequestRules SOURCES "ShaderRequestRules_test.cpp")
m_gtest_program(TextureSampling SOURCES "TextureSampling_test.cpp")
m_gtest_program(TextureType SOURCES "TextureType_test.cpp")
m_gtest_program(
  Time
  SOURCES
    "Time/PhysicalClock_test.cpp"
    "Time/AuditClock_test.cpp"
    "Time/SimulationClock_test.cpp"
    "Time/PresentationClock_test.cpp"
    "Time/NetworkClock_test.cpp"
    "Time/Conversion_test.cpp"
)
