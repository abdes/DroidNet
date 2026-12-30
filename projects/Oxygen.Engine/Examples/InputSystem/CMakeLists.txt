# ===-----------------------------------------------------------------------===#
# Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
# copy at https://opensource.org/licenses/BSD-3-Clause.
# SPDX-License-Identifier: BSD-3-Clause
# ===-----------------------------------------------------------------------===#

# ------------------------------------------------------------------------------
# Meta information about the this module
# ------------------------------------------------------------------------------

asap_module_declare(
  MODULE_NAME "Oxygen.Examples.InputSystem"
  DESCRIPTION
    [=[
Plays a cooked scene and shows beside it what becomes of its input: the sets of
keys that are on, and for each action when its keys were down, and when it
started, triggered, completed or was canceled. It reads all of this from the
input system, so it works for any scene. It can press the keys of an action by
itself, the right way or the wrong way.
]=]
)
asap_push_module("${META_MODULE_NAME}")

# ------------------------------------------------------------------------------
# Dependencies
# ------------------------------------------------------------------------------

# ==============================================================================
# Build instructions
# ==============================================================================

# -- Input System Example ------------------------------------------------------

add_executable(
  ${META_MODULE_TARGET}
  "main_impl.cpp"
  "Gesture.h"
  "Gesture.cpp"
  "InputView.h"
  "InputView.cpp"
  "InputWatch.h"
  "InputWatch.cpp"
  "MainModule.h"
  "MainModule.cpp"
)
set_target_properties(
  ${META_MODULE_TARGET}
  PROPERTIES
    FOLDER
      "Examples"
    OUTPUT_NAME
      ${META_MODULE_NAME}
)
target_include_directories(
  ${META_MODULE_TARGET}
  PRIVATE
    ${OXYGEN_EXAMPLES_SOURCE_DIR}
)
target_link_libraries(
  ${META_MODULE_TARGET}
  PRIVATE
    oxygen::host-main
    oxygen::examples-demoshell
    oxygen::platform
    oxygen::input
    oxygen::core
    oxygen::clap
    oxygen::engine
    oxygen::imgui
    oxygen::graphics-direct3d12
    oxygen::vortex
    oxygen::loader
    oxygen::physicsmodule
    oxygen::scene
    oxygen::scenesync
    oxygen::scripting
)

# -- Utility to dump SDL3 code names -------------------------------------------

find_package(SDL3 CONFIG REQUIRED)

set(program_name "Oxygen.Tools.Sdl.PrintCodeNames")
add_executable(${program_name} "print_sdl_code_names.cpp")
set_target_properties(
  ${program_name}
  PROPERTIES
    FOLDER
      "Tools"
)
target_link_libraries(${program_name} PRIVATE SDL3::SDL3)

# ==============================================================================
# Deployment instructions
# ==============================================================================

asap_pop_module("${META_MODULE_NAME}")
