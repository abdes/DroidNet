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

add_executable("Oxygen.Composition.LinkTest" "Link_test.cpp")
set_target_properties(
  "Oxygen.Composition.LinkTest"
  PROPERTIES
    FOLDER
      "Testing"
)
target_link_libraries(
  "Oxygen.Composition.LinkTest"
  PRIVATE
    oxygen::base
    oxygen::composition
)
add_test(
  NAME "Oxygen.Composition Link Test"
  COMMAND
    "Oxygen.Composition.LinkTest"
)

# -- Global Initialization Tests -----------------------------------------------

add_subdirectory("GlobalInit")

# -- GTest Test Programs -------------------------------------------------------

include(GTestHelpers)

m_gtest_program(
  TypeSystem
  SOURCES
    "TypeSystem_test.cpp"
    "TypedObject_test.cpp"
    "TypeErased_test.cpp"
    "TypeAcrossModules_test.cpp"
    "TypeModules/Harbour.h"
)

# Two modules that the test loads while it runs. Both use the classes of
# Harbour.h. The second one compiles a copy of it from another folder, as a tool
# does that is compiled with installed headers.
set(_type_tests "Oxygen.Composition.TypeSystem.Tests")
set(_installed_headers "${CMAKE_CURRENT_BINARY_DIR}/TypeModules/installed")
configure_file(
  "TypeModules/Harbour.h"
  "${_installed_headers}/Harbour.h"
  COPYONLY
)
target_include_directories(
  ${_type_tests}
  PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/TypeModules"
)
foreach(_letter IN ITEMS A B)
  set(_module "Oxygen.Composition.TypeSystem.Module${_letter}")
  add_library(${_module} MODULE "TypeModules/Module${_letter}.cpp")
  set_target_properties(
    ${_module}
    PROPERTIES
      FOLDER
        "Testing"
  )
  target_link_libraries(${_module} PRIVATE oxygen::composition)
  add_dependencies(${_type_tests} ${_module})
  target_compile_definitions(
    ${_type_tests}
    PRIVATE
      "OXYGEN_TEST_MODULE_${_letter}=\"$<TARGET_FILE:${_module}>\""
  )
endforeach()
target_include_directories(
  "Oxygen.Composition.TypeSystem.ModuleA"
  PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/TypeModules"
)
target_include_directories(
  "Oxygen.Composition.TypeSystem.ModuleB"
  PRIVATE
    "${_installed_headers}"
)

# A module with the registry compiled into it, which has to stop the program.
set(_module "Oxygen.Composition.TypeSystem.SecondCopy")
add_library(
  ${_module}
  MODULE
  "TypeModules/SecondCopy.cpp"
  "../Object.cpp"
  "../TypeSystem.cpp"
)
set_target_properties(
  ${_module}
  PROPERTIES
    FOLDER
      "Testing"
    CXX_VISIBILITY_PRESET
      hidden
)
target_compile_definitions(${_module} PRIVATE OXGN_COM_EXPORTS)
target_include_directories(
  ${_module}
  PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/TypeModules"
)
target_link_libraries(${_module} PRIVATE oxygen::base)
add_dependencies(${_type_tests} ${_module})
target_compile_definitions(
  ${_type_tests}
  PRIVATE
    "OXYGEN_TEST_MODULE_SECOND_COPY=\"$<TARGET_FILE:${_module}>\""
)

m_gtest_program(ObjectMetadata SOURCES "ObjectMetadata_test.cpp")
m_gtest_program(
  ComponentStore
  SOURCES
    "ComponentStore_test.cpp"
    "HarbourComponents.h"
)
m_gtest_program(CompositionBasic SOURCES "Composition_Basic_test.cpp")
m_gtest_program(CompositionCloning SOURCES "Composition_Cloning_test.cpp")
m_gtest_program(CompositionDeps SOURCES "Composition_Dependency_test.cpp")
m_gtest_program(CompositionErrors SOURCES "Composition_ErrorHandling_test.cpp")
m_gtest_program(CompositionHybrid SOURCES "Composition_Hybrid_test.cpp")
m_gtest_program(CompositionPooled SOURCES "Composition_Pooled_test.cpp")
m_gtest_program(CompositionPrint SOURCES "Composition_PrintAndDebug_test.cpp")
m_gtest_program(
  CompositionThings
  SOURCES
    "Composition_Things_test.cpp"
    "HarbourComponents.h"
)
m_gtest_program(CompositionStress SOURCES "Composition_Stress_test.cpp")
m_gtest_program(
  CompositionModules
  SOURCES
    "Composition_Modules_test.cpp"
    "ComponentModules/Cargo.h"
    "HarbourComponents.h"
)

# Two modules, each with a component of its own. The one of the first lies in a
# table, and the one of the second has memory of its own.
foreach(_letter IN ITEMS A B)
  set(_module "Oxygen.Composition.CompositionModules.Cargo${_letter}")
  add_library(${_module} MODULE "ComponentModules/Cargo.cpp")
  set_target_properties(
    ${_module}
    PROPERTIES
      FOLDER
        "Testing"
  )
  target_link_libraries(${_module} PRIVATE oxygen::composition)
  add_dependencies("Oxygen.Composition.CompositionModules.Tests" ${_module})
  target_compile_definitions(
    "Oxygen.Composition.CompositionModules.Tests"
    PRIVATE
      "OXYGEN_TEST_CARGO_${_letter}=\"$<TARGET_FILE:${_module}>\""
  )
endforeach()
target_compile_definitions(
  "Oxygen.Composition.CompositionModules.CargoA"
  PRIVATE
    TEST_CARGO_IN_TABLE
)

add_custom_target(
  "Oxygen.Composition.AllTests"
  DEPENDS
    "Oxygen.Composition.TypeSystem.Tests"
    "Oxygen.Composition.ObjectMetadata.Tests"
    "Oxygen.Composition.ComponentStore.Tests"
    "Oxygen.Composition.CompositionBasic.Tests"
    "Oxygen.Composition.CompositionCloning.Tests"
    "Oxygen.Composition.CompositionDeps.Tests"
    "Oxygen.Composition.CompositionErrors.Tests"
    "Oxygen.Composition.CompositionHybrid.Tests"
    "Oxygen.Composition.CompositionPooled.Tests"
    "Oxygen.Composition.CompositionPrint.Tests"
    "Oxygen.Composition.CompositionThings.Tests"
    "Oxygen.Composition.CompositionStress.Tests"
    "Oxygen.Composition.CompositionModules.Tests"
    "Oxygen.Composition.GlobalInit.FromCompLib.Tests"
    "Oxygen.Composition.LinkTest"
)
set_target_properties(
  "Oxygen.Composition.AllTests"
  PROPERTIES
    FOLDER
      "Testing"
)
