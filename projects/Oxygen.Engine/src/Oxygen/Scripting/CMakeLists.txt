# ===-----------------------------------------------------------------------===#
# Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
# copy at https://opensource.org/licenses/BSD-3-Clause.
# SPDX-License-Identifier: BSD-3-Clause
# ===-----------------------------------------------------------------------===#

# ------------------------------------------------------------------------------
# Meta information about the this module
# ------------------------------------------------------------------------------

asap_module_declare(
  MODULE_NAME "Oxygen.Scripting"
  DESCRIPTION "Oxygen scripting module"
)
asap_push_module("${META_MODULE_NAME}")

# ------------------------------------------------------------------------------
# Dependencies
# ------------------------------------------------------------------------------

find_package(Luau CONFIG REQUIRED)

# ==============================================================================
# Build instructions
# ==============================================================================

# ------------------------------------------------------------------------------
# Main module target
# ------------------------------------------------------------------------------

add_library(${META_MODULE_TARGET})
add_library(${META_MODULE_TARGET_ALIAS} ALIAS ${META_MODULE_TARGET})
set_target_properties(
  ${META_MODULE_TARGET}
  PROPERTIES
    DEFINE_SYMBOL
      "OXGN_SCRP_EXPORTS"
    OUTPUT_NAME
      $<IF:$<BOOL:${BUILD_SHARED_LIBS}>,${META_MODULE_NAME},${META_MODULE_NAME}-static>
    VERSION
      ${META_VERSION}
    SOVERSION
      ${META_VERSION_MAJOR}
    PROJECT_LABEL
      ${META_MODULE_NAME}
)

set(
  OXYGEN_SCRIPTING_HEADERS
  "api_export.h"
  "Attachment/SceneScriptAttachment.h"
  "Attachment/ScriptOverrideCheck.h"
  "Attachment/SlotCodeProvider.h"
  "Bindings/BindingRegistry.h"
  "Bindings/BindingTable.h"
  "Bindings/Contracts/BindingDescription.h"
  "Bindings/Contracts/IScriptBindingPack.h"
  "Bindings/LuaBindingCommon.h"
  "Bindings/LuauDefinitions.h"
  "Api/Content/ContentAsyncBindings.h"
  "Api/Content/BindingPack.h"
  "Api/Content/ContentBindings.h"
  "Api/Content/ContentBindingsCommon.h"
  "Api/Content/ContentLifecycleBindings.h"
  "Api/Content/ContentProceduralBindings.h"
  "Api/Content/ContentQueryBindings.h"
  "Api/Content/ContentUserdataBindings.h"
  "Api/Physics/BindingPack.h"
  "Api/Physics/PhysicsBindingsCommon.h"
  "Api/Physics/PhysicsBodyBindings.h"
  "Api/Physics/PhysicsCharacterBindings.h"
  "Api/Physics/PhysicsShapeBindings.h"
  "Api/Physics/PhysicsQueryBindings.h"
  "Api/Physics/PhysicsEventsBindings.h"
  "Api/Physics/PhysicsConstantsBindings.h"
  "Api/Physics/PhysicsAggregateBindings.h"
  "Api/Physics/PhysicsArticulationBindings.h"
  "Api/Physics/PhysicsJointBindings.h"
  "Api/Physics/PhysicsVehicleBindings.h"
  "Api/Physics/PhysicsSoftBodyBindings.h"
  "Api/Scene/BindingPack.h"
  "Api/Scene/SceneBindings.h"
  "Api/Scene/SceneEnvironmentBindings.h"
  "Api/Scene/SceneNodeBindings.h"
  "Bindings/ScriptPhase.h"
  "Compilers/LuauScriptCompiler.h"
  "Compilers/ScriptCompileKey.h"
  "Execution/CompiledScriptExecutable.h"
  "Execution/FailedScriptExecutable.h"
  "Input/ActionEdges.h"
  "Input/InputScriptEventBridge.h"
  "IScriptSourceResolver.h"
  "Module/Dice.h"
  "Module/RuntimeDiagnostics.h"
  "Module/ScriptSourceReload.h"
  "Module/DeclaredName.h"
  "Module/ScriptingModule.h"
  "Resolver/EmbeddedSourceResolver.h"
  "Resolver/ExternalFileResolver.h"
  "Resolver/ScriptSourceResolver.h"
)
# A header in a folder of Api/ is an area of the script API. Beside it are its
# source, unless it has only constants, and two generated files, which the build
# fills when they are empty. What is written by hand for Luau has other names.
file(
  GLOB _script_api_headers
  CONFIGURE_DEPENDS
  RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/Api/*/*.h"
)
list(
  FILTER _script_api_headers
  EXCLUDE
  REGEX
    "/(Generated\\.[^/]*|Handles|RayHandle|SameNode|ScriptValues|ShownNodes|AssetChoices|ComponentSettings|DeclaredNames|ListeningTo|[^/]*Bindings(Common)?|BindingPack)\\.h$"
)
set(OXYGEN_SCRIPT_API_HEADERS "Api/Generated.ScriptApi.h")
set(OXYGEN_SCRIPT_API_SOURCES "")
set(_script_api_outputs "Api/Generated.ScriptApi.h")
foreach(_header IN LISTS _script_api_headers)
  cmake_path(GET _header PARENT_PATH _folder)
  cmake_path(GET _header STEM _name)
  set(
    _generated
    "${_folder}/Generated.${_name}.h"
    "${_folder}/Generated.${_name}.cpp"
  )
  list(
    APPEND
    OXYGEN_SCRIPT_API_HEADERS
    "${_header}"
    "${_folder}/Generated.${_name}.h"
  )
  list(APPEND OXYGEN_SCRIPT_API_SOURCES "${_folder}/Generated.${_name}.cpp")
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_folder}/${_name}.cpp")
    list(APPEND OXYGEN_SCRIPT_API_SOURCES "${_folder}/${_name}.cpp")
  endif()
  list(APPEND _script_api_outputs ${_generated})
endforeach()
list(TRANSFORM _script_api_headers PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/")
list(TRANSFORM _script_api_outputs PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/")
foreach(_output IN LISTS _script_api_outputs)
  if(NOT EXISTS "${_output}")
    file(TOUCH "${_output}")
  endif()
endforeach()
# Headers of the binding packs only used by this target's own sources; they are
# not part of the installed header set.
set(
  OXYGEN_SCRIPTING_PRIVATE_HEADERS
  ${OXYGEN_SCRIPT_API_HEADERS}
  "Api/Scene/AssetChoices.h"
  "Api/Scene/ComponentSettings.h"
  "Api/Scene/DeclaredNames.h"
  "Api/Scene/Handles.h"
  "Api/Scene/RayHandle.h"
  "Api/Scene/ListeningTo.h"
  "Api/Scene/MessageBindings.h"
  "Api/Scene/SameNode.h"
  "Api/Scene/ScriptParamsBindings.h"
  "Api/Scene/ScriptValues.h"
  "Api/Scene/ShownNodes.h"
  "Attachment/ScriptName.h"
  "Bindings/ApiSearch.h"
  "Bindings/Bridge/Call.h"
  "Bindings/Bridge/CallObserver.h"
  "Bindings/Bridge/Conversion.h"
  "Bindings/Bridge/Description.h"
  "Bindings/Bridge/DescriptionBuilder.h"
  "Bindings/Bridge/Handle.h"
  "Bindings/Bridge/Listening.h"
  "Bindings/Bridge/Members.h"
  "Bindings/Bridge/Mistakes.h"
  "Bindings/Bridge/PermitIssuer.h"
  "Bindings/Bridge/StackValue.h"
  "Bindings/Bridge/TypeDefinitions.h"
  "Bindings/DefinitionComment.h"
  "Bindings/EventRuntime.h"
  "Bindings/ScriptTables.h"
  "Bindings/StackGuard.h"
  "Bindings/Vocabulary/Changes.h"
  "Bindings/Vocabulary/LuauType.h"
  "Bindings/Vocabulary/MayLeaveOut.h"
  "Bindings/Vocabulary/Mistake.h"
  "Bindings/Vocabulary/Names.h"
  "Bindings/Vocabulary/OrNil.h"
  "Bindings/Vocabulary/Permit.h"
  "Bindings/Vocabulary/Callback.h"
  "Bindings/Vocabulary/ListenOptions.h"
  "Bindings/Vocabulary/Refusal.h"
  "Bindings/Vocabulary/RunCommand.h"
  "Bindings/Vocabulary/Settings.h"
  "Bindings/Vocabulary/WhileThere.h"
  "Api/Core/BindingPack.h"
  "Api/Core/Handles.h"
  "Api/Core/QuatBindings.h"
  "Api/Input/BindingPack.h"
  "Api/Input/Handles.h"
  "Monitor/ApiCallWatcher.h"
  "Monitor/ScriptCallMonitor.h"
  "Monitor/ValueText.h"
)
set(
  OXYGEN_SCRIPTING_PRIVATE_SOURCES
  ${OXYGEN_SCRIPT_API_SOURCES}
  "Attachment/SceneScriptAttachment.cpp"
  "Attachment/ScriptName.cpp"
  "Attachment/ScriptOverrideCheck.cpp"
  "Attachment/SlotCodeProvider.cpp"
  "Bindings/ApiSearch.cpp"
  "Bindings/BindingRegistry.cpp"
  "Bindings/BindingTable.cpp"
  "Bindings/Bridge/DescriptionBuilder.cpp"
  "Bindings/Bridge/Members.cpp"
  "Bindings/Bridge/Mistakes.cpp"
  "Bindings/DefinitionComment.cpp"
  "Bindings/EventRuntime.cpp"
  "Bindings/LuaBindingCommon.cpp"
  "Bindings/LuauDefinitions.cpp"
  "Api/Content/ContentAsyncBindings.cpp"
  "Api/Content/BindingPack.cpp"
  "Api/Content/ContentBindings.cpp"
  "Api/Content/ContentBindingsCommon.cpp"
  "Api/Content/ContentLifecycleBindings.cpp"
  "Api/Content/ContentProceduralBindings.cpp"
  "Api/Content/ContentQueryBindings.cpp"
  "Api/Content/ContentUserdataBindings.cpp"
  "Api/Core/BindingPack.cpp"
  "Api/Core/QuatBindings.cpp"
  "Api/Input/BindingPack.cpp"
  "Api/Physics/BindingPack.cpp"
  "Api/Physics/PhysicsBindingsCommon.cpp"
  "Api/Physics/PhysicsBodyBindings.cpp"
  "Api/Physics/PhysicsCharacterBindings.cpp"
  "Api/Physics/PhysicsShapeBindings.cpp"
  "Api/Physics/PhysicsQueryBindings.cpp"
  "Api/Physics/PhysicsEventsBindings.cpp"
  "Api/Physics/PhysicsConstantsBindings.cpp"
  "Api/Physics/PhysicsAggregateBindings.cpp"
  "Api/Physics/PhysicsArticulationBindings.cpp"
  "Api/Physics/PhysicsJointBindings.cpp"
  "Api/Physics/PhysicsVehicleBindings.cpp"
  "Api/Physics/PhysicsSoftBodyBindings.cpp"
  "Api/Scene/AssetChoices.cpp"
  "Api/Scene/BindingPack.cpp"
  "Api/Scene/DeclaredNames.cpp"
  "Api/Scene/ListeningTo.cpp"
  "Api/Scene/MessageBindings.cpp"
  "Api/Scene/SceneBindings.cpp"
  "Api/Scene/SceneEnvironmentBindings.cpp"
  "Api/Scene/SceneNodeBindings.cpp"
  "Api/Scene/ScriptParamsBindings.cpp"
  "Api/Scene/ScriptValues.cpp"
  "Api/Scene/ShownNodes.cpp"
  "Bindings/ScriptPhase.cpp"
  "Bindings/ScriptTables.cpp"
  "Bindings/Vocabulary/Permit.cpp"
  "Bindings/Vocabulary/RunCommand.cpp"
  "Compilers/LuauScriptCompiler.cpp"
  "Compilers/ScriptCompileKey.cpp"
  "Input/ActionEdges.cpp"
  "Input/InputScriptEventBridge.cpp"
  "Module/Dice.cpp"
  "Module/RuntimeDiagnostics.cpp"
  "Module/ScriptSourceReload.cpp"
  "Module/ScriptingModule.cpp"
  "Module/ScriptingModuleCommands.cpp"
  "Monitor/ApiCallWatcher.cpp"
  "Monitor/ScriptCallMonitor.cpp"
  "Monitor/ValueText.cpp"
  "Resolver/EmbeddedSourceResolver.cpp"
  "Resolver/ExternalFileResolver.cpp"
  "Resolver/ScriptSourceResolver.cpp"
)

add_subdirectory("Analysis")

target_sources(
  ${META_MODULE_TARGET}
  PRIVATE
    ${OXYGEN_SCRIPTING_PRIVATE_SOURCES}
    ${OXYGEN_SCRIPTING_PRIVATE_HEADERS}
    ${OXYGEN_SCRIPTING_HEADERS}
  PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${OXYGEN_SOURCE_DIR}"
    FILES ${OXYGEN_SCRIPTING_HEADERS}
)

# Analysis/ is its own module (Oxygen.Scripting.Analysis).
arrange_target_files_for_ide(
  ${META_MODULE_TARGET}
  EXCLUDE_PATTERNS
    "^analysis/"
)

target_compile_features(${META_MODULE_TARGET} PUBLIC cxx_std_20)
target_compile_definitions(
  ${META_MODULE_TARGET}
  PRIVATE
    $<$<PLATFORM_ID:Windows>:WIN32_LEAN_AND_MEAN>
    $<$<PLATFORM_ID:Windows>:NOMINMAX>
  PUBLIC
    $<$<NOT:$<BOOL:${BUILD_SHARED_LIBS}>>:OXGN_SCRP_STATIC>
)

target_link_libraries(
  ${META_MODULE_TARGET}
  PUBLIC
    Luau::Compiler
    Luau::VM
    oxygen::base
    oxygen::config
    oxygen::core
    oxygen::data
    oxygen::engine
    oxygen::scene
  PRIVATE
    oxygen::content
    oxygen::input
    oxygen::physicsmodule
)

# ------------------------------------------------------------------------------
# Names of the script API
# ------------------------------------------------------------------------------

# ScriptApiCodeGen reads the headers of the script API and writes their names and
# bindings into the source tree, where they are versioned. It needs Clang only
# when one of the headers in its manifest has changed. A stamp in the build tree
# is the only declared output, so Clean never deletes the versioned files, and a
# file that did not change compiles nothing again.
set(_script_api_tool_dir "${CMAKE_CURRENT_SOURCE_DIR}/Tools/ScriptApiCodeGen")
file(
  GLOB _script_api_tool_scripts
  CONFIGURE_DEPENDS
  "${_script_api_tool_dir}/src/script_api_codegen/*.py"
)
list(
  TRANSFORM _script_api_headers
  PREPEND
    "--header="
  OUTPUT_VARIABLE _script_api_header_arguments
)

# What Clang needs to read a header as the module does, one argument on a line.
# CMake writes the file for each language of the project; the one of C++ is used.
set(_script_api_dir "${CMAKE_CURRENT_BINARY_DIR}/script_api")
set(
  _script_api_arguments
  "${_script_api_dir}/$<CONFIG>/CXX/clang_arguments.txt"
)
set(
  _script_api_includes
  "$<FILTER:$<TARGET_PROPERTY:INCLUDE_DIRECTORIES>,EXCLUDE,^$>"
)
set(
  _script_api_definitions
  "$<FILTER:$<TARGET_PROPERTY:COMPILE_DEFINITIONS>,EXCLUDE,^$>"
)
file(
  GENERATE
  OUTPUT
  "${_script_api_dir}/$<CONFIG>/$<COMPILE_LANGUAGE>/clang_arguments.txt"
  CONTENT
    "-xc++
-std=c++23
-fno-rtti
$<$<CXX_COMPILER_ID:MSVC>:--target=x86_64-pc-windows-msvc
-fms-compatibility
-fms-extensions
-D_MT
-D_DLL
>$<LIST:JOIN,$<LIST:TRANSFORM,${_script_api_includes},PREPEND,-I>,
>
$<LIST:JOIN,$<LIST:TRANSFORM,${_script_api_definitions},PREPEND,-D>,
>
"
  TARGET ${META_MODULE_TARGET}
)
set(_script_api_stamp "${_script_api_dir}/script_api.stamp")
add_custom_command(
  OUTPUT
    ${_script_api_stamp}
  COMMAND
    ${Python3_EXECUTABLE} -m script_api_codegen.cli --source-root
    "${OXYGEN_SOURCE_DIR}" ${_script_api_header_arguments} --api-dir
    "${CMAKE_CURRENT_SOURCE_DIR}/Api" --bindings-dir
    "${CMAKE_CURRENT_SOURCE_DIR}/Bindings" --arguments-file
    "${_script_api_arguments}" --depfile "${_script_api_stamp}.d"
    --depfile-target "${_script_api_stamp}"
  COMMAND
    ${CMAKE_COMMAND} -E touch ${_script_api_stamp}
  DEPENDS
    ${_script_api_headers}
    ${_script_api_outputs}
    "${CMAKE_CURRENT_SOURCE_DIR}/Api/Generated.Manifest.json"
    ${_script_api_tool_scripts}
    "${_script_api_tool_dir}/pyproject.toml"
    "${OXYGEN_PYTHON_LOCKFILE}"
  DEPFILE "${_script_api_stamp}.d"
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
  COMMENT
    "[ScriptApiCodeGen] Checking the names of the script API (source tree)"
  VERBATIM
)
add_custom_target(oxygen-script_api_gen DEPENDS ${_script_api_stamp})
add_dependencies(${META_MODULE_TARGET} oxygen-script_api_gen)

# ------------------------------------------------------------------------------
# Luau definitions of the scripting API
# ------------------------------------------------------------------------------

# oxygen.d.luau is generated from the binding registrations, never edited. The
# tool rewrites it only when it changes; it sits next to the binaries in the
# build tree and in share/oxygen/scripting in the SDK.
add_executable(oxygen-scripting-definitions "Tools/WriteDefinitions.cpp")
set_target_properties(
  oxygen-scripting-definitions
  PROPERTIES
    OUTPUT_NAME
      "Oxygen.Scripting.Definitions"
    FOLDER
      "Tools"
)
target_link_libraries(
  oxygen-scripting-definitions
  PRIVATE
    ${META_MODULE_TARGET}
    oxygen::serio
)
set(
  OXYGEN_SCRIPTING_DEFINITIONS_FILE
  "$<TARGET_FILE_DIR:oxygen-scripting-definitions>/oxygen.d.luau"
)
add_custom_target(
  oxygen-scripting-definitions-file
  ALL
  COMMAND
    oxygen-scripting-definitions "${OXYGEN_SCRIPTING_DEFINITIONS_FILE}"
  DEPENDS
    oxygen-scripting-definitions
  COMMENT "Writing oxygen.d.luau ($<CONFIG>)"
  VERBATIM
)
set_target_properties(
  oxygen-scripting-definitions-file
  PROPERTIES
    FOLDER
      "Tools"
)

if(OXYGEN_INSTALL)
  oxygen_install_requires(oxygen-scripting-definitions-file)
  # install-sdk: generated oxygen-scripting-definitions-file
  install(
    FILES
      "${OXYGEN_SCRIPTING_DEFINITIONS_FILE}"
    DESTINATION "${OXYGEN_INSTALL_DATA}/scripting"
    COMPONENT Oxygen_data
  )
endif()

# ------------------------------------------------------------------------------
# Tests
# ------------------------------------------------------------------------------

if(OXYGEN_BUILD_TESTS)
  add_subdirectory("test")
  add_subdirectory("Tools/ScriptApiCodeGen")
endif()

# ==============================================================================
# Deployment instructions
# ==============================================================================

oxygen_module_install(
  EXPORT ${META_MODULE_NAMESPACE}
  TARGETS
    ${META_MODULE_TARGET}
)

asap_pop_module("${META_MODULE_NAME}")
