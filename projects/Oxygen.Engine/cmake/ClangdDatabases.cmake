# Distributed under the 3-Clause BSD License. See accompanying file LICENSE.
# SPDX-License-Identifier: BSD-3-Clause

# Keeps clangd's per-configuration compilation databases in step with CMake's
# export. Explicit configures split them (tools/build-tree.ps1, the VS Code
# post-configure task), but a build that regenerates the tree itself, such as
# the glob re-check after a source file is added, rewrites
# compile_commands.json without that step, leaving new files without a compile
# command for clangd and oxytidy.

include_guard(GLOBAL)

if(NOT CMAKE_EXPORT_COMPILE_COMMANDS OR NOT Python3_EXECUTABLE)
  return()
endif()
if(NOT CMAKE_GENERATOR MATCHES "^Ninja")
  return()
endif()

# From source: a build of a Conan package does not install the tools.
set(_oxygen_tools_source "${OXYGEN_PROJECT_SOURCE_DIR}/tools/oxytools/src")
set(
  _oxygen_clangd_command
  "${CMAKE_COMMAND}"
  -E
  env
  "PYTHONPATH=${_oxygen_tools_source}"
  "${Python3_EXECUTABLE}"
  -m
  oxytools.clangd_databases
)
set(_oxygen_clangd_stamp "${CMAKE_BINARY_DIR}/clangd/$<CONFIG>/.prepared")

add_custom_command(
  OUTPUT
    "${_oxygen_clangd_stamp}"
  COMMAND
    ${_oxygen_clangd_command} --build-dir "${CMAKE_BINARY_DIR}"
  COMMAND
    "${CMAKE_COMMAND}" -E touch "${_oxygen_clangd_stamp}"
  DEPENDS
    "${CMAKE_BINARY_DIR}/compile_commands.json"
    "${_oxygen_tools_source}/oxytools/clangd_databases.py"
  COMMENT "Refreshing clangd compilation databases"
  VERBATIM
)
add_custom_target(oxygen-clangd-databases ALL DEPENDS "${_oxygen_clangd_stamp}")

# The most recent build decides what an editor shows: it publishes the database
# of its configuration in out/clangd. It has no output, so every build runs it.
if(PROJECT_IS_TOP_LEVEL)
  add_custom_target(
    oxygen-clangd-selection
    ALL
    COMMAND
      ${_oxygen_clangd_command} --build-dir "${CMAKE_BINARY_DIR}" --select
      "$<CONFIG>"
    COMMENT "Selecting the clangd database of $<CONFIG>"
    VERBATIM
  )
  add_dependencies(oxygen-clangd-selection oxygen-clangd-databases)
endif()
