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

# Runs the engine through real frames on the headless graphics backend.
add_executable(Oxygen.Engine.Tick.Benchmarks "Tick_bench.cpp")
set_target_properties(
  Oxygen.Engine.Tick.Benchmarks
  PROPERTIES
    FOLDER
      "Benchmarks"
)
target_link_libraries(
  Oxygen.Engine.Tick.Benchmarks
  PRIVATE
    benchmark::benchmark
    benchmark::benchmark_main
    oxygen::engine
    oxygen::input
    oxygen::loader
    oxygen::physicsmodule
    oxygen::platform
    oxygen::scene
    oxygen::scenesync
)
add_dependencies(Oxygen.Engine.Tick.Benchmarks oxygen-graphics-headless)
