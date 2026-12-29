# Distributed under the 3-Clause BSD License. See accompanying file LICENSE.
# SPDX-License-Identifier: BSD-3-Clause

include_guard(GLOBAL)

# Write the commands of a build step to a script.
#
#   oxygen_write_step_script(<output-variable> NAME <name>
#     COMMAND <command> [<argument>...]
#     [COMMAND <command> [<argument>...]]...)
#
# Ninja prints a failed step's whole command line. A step of several commands,
# or one behind a runtime launcher, is thousands of characters that hide what
# the tool said. Run the script instead, and depend on it, so that a changed
# command runs the step again:
#
#   add_custom_command(
#     OUTPUT <stamp>
#     COMMAND "${CMAKE_COMMAND}" -P "${<output-variable>}"
#     DEPENDS "${<output-variable>}" ...)
#
# <output-variable> receives the script, in the calling directory's binary
# directory. Arguments may use generator expressions; as with
# COMMAND_EXPAND_LISTS, one that gives a list becomes several arguments. Each
# configuration then has a script of its own. Commands without one share one
# script, so a step whose output all configurations share runs once for all.
# The commands run in the step's working directory, and the step ends at the
# first one that fails, with its exit code. A target a command runs is no
# dependency of the step by itself: name it in DEPENDS.
function(oxygen_write_step_script output)
  cmake_parse_arguments(PARSE_ARGV 1 arg "" "NAME" "COMMAND")
  if(NOT arg_NAME OR NOT arg_COMMAND)
    message(FATAL_ERROR "oxygen_write_step_script() needs a NAME and a COMMAND")
  endif()
  # Parsing merges repeated COMMAND values, so the commands are told apart here.
  # Joining with `;` restores a generator expression that holds one.
  set(_count 0)
  foreach(_argument IN LISTS ARGN)
    if(_argument STREQUAL "COMMAND")
      math(EXPR _count "${_count} + 1")
      set(_command_${_count} "")
    elseif(_count GREATER 0)
      list(APPEND _command_${_count} "${_argument}")
    endif()
  endforeach()
  set(_content "set(OXYGEN_STEP_COMMAND_COUNT ${_count})\n")
  foreach(_index RANGE 1 ${_count})
    string(
      APPEND
      _content
      "set(OXYGEN_STEP_COMMAND_${_index} [==[${_command_${_index}}]==])\n"
    )
  endforeach()
  string(
    APPEND
    _content
    "include([==[${CMAKE_CURRENT_FUNCTION_LIST_DIR}/RunBuildStep.cmake]==])\n"
  )
  set(_script "${CMAKE_CURRENT_BINARY_DIR}/${arg_NAME}")
  if(_content MATCHES "\\$<")
    string(APPEND _script "-$<CONFIG>")
  endif()
  string(APPEND _script ".cmake")
  file(GENERATE OUTPUT "${_script}" CONTENT "${_content}")
  set(${output} "${_script}" PARENT_SCOPE)
endfunction()
