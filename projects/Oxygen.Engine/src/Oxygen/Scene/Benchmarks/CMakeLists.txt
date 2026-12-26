# ===-----------------------------------------------------------------------===#
# Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
# copy at https://opensource.org/licenses/BSD-3-Clause.
# SPDX-License-Identifier: BSD-3-Clause
# ===-----------------------------------------------------------------------===#

# ------------------------------------------------------------------------------
# Dependencies
# ------------------------------------------------------------------------------

find_package(benchmark CONFIG REQUIRED)

# ==============================================================================
# Build instructions
# ==============================================================================

macro(m_benchmark_program name)
  set(program_name "Oxygen.Scene.${name}.Benchmarks")
  set(sources ${name}_bench.cpp)

  add_executable(${program_name} ${sources})
  set_target_properties(
    ${program_name}
    PROPERTIES
      FOLDER
        "Benchmarks"
  )
  source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${sources})

  target_link_libraries(
    ${program_name}
    PRIVATE
      benchmark::benchmark
      benchmark::benchmark_main
      oxygen::scene
  )
endmacro()

m_benchmark_program(SceneTraversal)
m_benchmark_program(SceneUpdate)
