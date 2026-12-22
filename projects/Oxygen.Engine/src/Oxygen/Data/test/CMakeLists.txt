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

add_executable("Oxygen.Data.LinkTest" "Link_test.cpp")
set_target_properties(
  "Oxygen.Data.LinkTest"
  PROPERTIES
    FOLDER
      "Testing"
)
target_link_libraries("Oxygen.Data.LinkTest" PRIVATE oxygen::data)
add_test(NAME "Oxygen.Data.LinkTest" COMMAND "Oxygen.Data.LinkTest")

# -- GTest Test Programs -------------------------------------------------------

include(GTestHelpers)

m_gtest_program(
  All
  SOURCES
    "AssetReferences_test.cpp"
    "PakCatalog_test.cpp"
    "BufferResource_test.cpp"
    "BufferStructure_test.cpp"
    "CanonicalPrimitives_test.cpp"
    "Capsule_test.cpp"
    "CameraExposureSerialization_test.cpp"
    "CollisionShapeEncoder_test.cpp"
    "DescriptorHash_test.cpp"
    "DescriptorStrings_test.cpp"
    "GeometryAsset_test.cpp"
    "GeometryEncoder_test.cpp"
    "GeometryStructure_test.cpp"
    "HalfFloat_test.cpp"
    "IndexBufferView_test.cpp"
    "InputActionEncoder_test.cpp"
    "InputMappingContextEncoder_test.cpp"
    "LooseCookedIndexEncoder_test.cpp"
    "LooseCookedPaths_test.cpp"
    "LooseCookedResources_test.cpp"
    "MaterialEncoder_test.cpp"
    "MaterialStructure_test.cpp"
    "SurfaceInventory_test.cpp"
    "Mesh_test.cpp"
    "MeshBoundingSphere_test.cpp"
    "MeshBuffers_test.cpp"
    "MeshBufferRules_test.cpp"
    "MeshBuilder_test.cpp"
    "MeshView_test.cpp"
    "ProceduralConformance_test.cpp"
    "PakFormatLayout_test.cpp"
    "PakFormatLayout_geometry_test.cpp"
    "PakFormatLayout_render_test.cpp"
    "PakFormatLayout_scripting_test.cpp"
    "PakFormatLayout_input_test.cpp"
    "PakFormatLayout_physics_test.cpp"
    "PakFormatLayout_audio_test.cpp"
    "PakFormatLayout_world_test.cpp"
    "PhysicsMaterialEncoder_test.cpp"
    "PhysicsResource_test.cpp"
    "PhysicsSceneEncoder_test.cpp"
    "PhysicsSidecarTarget_test.cpp"
    "ProceduralMeshes_test.cpp"
    "ResourceDescriptor_test.cpp"
    "SceneEncoder_test.cpp"
    "SceneNodeReferences_test.cpp"
    "ScriptEncoder_test.cpp"
    "ScriptParamDeclarations_test.cpp"
    "ScriptResource_test.cpp"
    "SceneOverrides_test.cpp"
    "SceneRecordDefaults_test.cpp"
    "SceneRecordValidation_test.cpp"
    "SceneScriptLayout_test.cpp"
    "SceneStructure_test.cpp"
    "StableId_test.cpp"
    "SubMesh_test.cpp"
    "TextureResource_test.cpp"
    "TextureStructure_test.cpp"
    "ToStringConverters_test.cpp"
    "Unorm16_test.cpp"
    "Vertex_test.cpp"
)

target_link_libraries(
  "${META_MODULE_NAME}.All.Tests"
  PRIVATE
    oxygen::cooker::testing
    oxygen::serio::testing
)

m_gtest_program(
  SceneSchema
  SOURCES
    "SceneChanges_test.cpp"
    "SceneComposition_test.cpp"
    "SceneSchema_test.cpp"
)

target_link_libraries(
  "${META_MODULE_NAME}.SceneSchema.Tests"
  PRIVATE
    oxygen::cooker::testing
)
