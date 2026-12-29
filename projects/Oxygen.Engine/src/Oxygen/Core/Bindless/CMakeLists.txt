# ===-----------------------------------------------------------------------===#
# Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
# copy at https://opensource.org/licenses/BSD-3-Clause.
# SPDX-License-Identifier: BSD-3-Clause
# ===-----------------------------------------------------------------------===#

# ------------------------------------------------------------------------------
# Bindless header and JSON generation (from Bindless.yaml)
# ------------------------------------------------------------------------------

find_package(Python3 COMPONENTS Interpreter REQUIRED)

# Generate headers and JSON sidecars from the Bindless YAML (SSoT).
# We emit into a temporary build-tree folder, then move results into the
# source tree so generated files can be versioned under `Meta`/`Generated.`
set(_gen_temp_dir "${CMAKE_CURRENT_BINARY_DIR}/.generated/")
# Filename prefix the generator uses for outputs (e.g. Generated.All.json)
set(_gen_prefix "Generated.")

set(_candidate_meta_dir "${CMAKE_CURRENT_SOURCE_DIR}/../Meta")
get_filename_component(_bindless_meta_dir "${_candidate_meta_dir}" ABSOLUTE)
set(_bindless_spec_file "${_bindless_meta_dir}/Bindless.yaml")

# Optional JSON Schema path (may not exist)
set(_bindless_schema_file "${_bindless_meta_dir}/Bindless.schema.json")

# Temp-generated meta file paths (in the build tree)
set(_gen_all_json "${_gen_temp_dir}/${_gen_prefix}All.json")
set(
  _gen_d3d12_strategy_json
  "${_gen_temp_dir}/${_gen_prefix}Strategy.D3D12.json"
)
set(
  _gen_vulkan_strategy_json
  "${_gen_temp_dir}/${_gen_prefix}Strategy.Vulkan.json"
)

# Make generation sensitive to tool script changes
set(_gentool_dir "${CMAKE_SOURCE_DIR}/src/Oxygen/Core/Tools/BindlessCodeGen")
file(
  GLOB _gentool_py_scripts
  CONFIGURE_DEPENDS
  "${_gentool_dir}/src/bindless_codegen/*.py"
)
# MSBuild can already have loaded the old dependency list when ZERO_CHECK runs.
# Track Python edits through CMake and expose one stable input to the build rule;
# this also avoids stale MSBuild inputs when a generator module is removed.
set_property(
  DIRECTORY
  APPEND
  PROPERTY
    CMAKE_CONFIGURE_DEPENDS
      ${_gentool_py_scripts}
)
set(_gentool_source_versions "")
foreach(_script IN LISTS _gentool_py_scripts)
  file(SHA256 "${_script}" _script_hash)
  string(APPEND _gentool_source_versions "${_script} ${_script_hash}\n")
endforeach()
set(
  _gentool_inventory
  "${CMAKE_CURRENT_BINARY_DIR}/bindless_generator_sources.txt"
)
file(
  GENERATE
  OUTPUT
  "${_gentool_inventory}"
  CONTENT "${_gentool_source_versions}"
)
set(
  _gentool_sensitive_files
  "${_gentool_inventory}"
  "${CMAKE_SOURCE_DIR}/.clang-format"
  "${_gentool_dir}/pyproject.toml"
  "${OXYGEN_PYTHON_LOCKFILE}"
)

# Local helper invocation for copying generated files (keeps repeated usage DRY)
set(
  _copy_helper
  ${Python3_EXECUTABLE}
  -m
  bindless_codegen._copy_helper
)

# ------------------------------------------------------------------------------
# - We intentionally write successfully generated files into the SOURCE tree
#   (under this folder) so they are versioned in git.
# - To prevent CMake/VS "Clean" from deleting these versioned files, we DO NOT
#   list the generated headers/JSON as OUTPUT or BYPRODUCTS of the custom
#   command. Instead, we use a stamp file in the BINARY tree as the only
#   declared OUTPUT. Clean will remove the stamp only, leaving source files
#   untouched.
# - Rebuilds are still correct because the stamp depends on the SSoT
#   (Bindless.yaml) and the generator scripts; when inputs change, the stamp is
#   re-generated, and the generator runs again to refresh the versioned files.
# ------------------------------------------------------------------------------

# Stamp file that represents completion of generation; lives in the build tree
set(_gen_stamp "${CMAKE_CURRENT_BINARY_DIR}/bindless_gen.stamp")

include(BuildSteps)
oxygen_write_step_script(
  _gen_script
  NAME bindless_gen
  COMMAND
    ${Python3_EXECUTABLE}
    -m
    bindless_codegen.cli
    --quiet
    --input
    ${_bindless_spec_file}
    --out-base
    "${_gen_temp_dir}/${_gen_prefix}"
    --schema
    ${_bindless_schema_file}
  # After generation, move generated files to the appropriate source locations.
  COMMAND
    ${CMAKE_COMMAND}
    -E
    make_directory
    "${_bindless_meta_dir}"
  # First, move JSON sidecars (meta files) from the temporary output into
  # the Meta folder so they become the authoritative, versioned copies.
  # Use a helper to copy JSON sidecars (meta files). The helper will avoid
  # overwriting files when the only difference is a single-line timestamp.
  COMMAND
    ${_copy_helper}
    "${_gen_all_json}"
    "${_bindless_meta_dir}/Generated.All.json"
  COMMAND
    ${_copy_helper}
    "${_gen_d3d12_strategy_json}"
    "${_bindless_meta_dir}/Generated.Strategy.D3D12.json"
  COMMAND
    ${_copy_helper}
    "${_gen_vulkan_strategy_json}"
    "${_bindless_meta_dir}/Generated.Strategy.Vulkan.json"
  # Remove the meta JSON files from the temporary output so they are not
  # included when we copy the remaining generated files into the source tree.
  COMMAND
    ${CMAKE_COMMAND}
    -E
    remove
    -f
    "${_gen_temp_dir}Generated.All.json"
    "${_gen_temp_dir}Generated.Strategy.D3D12.json"
    "${_gen_temp_dir}Generated.Strategy.Vulkan.json"
  # Delete obsolete generated artifact names from the source tree so the checked-in
  # contract stays aligned with the current generator output set.
  COMMAND
    ${CMAKE_COMMAND}
    -E
    remove
    -f
    "${CMAKE_CURRENT_SOURCE_DIR}/Generated.Constants.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/Generated.BindlessLayout.hlsl"
    "${CMAKE_CURRENT_SOURCE_DIR}/Generated.Heaps.D3D12.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/Generated.RootSignature.h"
    "${_bindless_meta_dir}/Generated.Heaps.D3D12.json"
  # Now copy the rest of the generated files into the source tree root using
  # the same helper so we avoid spurious commits caused by timestamp-only
  # differences. We iterate files in the temp dir and copy them individually.
  COMMAND
    ${_copy_helper}
    "${_gen_temp_dir}"
    "${CMAKE_CURRENT_SOURCE_DIR}"
  # Remove the temporary generation directory
  COMMAND
    ${CMAKE_COMMAND}
    -E
    remove_directory
    "${_gen_temp_dir}"
  COMMAND
    ${CMAKE_COMMAND}
    -E
    touch
    ${_gen_stamp}
)
add_custom_command(
  OUTPUT
    ${_gen_stamp}
  COMMAND
    ${CMAKE_COMMAND} -P "${_gen_script}"
  DEPENDS
    "${_gen_script}"
    ${_bindless_spec_file}
    ${_bindless_schema_file}
    ${_gentool_sensitive_files}
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
  COMMENT "[BindlessCodeGen] Generating bindless headers and JSON (source tree)"
  VERBATIM
)

# Keep generation and its compile-check in the same build graph. A recursive
# build of this tree would share Ninja's dependency and build logs with its
# parent and bypass the parent's scheduling of the compile-check.
add_custom_target(oxygen-core_bindless_outputs DEPENDS ${_gen_stamp})
add_dependencies(BindlessCodeGen_CompileCheck oxygen-core_bindless_outputs)

# Core depends on this umbrella, so generated headers must pass the compile
# check before Core compilation can proceed.
add_custom_target(oxygen-core_bindless_gen)
add_dependencies(oxygen-core_bindless_gen BindlessCodeGen_CompileCheck)
set_property(
  GLOBAL
  APPEND
  PROPERTY
    OXYGEN_SHADER_HEADER_GENERATORS
      oxygen-core_bindless_gen
)
