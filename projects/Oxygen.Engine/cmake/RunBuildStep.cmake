# Distributed under the 3-Clause BSD License. See accompanying file LICENSE.
# SPDX-License-Identifier: BSD-3-Clause

# Included by a script oxygen_write_step_script() generated: runs its commands in
# order and ends with the exit code of the first one that fails.
foreach(_index RANGE 1 ${OXYGEN_STEP_COMMAND_COUNT})
  execute_process(
    COMMAND
      ${OXYGEN_STEP_COMMAND_${_index}}
    RESULT_VARIABLE _result
  )
  if(NOT "${_result}" MATCHES "^-?[0-9]+$")
    # Not started, or ended by an exception: the result says which.
    list(JOIN OXYGEN_STEP_COMMAND_${_index} " " _command)
    message(FATAL_ERROR "${_result}: ${_command}")
  endif()
  if(NOT _result EQUAL 0)
    cmake_language(EXIT "${_result}")
  endif()
endforeach()
