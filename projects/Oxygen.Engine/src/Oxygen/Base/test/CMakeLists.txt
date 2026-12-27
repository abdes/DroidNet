# ===-----------------------------------------------------------------------===#
# Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
# copy at https://opensource.org/licenses/BSD-3-Clause.
# SPDX-License-Identifier: BSD-3-Clause
# ===-----------------------------------------------------------------------===#

# ------------------------------------------------------------------------------
# Dependencies
# ------------------------------------------------------------------------------

# ==============================================================================
# Build instructions
# ==============================================================================

# -- Library Link Test ---------------------------------------------------------

add_executable("Oxygen.Base.LinkTest" "Link_test.cpp")
set_target_properties(
  "Oxygen.Base.LinkTest"
  PROPERTIES
    FOLDER
      "Testing"
)
target_link_libraries("Oxygen.Base.LinkTest" PRIVATE oxygen::base)
add_test(NAME "Oxygen.Base Link Test" COMMAND "Oxygen.Base.LinkTest")

# -- GTest Test Programs -------------------------------------------------------

include(GTestHelpers)

m_gtest_program(Macros SOURCES "Macros_test.cpp")
m_gtest_program(Config SOURCES "Platform_test.cpp")
m_gtest_program(Types SOURCES "Types_test.cpp")
m_gtest_program(StringUtils SOURCES "StringUtils_test.cpp")
m_gtest_program(Finally SOURCES "Finally_test.cpp")
m_gtest_program(ScopeGuard SOURCES "ScopeGuard_test.cpp")

if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
  m_gtest_program(
    WinUtils
    SOURCES
      "Exceptions_test.cpp"
      "ComError_test.cpp"
  )
else()
  # Keep the Windows-only test sources visible in IDE project trees on other
  # platforms, without compiling them into any test program.
  target_sources(
    Oxygen.Base.Types.Tests
    PRIVATE
      "Exceptions_test.cpp"
      "ComError_test.cpp"
  )
  set_source_files_properties(
    "Exceptions_test.cpp"
    "ComError_test.cpp"
    PROPERTIES
      HEADER_FILE_ONLY
        TRUE
  )
endif()

m_gtest_program(TypeList SOURCES "TypeList_test.cpp")

m_gtest_program(
  Resource
  SOURCES
    "Resource_test.cpp"
    "ResourceHandle_test.cpp"
)
m_gtest_program(
  ResourceTable
  SOURCES
    "ReadingDomain_test.cpp"
    "ResourceTable_test.cpp"
    "ResourceTable_stress_test.cpp"
)

m_gtest_program(StaticVector SOURCES "StaticVector_test.cpp")
m_gtest_program(Span SOURCES "Span_test.cpp")
m_gtest_program(
  Logging
  SOURCES
    "Logging_test.cpp"
    "Logging_vmodule_test.cpp"
)
m_gtest_program(
  StateMachine
  SOURCES
    "StateMachine_test.cpp"
    "StateMachine_doc_test.cpp"
)
m_gtest_program(NamedType SOURCES "NamedType_test.cpp")
m_gtest_program(ObserverPtr SOURCES "ObserverPtr_test.cpp")
m_gtest_program(
  EnumIndexArray
  SOURCES
    "EnumIndexArray_test.cpp"
    "EnumAsIndex_test.cpp"
)

# Hash utilities tests
m_gtest_program(Hash SOURCES "Hash_test.cpp")
m_gtest_program(Sha256 SOURCES "Sha256_test.cpp")
m_gtest_program(Crc32 SOURCES "Crc32_test.cpp")
m_gtest_program(Hex SOURCES "Hex_test.cpp")
m_gtest_program(Filesystem SOURCES "Filesystem_test.cpp")

m_gtest_program(NoInline SOURCES "NoInline_test.cpp")
m_gtest_program(Result SOURCES "Result_test.cpp")
m_gtest_program(SystemError SOURCES "SystemError_test.cpp")
m_gtest_program(ReturnAddress SOURCES "ReturnAddress_test.cpp")
m_gtest_program(Unreachable SOURCES "Unreachable_test.cpp")
m_gtest_program(Uuid SOURCES "Uuid_test.cpp")

# The program has a copy of the bell. Its plugins have copies of the bell and of
# the clock, and two of them were built from another version of the clock.
m_gtest_program(
  TrulyGlobal
  SOURCES
    "TrulyGlobal_test.cpp"
    "TrulyGlobal/Bell.cpp"
    "TrulyGlobal/Harbour.h"
)
set_target_properties(
  "Oxygen.Base.TrulyGlobal.Tests"
  PROPERTIES
    ENABLE_EXPORTS
      TRUE
)
function(add_truly_global_plugin _name)
  set(_plugin "Oxygen.Base.TrulyGlobal.Plugin${_name}")
  add_library(
    ${_plugin}
    MODULE
    "TrulyGlobal/Bell.cpp"
    "TrulyGlobal/Clock.cpp"
    "TrulyGlobal/Harbour.h"
    "TrulyGlobal/Plugin.cpp"
  )
  set_target_properties(
    ${_plugin}
    PROPERTIES
      FOLDER
        "Testing"
      CXX_VISIBILITY_PRESET
        hidden
  )
  target_link_libraries(${_plugin} PRIVATE oxygen::base)
  target_compile_definitions(${_plugin} PRIVATE ${ARGN})
  add_dependencies("Oxygen.Base.TrulyGlobal.Tests" ${_plugin})
  string(TOUPPER "${_name}" _upper_name)
  target_compile_definitions(
    "Oxygen.Base.TrulyGlobal.Tests"
    PRIVATE
      "OXYGEN_TEST_PLUGIN_${_upper_name}=\"$<TARGET_FILE:${_plugin}>\""
  )
endfunction()
add_truly_global_plugin(A)
add_truly_global_plugin(B)
add_truly_global_plugin(Early TEST_ASKS_WHILE_LOADING)
add_truly_global_plugin(Version TEST_NEXT_CLOCK_VERSION TEST_ONLY_ONE_BELL)
add_truly_global_plugin(Zone TEST_CLOCK_WITH_ZONE)

# -- Aggregate -----------------------------------------------------------------

# Builds every Base test program this platform defines; the list is collected
# so a new or platform-specific program needs no edit here.
get_directory_property(base_test_targets BUILDSYSTEM_TARGETS)
add_custom_target("Oxygen.Base.AllTests" DEPENDS ${base_test_targets})
set_target_properties(
  "Oxygen.Base.AllTests"
  PROPERTIES
    FOLDER
      "Testing"
)
