# ===-----------------------------------------------------------------------===#
# Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
# copy at https://opensource.org/licenses/BSD-3-Clause.
# SPDX-License-Identifier: BSD-3-Clause
# ===-----------------------------------------------------------------------===#

# ------------------------------------------------------------------------------
# Meta information about the this module
# ------------------------------------------------------------------------------

asap_module_declare(
  MODULE_NAME "Oxygen.Cooker"
  DESCRIPTION "Oxygen content cooking module."
)
asap_push_module("${META_MODULE_NAME}")

# ------------------------------------------------------------------------------
# Dependencies
# ------------------------------------------------------------------------------

find_package(glm CONFIG REQUIRED)
find_package(tinyexr CONFIG REQUIRED)
find_package(nlohmann_json REQUIRED)
find_package(nlohmann_json_schema_validator REQUIRED)
find_package(SPNG REQUIRED)
find_package(meshoptimizer CONFIG REQUIRED)
find_package(WebP CONFIG REQUIRED)
find_package(Ktx CONFIG REQUIRED)

# ==============================================================================
# Build instructions
# ==============================================================================

include(JsonSchemaHelpers)

# ------------------------------------------------------------------------------
# Main module target
# ------------------------------------------------------------------------------

add_library(${META_MODULE_TARGET})
add_library(${META_MODULE_TARGET_ALIAS} ALIAS ${META_MODULE_TARGET})
set_target_properties(
  ${META_MODULE_TARGET}
  PROPERTIES
    DEFINE_SYMBOL
      "OXGN_COOK_EXPORTS"
    OUTPUT_NAME
      $<IF:$<BOOL:${BUILD_SHARED_LIBS}>,${META_MODULE_NAME},${META_MODULE_NAME}-static>
    VERSION
      ${META_VERSION}
    SOVERSION
      ${META_VERSION_MAJOR}
    PROJECT_LABEL
      ${META_MODULE_NAME}
)

oxygen_embed_json_schemas(
  TARGET ${META_MODULE_TARGET}
  OUTPUT_HEADER
    "${CMAKE_BINARY_DIR}/generated/Oxygen/Cooker/Import/Internal/ImportManifest_schema.h"
  NAMESPACE "oxygen::content::import"
  INCLUDE_BASE_DIR "${CMAKE_BINARY_DIR}/generated"
  CHUNK_SIZE 8192
  SCHEMAS
    kImportManifestSchema
    "${CMAKE_CURRENT_SOURCE_DIR}/Import/Schemas/oxygen.import-manifest.schema.json"
    kNameSchema
    "${CMAKE_CURRENT_SOURCE_DIR}/Import/Schemas/oxygen.name.schema.json"
    kReferenceSchema
    "${CMAKE_CURRENT_SOURCE_DIR}/Import/Schemas/oxygen.reference.schema.json"
    kLodPolicySchema
    "${CMAKE_CURRENT_SOURCE_DIR}/Import/Schemas/oxygen.lod-policy.schema.json"
    kCapturedInputsSchema
    "${CMAKE_CURRENT_SOURCE_DIR}/Import/Schemas/oxygen.captured-inputs.schema.json"
    kBufferContainerSchema
    "${CMAKE_CURRENT_SOURCE_DIR}/Import/Schemas/oxygen.buffer-container.schema.json"
    kTextureDescriptorSchema
    "${CMAKE_CURRENT_SOURCE_DIR}/Import/Schemas/oxygen.texture-descriptor.schema.json"
    kMaterialDescriptorSchema
    "${CMAKE_CURRENT_SOURCE_DIR}/Import/Schemas/oxygen.material-descriptor.schema.json"
    kSurfaceProvenanceSchema
    "${CMAKE_CURRENT_SOURCE_DIR}/Import/Schemas/oxygen.surface-provenance.schema.json"
    kModelImportSchema
    "${CMAKE_CURRENT_SOURCE_DIR}/Import/Schemas/oxygen.model-import.schema.json"
    kGeometryDescriptorSchema
    "${CMAKE_CURRENT_SOURCE_DIR}/Import/Schemas/oxygen.geometry-descriptor.schema.json"
    kSceneDescriptorSchema
    "${CMAKE_CURRENT_SOURCE_DIR}/Import/Schemas/oxygen.scene-descriptor.schema.json"
    kInputSchema
    "${CMAKE_CURRENT_SOURCE_DIR}/Import/Schemas/oxygen.input.schema.json"
    kPhysicsSidecarSchema
    "${CMAKE_CURRENT_SOURCE_DIR}/Import/Schemas/oxygen.physics-sidecar.schema.json"
    kScriptingSidecarSchema
    "${CMAKE_CURRENT_SOURCE_DIR}/Import/Schemas/oxygen.scripting-sidecar.schema.json"
    kPhysicsMaterialDescriptorSchema
    "${CMAKE_CURRENT_SOURCE_DIR}/Import/Schemas/oxygen.physics-material-descriptor.schema.json"
    kCollisionShapeDescriptorSchema
    "${CMAKE_CURRENT_SOURCE_DIR}/Import/Schemas/oxygen.collision-shape-descriptor.schema.json"
    kMountsSchema
    "${CMAKE_CURRENT_SOURCE_DIR}/Import/Schemas/oxygen.mounts.schema.json"
)

oxygen_embed_json_schemas(
  TARGET ${META_MODULE_TARGET}
  OUTPUT_HEADER
    "${CMAKE_BINARY_DIR}/generated/Oxygen/Cooker/Pak/Internal/PakCatalog_schema.h"
  NAMESPACE "oxygen::content::pak"
  INCLUDE_BASE_DIR "${CMAKE_BINARY_DIR}/generated"
  CHUNK_SIZE 8192
  SCHEMAS
    kPakCatalogSchema
    "${CMAKE_CURRENT_SOURCE_DIR}/Pak/Schemas/oxygen.pak-catalog.schema.json"
)

set(
  OXYGEN_COOKER_HEADERS
  "api_export.h"
  "Cooked/CookedContent.h"
  "Cooked/CookerStorage.h"
  "Cooked/Validate.h"
  "Import/AsyncImportService.h"
  "Import/BufferContainerImportRequestBuilder.h"
  "Import/BufferContainerImportSettings.h"
  "Import/BufferImportTypes.h"
  "Import/CollisionShapeDescriptorImportRequestBuilder.h"
  "Import/CollisionShapeDescriptorImportSettings.h"
  "Import/EngineContent.h"
  "Import/GeometryDescriptorImportRequestBuilder.h"
  "Import/GeometryDescriptorImportSettings.h"
  "Import/FileInfo.h"
  "Import/HashedBytes.h"
  "Import/CapturedInputSet.h"
  "Import/ImportSourceDocument.h"
  "Import/IAsyncFileReader.h"
  "Import/ImportSourceObservation.h"
  "Import/ImportSourceAnalysis.h"
  "Import/ImportCodes.h"
  "Import/ImportConcurrency.h"
  "Import/ImportDiagnostics.h"
  "Import/ImportRequestCodes.h"
  "Import/ImportJobId.h"
  "Import/ImportLimits.h"
  "Import/ImportManifest.h"
  "Import/ImportOptions.h"
  "Import/ImportProgress.h"
  "Import/ImportReport.h"
  "Import/SurfaceProvenance.h"
  "Import/ModelImportRecord.h"
  "Import/ModelImportRecordError.h"
  "Import/ModelImportState.h"
  "Import/ImportRequest.h"
  "CookedVersions.h"
  "Import/Importer.h"
  "Import/InputImportRequestBuilder.h"
  "Import/InputImportSettings.h"
  "Import/MaterialDescriptorImportRequestBuilder.h"
  "Import/MaterialDescriptorImportSettings.h"
  "Import/PhysicsMaterialDescriptorImportRequestBuilder.h"
  "Import/PhysicsMaterialDescriptorImportSettings.h"
  "Import/PhysicsImportRequestBuilder.h"
  "Import/PhysicsImportSettings.h"
  "Import/Naming.h"
  "Import/ScriptImportRequestBuilder.h"
  "Import/ScriptImportSettings.h"
  "Import/SceneImportSettings.h"
  "Import/SceneSourceInspection.h"
  "Import/SceneDescriptorImportRequestBuilder.h"
  "Import/SceneDescriptorImportSettings.h"
  "Import/ScratchImage.h"
  "Import/SourceMounts.h"
  "Import/TextureImportDesc.h"
  "Import/TextureDescriptorImportRequestBuilder.h"
  "Import/TextureDescriptorImportSettings.h"
  "Import/TextureImporter.h"
  "Import/TextureImportError.h"
  "Import/TextureImportPresets.h"
  "Import/TextureImportSettings.h"
  "Import/TextureImportTypes.h"
  "Import/TexturePackingPolicy.h"
  "Import/TextureSourceAssembly.h"
  "Pak/PakBuilder.h"
  "Pak/PakBuildPhase.h"
  "Pak/PakBuildRequest.h"
  "Pak/PakBuildResult.h"
  "Pak/PakBuildReport.h"
  "Pak/PakCatalogIo.h"
  "Pak/PakTextures.h"
  "Pak/Internal/PakCatalogJson.h"
  "Pak/Internal/PakLayoutRules.h"
  "Pak/Internal/PakBaseLayers.h"
  "Pak/Internal/PakResourceRows.h"
  "Pak/Internal/PakSourceDevices.h"
)

set(
  OXYGEN_COOKER_PRIVATE_HEADERS
  "Import/Internal/AdapterTypes.h"
  "Import/Internal/AsyncImporter.h"
  "Import/Internal/DdsDecode.h"
  "Import/Internal/bc7/bc7enc.h"
  "Import/Internal/bc7/Bc7Encoder.h"
  "Import/Internal/Emitters/AssetEmitter.h"
  "Import/Internal/AssetReferenceBuilder.h"
  "Import/Internal/Emitters/BufferEmitter.h"
  "Import/Internal/Emitters/PhysicsResourceEmitter.h"
  "Import/Internal/Emitters/ResourceDescriptorEmitter.h"
  "Import/Internal/Emitters/TextureEmitter.h"
  "Import/Internal/Emitters/WriteGroup.h"
  "Import/Internal/fbx/CoordTransform.h"
  "Import/Internal/fbx/FbxAdapter.h"
  "Import/Internal/fbx/ufbx.h"
  "Import/Internal/gltf/cgltf.h"
  "Import/Internal/mikktspace/mikktspace.h"
  "Import/Internal/gltf/GltfAdapter.h"
  "Import/Internal/gltf/GltfDocumentChecks.h"
  "Import/Internal/gltf/GltfMeshopt.h"
  "Import/Internal/FileSourceReader.h"
  "Import/Internal/ImageDecode.h"
  "Import/Internal/ImageProcessing.h"
  "Import/Internal/ImportEventLoop.h"
  "Import/Internal/ImportJob.h"
  "Import/Internal/ImportJobParams.h"
  "Import/Internal/ImportPipeline.h"
  "Import/Internal/ImportPlanner.h"
  "Import/Internal/ImportSession.h"
  "Import/Internal/ImportSessionToken.h"
  "Import/Internal/ImportSourceSnapshot.h"
  "Import/Internal/BufferSource.h"
  "Import/Internal/GeometryDefaults.h"
  "Import/Internal/LodGeneration.h"
  "Import/Internal/MeshOptimization.h"
  "Import/Internal/GeometrySource.h"
  "Import/Internal/NodePathTable.h"
  "Import/Internal/NodeReferenceJson.h"
  "Import/Internal/SceneBuild.h"
  "Import/Internal/SceneSource.h"
  "Import/Internal/SourceAnalysisRunner.h"
  "Import/Internal/ModelGeometrySource.h"
  "Import/Internal/ModelMaterialSource.h"
  "Import/Internal/ModelTextureSource.h"
  "Import/Internal/MaterialSource.h"
  "Import/Internal/CollisionShapeSource.h"
  "Import/Internal/JoltShapeCook.h"
  "Import/Internal/JoltState.h"
  "Import/Internal/InputSource.h"
  "Import/Internal/PhysicsMaterialSource.h"
  "Import/Internal/PhysicsSidecarSource.h"
  "Import/Internal/ScriptSource.h"
  "Import/Internal/ScriptingSidecarSource.h"
  "Import/Internal/ImportedLightSemantics.h"
  "Import/Internal/ImportedPropertyCommit.h"
  "Import/Internal/JobEntry.h"
  "Import/Internal/Jobs/BufferContainerImportJob.h"
  "Import/Internal/Jobs/CollisionShapeDescriptorImportJob.h"
  "Import/Internal/Jobs/BufferImportSubmitter.h"
  "Import/Internal/Jobs/GeometryDescriptorImportJob.h"
  "Import/Internal/Jobs/InputImportJob.h"
  "Import/Internal/Jobs/MaterialDescriptorImportJob.h"
  "Import/Internal/Jobs/ModelImportJob.h"
  "Import/Internal/Jobs/PhysicsMaterialDescriptorImportJob.h"
  "Import/Internal/Jobs/PhysicsSidecarImportJob.h"
  "Import/Internal/Jobs/SceneDescriptorImportJob.h"
  "Import/Internal/Jobs/ScriptAssetImportJob.h"
  "Import/Internal/Jobs/ScriptingSidecarImportJob.h"
  "Import/Internal/Jobs/TextureImportJob.h"
  "Import/Internal/Jobs/TextureImportPolicy.h"
  "Import/Internal/LooseCookedIndexRegistry.h"
  "Import/Internal/LooseCookedLayout.h"
  "Import/Internal/LooseCookedWriter.h"
  "Import/Internal/ModelDependency.h"
  "Import/Internal/ModelLodNames.h"
  "Import/Internal/ModelNodeIdentity.h"
  "Import/Internal/ModelSceneNodes.h"
  "Import/Internal/ModelSettings.h"
  "Import/Internal/SurfaceAllocation.h"
  "Import/Internal/Pipelines/BufferPipeline.h"
  "Import/Internal/Pipelines/CollisionShapeImportPipeline.h"
  "Import/Internal/Pipelines/GeometryPipeline_tangents.h"
  "Import/Internal/Pipelines/GeometryPipeline.h"
  "Import/Internal/Pipelines/InputImportPipeline.h"
  "Import/Internal/Pipelines/MaterialPipeline.h"
  "Import/Internal/Pipelines/MeshBuildPipeline.h"
  "Import/Internal/MeshTransformBake.h"
  "Import/Internal/Pipelines/PhysicsMaterialImportPipeline.h"
  "Import/Internal/Pipelines/PhysicsSidecarImportPipeline.h"
  "Import/Internal/Pipelines/ScenePipeline.h"
  "Import/Internal/Pipelines/ScriptAssetImportPipeline.h"
  "Import/Internal/Pipelines/ScriptImportPipelineCommon.h"
  "Import/Internal/Pipelines/ScriptingSidecarImportPipeline.h"
  "Import/Internal/Pipelines/TexturePipeline.h"
  "Import/Internal/ResourceTableAggregator.h"
  "Import/Internal/ResourceTableRegistry.h"
  "Import/Internal/SceneNodeImportDefaults.h"
  "Import/Internal/SceneImportRequestBuilder.h"
  "Import/Internal/ScenePhysicsFollowers.h"
  "Import/Internal/SceneScripts.h"
  "Import/Internal/SidecarSceneResolver.h"
  "Import/Internal/stb/stb_image.h"
  "Import/Internal/TextureCooker.h"
  "Import/Internal/TextureImportRequestBuilder.h"
  "Import/Internal/TexturePayloadEncoder.h"
  "Import/Internal/TextureSourceAssembly_internal.h"
  "Import/Internal/Utils/BufferViews.h"
  "Import/Internal/Utils/SourceReadDiagnostics.h"
  "Import/Internal/Utils/DescriptorDocument.h"
  "Import/Internal/Utils/ImportSettingsUtils.h"
  "Import/Internal/Utils/RequestPreparation.h"
  "Import/Internal/Utils/JsonSchemaValidation.h"
  "Import/Internal/Utils/CookedMeshSurface.cpp"
  "Import/Internal/Utils/CookedMeshSurface.h"
  "Import/Internal/Utils/CookedNumbers.h"
  "Import/Internal/Utils/MountedCookedSources.cpp"
  "Import/Internal/Utils/MountedCookedSources.h"
  "Import/Internal/Utils/TextureReferenceResolver.cpp"
  "Import/Internal/Utils/TextureReferenceResolver.h"
  "Import/Internal/Utils/VirtualPathResolution.h"
  "Import/Internal/WorkDispatcher.h"
  "Import/Internal/WorkPayloadStore.h"
  "Pak/PakPlan.h"
  "Pak/PakPlanBuilder.h"
  "Pak/PakMeasureStore.h"
  "Pak/PakPlanPolicy.h"
  "Pak/PakValidation.h"
  "Pak/PakWriter.h"
  "Pak/PakManifestWriter.h"
)

set(
  OXYGEN_COOKER_PRIVATE_SOURCES
  "Cooked/CookedContent.cpp"
  "Cooked/CookerStorage.cpp"
  "Cooked/Validate.cpp"
  "Import/AsyncImportService.cpp"
  "Import/EngineContent.cpp"
  "Import/SceneSourceInspection.cpp"
  "Import/ImportManifest.cpp"
  "Import/ImportOptions.cpp"
  "Import/ImportRequest.cpp"
  "CookedVersions.cpp"
  "Import/Importer.cpp"
  "Import/Internal/AsyncImporter.cpp"
  "Import/Internal/DdsDecode.cpp"
  "Import/Internal/bc7/bc7enc.cpp"
  "Import/Internal/bc7/Bc7Encoder.cpp"
  "Import/Internal/Emitters/AssetEmitter.cpp"
  "Import/Internal/AssetReferenceBuilder.cpp"
  "Import/Internal/Emitters/BufferEmitter.cpp"
  "Import/Internal/Emitters/PhysicsResourceEmitter.cpp"
  "Import/Internal/Emitters/ResourceDescriptorEmitter.cpp"
  "Import/Internal/Emitters/TextureEmitter.cpp"
  "Import/Internal/fbx/FbxAdapter.cpp"
  "Import/Internal/fbx/FbxMaterialTextures.h"
  "Import/Internal/fbx/FbxShadingModel.cpp"
  "Import/Internal/fbx/FbxShadingModel.h"
  "Import/Internal/fbx/FbxTextureSlot.h"
  "Import/Internal/fbx/ufbx.c"
  "Import/Internal/gltf/cgltf.cpp"
  "Import/Internal/gltf/GltfAdapter.cpp"
  "Import/Internal/gltf/GltfDocumentChecks.cpp"
  "Import/Internal/gltf/GltfMeshopt.cpp"
  "Import/Internal/mikktspace/mikktspace.c"
  "Import/Internal/DroppedSourceFeatures.cpp"
  "Import/Internal/DroppedSourceFeatures.h"
  "Import/Internal/FileSourceReader.cpp"
  "Import/Internal/ImageDecode.cpp"
  "Import/Internal/ImageProcessing.cpp"
  "Import/Internal/ImportEventLoop.cpp"
  "Import/Internal/ImportJob.cpp"
  "Import/Internal/ImportPlanner.cpp"
  "Import/Internal/ImportSession.cpp"
  "Import/Internal/InputImportRequestBuilder.cpp"
  "Import/Internal/BufferContainerImportRequestBuilder.cpp"
  "Import/Internal/CollisionShapeDescriptorImportRequestBuilder.cpp"
  "Import/Internal/GeometryDescriptorImportRequestBuilder.cpp"
  "Import/Internal/Jobs/BufferImportSubmitter.cpp"
  "Import/Internal/MaterialDescriptorImportRequestBuilder.cpp"
  "Import/Internal/PhysicsMaterialDescriptorImportRequestBuilder.cpp"
  "Import/Internal/PhysicsImportRequestBuilder.cpp"
  "Import/Internal/SceneDescriptorImportRequestBuilder.cpp"
  "Import/Internal/Jobs/GeometryDescriptorImportJob.cpp"
  "Import/Internal/Jobs/InputImportJob.cpp"
  "Import/Internal/Jobs/BufferContainerImportJob.cpp"
  "Import/Internal/Jobs/CollisionShapeDescriptorImportJob.cpp"
  "Import/Internal/Jobs/MaterialDescriptorImportJob.cpp"
  "Import/Internal/Jobs/ModelImportJob.cpp"
  "Import/Internal/Jobs/PhysicsMaterialDescriptorImportJob.cpp"
  "Import/Internal/Jobs/PhysicsSidecarImportJob.cpp"
  "Import/Internal/Jobs/SceneDescriptorImportJob.cpp"
  "Import/Internal/Jobs/ScriptAssetImportJob.cpp"
  "Import/Internal/Jobs/ScriptingSidecarImportJob.cpp"
  "Import/Internal/Jobs/TextureImportJob.cpp"
  "Import/Internal/LooseCookedIndexRegistry.cpp"
  "Import/Internal/LooseCookedWriter.cpp"
  "Import/Internal/Pipelines/BufferPipeline.cpp"
  "Import/Internal/Pipelines/CollisionShapeImportPipeline.cpp"
  "Import/Internal/Pipelines/GeometryPipeline.cpp"
  "Import/Internal/Pipelines/InputImportPipeline.cpp"
  "Import/Internal/Pipelines/MaterialPipeline.cpp"
  "Import/Internal/Pipelines/GeometryPipeline_tangents.cpp"
  "Import/Internal/Pipelines/MeshBuildPipeline.cpp"
  "Import/Internal/ModelDependency.cpp"
  "Import/Internal/ModelNodeIdentity.cpp"
  "Import/Internal/ModelSceneNodes.cpp"
  "Import/Internal/SurfaceAllocation.cpp"
  "Import/SurfaceProvenance.cpp"
  "Import/ModelImportRecord.cpp"
  "Import/SceneImportSettings.cpp"
  "Import/Internal/ImportSourceSnapshot.cpp"
  "Import/Internal/BufferSource.cpp"
  "Import/Internal/GeometryDefaults.cpp"
  "Import/Internal/LodGeneration.cpp"
  "Import/Internal/MeshOptimization.cpp"
  "Import/Internal/GeometrySource.cpp"
  "Import/Internal/SceneSource.cpp"
  "Import/Internal/MaterialSource.cpp"
  "Import/Internal/CollisionShapeSource.cpp"
  "Import/Internal/JoltShapeCook.cpp"
  "Import/Internal/InputSource.cpp"
  "Import/Internal/PhysicsMaterialSource.cpp"
  "Import/Internal/PhysicsSidecarSource.cpp"
  "Import/Internal/ScriptSource.cpp"
  "Import/Internal/ScriptingSidecarSource.cpp"
  "Import/Internal/Pipelines/PhysicsMaterialImportPipeline.cpp"
  "Import/Internal/Pipelines/PhysicsSidecarImportPipeline.cpp"
  "Import/Internal/Pipelines/ScriptAssetImportPipeline.cpp"
  "Import/Internal/Pipelines/ScenePipeline.cpp"
  "Import/Internal/Pipelines/ScriptingSidecarImportPipeline.cpp"
  "Import/Internal/Pipelines/TexturePipeline.cpp"
  "Import/Internal/ResourceTableRegistry.cpp"
  "Import/Internal/ScriptImportRequestBuilder.cpp"
  "Import/Internal/SceneImportRequestBuilder.cpp"
  "Import/Internal/ScenePhysicsFollowers.cpp"
  "Import/Internal/SceneScripts.cpp"
  "Import/Internal/SidecarSceneResolver.cpp"
  "Import/Internal/TextureCooker.cpp"
  "Import/Internal/TextureDescriptorImportRequestBuilder.cpp"
  "Import/Internal/TextureImportRequestBuilder.cpp"
  "Import/Internal/TexturePayloadEncoder.cpp"
  "Import/Internal/Utils/BufferViews.cpp"
  "Import/Internal/Utils/SourceReadDiagnostics.cpp"
  "Import/ImportSourceDocument.cpp"
  "Import/Internal/Utils/ImportSettingsUtils.cpp"
  "Import/Internal/Utils/RequestPreparation.cpp"
  "Import/Internal/WorkDispatcher.cpp"
  "Import/Internal/WorkPayloadStore.cpp"
  "Import/CapturedInputSet.cpp"
  "Import/ImportSourceAnalysis.cpp"
  "Import/Naming.cpp"
  "Import/SourceMounts.cpp"
  "Import/ScratchImage.cpp"
  "Import/TextureImportDesc.cpp"
  "Import/TextureImporter.cpp"
  "Import/TextureImportPresets.cpp"
  "Import/TextureImportTypes.cpp"
  "Import/TexturePackingPolicy.cpp"
  "Import/TextureSourceAssembly.cpp"
  "Pak/PakPlan.cpp"
  "Pak/Internal/PakSourceDevices.cpp"
  "Pak/PakPlanBuilder.cpp"
  "Pak/PakMeasureStore.cpp"
  "Pak/PakPlanPolicy.cpp"
  "Pak/PakValidation.cpp"
  "Pak/PakWriter.cpp"
  "Pak/PakManifestWriter.cpp"
  "Pak/PakCatalogIo.cpp"
  "Pak/PakTextures.cpp"
  "Pak/PakBuilder.cpp"
  "Pak/PakBuildToString.cpp"
  ${OXYGEN_COOKER_PRIVATE_HEADERS}
)

# Stateless internals that tests call directly. In shared builds the cooker
# DLL does not export them, so tests link this static copy instead; in static
# builds the cooker library already provides them. These files must depend only
# on exported or public headers, because the copy lives outside the DLL.
if(OXYGEN_BUILD_TESTS AND BUILD_SHARED_LIBS)
  add_library(
    oxygen-cooker-test-visible-internals
    STATIC
    "Import/Internal/SurfaceAllocation.cpp"
    "Import/Internal/ImportSourceSnapshot.cpp"
  )
  set_target_properties(
    oxygen-cooker-test-visible-internals
    PROPERTIES
      FOLDER
        "Testing"
  )
  target_link_libraries(
    oxygen-cooker-test-visible-internals
    PUBLIC
      oxygen::base
      oxygen::core
      oxygen::composition
      oxygen::console
      oxygen::data
      oxygen::content
      oxygen::serio
    PRIVATE
      glm::glm
      KTX::ktx
      meshoptimizer::meshoptimizer
      spng::spng_static
      tinyexr::tinyexr
      WebP::webp
      nlohmann_json::nlohmann_json
      nlohmann_json_schema_validator
  )
  oxygen_group_target_files_for_ide(oxygen-cooker-test-visible-internals)
endif()

target_sources(
  ${META_MODULE_TARGET}
  PRIVATE
    ${OXYGEN_COOKER_PRIVATE_SOURCES}
    ${OXYGEN_COOKER_HEADERS}
  PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${OXYGEN_SOURCE_DIR}"
    FILES ${OXYGEN_COOKER_HEADERS}
)

# The cooked content builders belong to Oxygen.Cooker.Testing.
arrange_target_files_for_ide(${META_MODULE_TARGET} EXCLUDE_PATTERNS "^testing/")

# Enable OpenMP for bc7enc source only: /openmp for MSVC, -fopenmp otherwise
set_source_files_properties(
  "Import/Internal/bc7/bc7enc.cpp"
  PROPERTIES
    COMPILE_OPTIONS
      "$<$<CXX_COMPILER_ID:MSVC>:/openmp>$<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-fopenmp>"
)

# Vendored MikkTSpace stays unmodified: silence its shadowed locals (C4456)
# and nameless union (C4201) rather than editing it.
set_source_files_properties(
  "Import/Internal/mikktspace/mikktspace.c"
  PROPERTIES
    COMPILE_OPTIONS
      "$<$<C_COMPILER_ID:MSVC>:/wd4456;/wd4201>"
)

target_compile_options(
  ${META_MODULE_TARGET}
  PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/bigobj>
)
target_compile_definitions(
  ${META_MODULE_TARGET}
  PRIVATE
    UFBX_REAL_IS_FLOAT
  PUBLIC
    $<$<NOT:$<BOOL:${BUILD_SHARED_LIBS}>>:OXGN_COOK_STATIC>
)

target_link_libraries(
  ${META_MODULE_TARGET}
  PUBLIC
    oxygen::base
    oxygen::core
    oxygen::composition
    oxygen::console
    oxygen::data
    oxygen::content
    oxygen::scripting-analysis
    oxygen::serio
  PRIVATE
    oxygen::scene
    oxygen::physics
    glm::glm
    KTX::ktx
    meshoptimizer::meshoptimizer
    spng::spng_static
    tinyexr::tinyexr
    WebP::webp
    nlohmann_json::nlohmann_json
    nlohmann_json_schema_validator
)

# ------------------------------------------------------------------------------
# Tools
# ------------------------------------------------------------------------------

# The cooked content builders, which the test-support library links; then the
# test-support library, which defines oxygen_cooker_test() for the tool tests,
# so both come before Tools.
if(OXYGEN_BUILD_TESTS)
  add_subdirectory("testing")
endif()
if(OXYGEN_BUILD_TESTS AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/test/Support")
  add_subdirectory("test/Support")
  add_subdirectory("testing/test")
endif()

# All four native cooker tools are part of the engine SDK.
add_subdirectory("Tools")

# ------------------------------------------------------------------------------
# Tests
# ------------------------------------------------------------------------------

if(OXYGEN_BUILD_TESTS AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/test")
  add_subdirectory("test")
endif()

# ==============================================================================
# Deployment instructions
# ==============================================================================

if(OXYGEN_INSTALL)
  # install-sdk: static
  install(
    DIRECTORY
      "${CMAKE_CURRENT_SOURCE_DIR}/Import/Schemas/"
      "${CMAKE_CURRENT_SOURCE_DIR}/Pak/Schemas/"
    DESTINATION "${OXYGEN_INSTALL_SCHEMAS}"
    COMPONENT Oxygen_data
    FILES_MATCHING
    PATTERN
    "*.schema.json"
  )
  # install-sdk: static
  install(
    FILES
      "${CMAKE_CURRENT_SOURCE_DIR}/test/Import/MountTableCases.json"
      "${CMAKE_CURRENT_SOURCE_DIR}/test/Import/ModelImportRecordCases.json"
    DESTINATION "${OXYGEN_INSTALL_DATA}/conformance"
    COMPONENT Oxygen_data
  )
endif()

oxygen_module_install(
  EXPORT ${META_MODULE_NAMESPACE}
  TARGETS
    ${META_MODULE_TARGET}
)

asap_pop_module("${META_MODULE_NAME}")
