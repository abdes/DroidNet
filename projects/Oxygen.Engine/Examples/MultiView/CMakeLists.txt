# ===-----------------------------------------------------------------------===#
# Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
# copy at https://opensource.org/licenses/BSD-3-Clause.
# SPDX-License-Identifier: BSD-3-Clause
# ===-----------------------------------------------------------------------===#

# ------------------------------------------------------------------------------
# Meta information about the this module
# ------------------------------------------------------------------------------

asap_module_declare(
  MODULE_NAME "Oxygen.Examples.MultiView"
  DESCRIPTION
    [=[
An example demonstrating the Oxygen engine multi-view rendering capabilities.
]=]
)
asap_push_module("${META_MODULE_NAME}")

# ------------------------------------------------------------------------------
# Dependencies
# ------------------------------------------------------------------------------

# ==============================================================================
# Build instructions
# ==============================================================================

# -- MultiView Example ---------------------------------------------------------

add_executable(
  ${META_MODULE_TARGET}
  "main_impl.cpp"
  "Cameras.h"
  "Cameras.cpp"
  "Exposures.h"
  "Exposures.cpp"
  "MainModule.h"
  "MainModule.cpp"
  "Panes.h"
  "Panes.cpp"
  "SampleScene.h"
  "SampleScene.cpp"
  "Scenario.h"
  "Scenario.cpp"
  "ScenarioCatalog.h"
  "ScenarioCatalog.cpp"
  "ScenarioPanel.h"
  "ScenarioPanel.cpp"
  "Shapes.h"
  "Shapes.cpp"
  "Story.h"
  "Story.cpp"
  "ViewSelection.h"
  "ViewSelection.cpp"
  "Weather.h"
  "Weather.cpp"
  "Scenarios/FogOnEachPath.h"
  "Scenarios/FogOnEachPath.cpp"
  "Scenarios/LocalShadows.h"
  "Scenarios/LocalShadows.cpp"
  "Scenarios/Offscreen.h"
  "Scenarios/Offscreen.cpp"
  "Scenarios/OwnExposure.h"
  "Scenarios/OwnExposure.cpp"
  "Scenarios/PictureInPicture.h"
  "Scenarios/PictureInPicture.cpp"
  "Scenarios/SharedExposure.h"
  "Scenarios/SharedExposure.cpp"
  "Scenarios/SkyAndFog.h"
  "Scenarios/SkyAndFog.cpp"
  "Scenarios/ViewFeatures.h"
  "Scenarios/ViewFeatures.cpp"
  "Scenarios/ViewFromView.h"
  "Scenarios/ViewFromView.cpp"
  "Scenarios/ViewLifetime.h"
  "Scenarios/ViewLifetime.cpp"
  "Scenarios/ViewModes.h"
  "Scenarios/ViewModes.cpp"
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
    oxygen::graphics-direct3d12
    oxygen::scenesync
    oxygen::vortex
    oxygen::loader
)

# ==============================================================================
# Deployment instructions
# ==============================================================================

asap_pop_module("${META_MODULE_NAME}")
