//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <string_view>

//! The stable diagnostic codes of the importer, one constant per code.
namespace oxygen::content::import::import_codes {
// clang-format off
  //! The family of a script compiler diagnostic, before the compiler's own code.
  inline constexpr std::string_view kScriptCodePrefix = "script.";
  //! A stop request ended the job (`ImportReport::cancelled`).
  inline constexpr std::string_view kCanceled = "import.canceled";
  //! A source the job read changed before it could publish.
  inline constexpr std::string_view kSourceChanged = "import.source_changed";
  //! Another job on the cooked root was interrupted, so this one published
  //! nothing. Nothing is wrong with this job: it can run again.
  inline constexpr std::string_view kRootInterrupted = "import.cooked_root_interrupted";
  //! What ended a job, by the stage that found it.
  inline constexpr std::string_view kAssetEmitterFinalizeFailed = "import.asset_emitter_finalize_failed";
  inline constexpr std::string_view kBufferDescriptorEmitFailed = "import.buffer_descriptor_emit_failed";
  inline constexpr std::string_view kBufferDescriptorMissing = "import.buffer_descriptor_missing";
  inline constexpr std::string_view kBufferEmitterFinalizeFailed = "import.buffer_emitter_finalize_failed";
  inline constexpr std::string_view kConcurrencyInvalid = "import.concurrency_invalid";
  inline constexpr std::string_view kCookedRootBusy = "import.cooked_root_busy";
  inline constexpr std::string_view kException = "import.exception";
  inline constexpr std::string_view kGeometryEmitFailed = "import.geometry_emit_failed";
  inline constexpr std::string_view kIdentityCollision = "import.identity_collision";
  inline constexpr std::string_view kIndexWriteFailed = "import.index_write_failed";
  inline constexpr std::string_view kMaterialEmitFailed = "import.material_emit_failed";
  inline constexpr std::string_view kOutputMissing = "import.output_missing";
  inline constexpr std::string_view kOutputMountMixed = "import.output_mount_mixed";
  inline constexpr std::string_view kPhysicsResourceEmitterFinalizeFailed = "import.physics_resource_emitter_finalize_failed";
  inline constexpr std::string_view kPlanBufferUnmapped = "import.plan.buffer_unmapped";
  inline constexpr std::string_view kPlanCapacityBlocked = "import.plan.capacity_blocked";
  inline constexpr std::string_view kPlanDeadlock = "import.plan.deadlock";
  inline constexpr std::string_view kPlanGeometryUnmapped = "import.plan.geometry_unmapped";
  inline constexpr std::string_view kPlanMaterialKeyMissing = "import.plan.material_key_missing";
  inline constexpr std::string_view kPlanMaterialUnmapped = "import.plan.material_unmapped";
  inline constexpr std::string_view kPlanMeshBuildUnmapped = "import.plan.mesh_build_unmapped";
  inline constexpr std::string_view kPlanMeshMissing = "import.plan.mesh_missing";
  inline constexpr std::string_view kPlanSceneUnmapped = "import.plan.scene_unmapped";
  inline constexpr std::string_view kPlanSurfaceInvalid = "import.plan.surface_invalid";
  inline constexpr std::string_view kPlanTextureUnmapped = "import.plan.texture_unmapped";
  inline constexpr std::string_view kQueueFull = "import.queue_full";
  inline constexpr std::string_view kResourceDescriptorEmitterFinalizeFailed = "import.resource_descriptor_emitter_finalize_failed";
  inline constexpr std::string_view kResourceTableFinalizeFailed = "import.resource_table_finalize_failed";
  inline constexpr std::string_view kSceneEmitFailed = "import.scene_emit_failed";
  inline constexpr std::string_view kTextureDescriptorEmitFailed = "import.texture_descriptor_emit_failed";
  inline constexpr std::string_view kTextureDescriptorMissing = "import.texture_descriptor_missing";
  inline constexpr std::string_view kTextureEmitterFinalizeFailed = "import.texture_emitter_finalize_failed";
  //! What the import found in its sources, references and settings.
  inline constexpr std::string_view kAssetVirtualPathInvalid = "import.asset_virtual_path_invalid";
  inline constexpr std::string_view kFileReader = "import.file_reader";
  inline constexpr std::string_view kGltfNodeReachedTwice = "import.gltf_node_reached_twice";
  inline constexpr std::string_view kGltfSceneMissing = "import.gltf_scene_missing";
  inline constexpr std::string_view kLodGenerationSkipped = "import.lod_generation.skipped";
  inline constexpr std::string_view kLodGenerationStopped = "import.lod_generation.stopped";
  inline constexpr std::string_view kLodGroupIgnored = "import.lod_group.ignored";
  inline constexpr std::string_view kLodLevelSkipped = "import.lod.level_skipped";
  inline constexpr std::string_view kMaterialRemapTargetMissing = "import.material_remap_target_missing";
  inline constexpr std::string_view kModelNodeDepthExceeded = "import.model_node_depth_exceeded";
  inline constexpr std::string_view kNameCollision = "import.name_collision";
  inline constexpr std::string_view kNodeContinuityConflict = "import.node_continuity_conflict";
  inline constexpr std::string_view kNodeContinuityCycle = "import.node_continuity_cycle";
  inline constexpr std::string_view kNodeNamesAmbiguous = "import.node_names_ambiguous";
  inline constexpr std::string_view kNodesChanged = "import.nodes_changed";
  inline constexpr std::string_view kReferenceInvalid = "import.reference_invalid";
  inline constexpr std::string_view kReferenceUnmounted = "import.reference_unmounted";
  inline constexpr std::string_view kSettingNotApplicable = "import.setting_not_applicable";
  inline constexpr std::string_view kSettingTargetMissing = "import.setting_target_missing";
  inline constexpr std::string_view kSourceCopy = "import.source_copy";
  inline constexpr std::string_view kSourceExtensionRequired = "import.source_extension_required";
  inline constexpr std::string_view kSourceFeatureDropped = "import.source_feature_dropped";
  inline constexpr std::string_view kSourceHasModel = "import.source_has_model";
  inline constexpr std::string_view kSourceIdentityMissing = "import.source_identity_missing";
  inline constexpr std::string_view kSourceInspectionFailed = "import.source.inspection_failed";
  inline constexpr std::string_view kSourceKeyConflict = "import.source_key_conflict";
  inline constexpr std::string_view kSurfacesChanged = "import.surfaces_changed";
  inline constexpr std::string_view kSourceNonlocalDependency = "import.source.nonlocal_dependency";
  inline constexpr std::string_view kSourceRebound = "import.source_rebound";
  inline constexpr std::string_view kSourceRelocated = "import.source_relocated";
  inline constexpr std::string_view kSourceRelocationAmbiguous = "import.source_relocation_ambiguous";
  inline constexpr std::string_view kSourceRelocationCandidate = "import.source_relocation_candidate";
  inline constexpr std::string_view kSourceTooLarge = "import.source_too_large";
  inline constexpr std::string_view kSourceUnsupportedFormat = "import.source.unsupported_format";
  //! A texture's coverage image cannot be used: it is missing, does not
  //! decode or differs in size; the texture keeps its own alpha.
  inline constexpr std::string_view kTextureCoverageUnused = "import.texture.coverage_unused";
  inline constexpr std::string_view kTextureFoundByName = "import.texture.found_by_name";
  inline constexpr std::string_view kTextureLoadFailed = "import.texture.load_failed";
  //! What source analysis found.
  inline constexpr std::string_view kAnalysisFailed = "analysis.failed";
  inline constexpr std::string_view kAnalysisSourceChanged = "analysis.source_changed";
  inline constexpr std::string_view kAnalysisSourceMissing = "analysis.source_missing";
  inline constexpr std::string_view kAnalysisSourceNotFile = "analysis.source_not_file";
  //! What a buffer container job found.
  inline constexpr std::string_view kBufferContainerBuffersMissing = "buffer.container.buffers_missing";
  inline constexpr std::string_view kBufferContainerDescriptorMissing = "buffer.container.descriptor_missing";
  inline constexpr std::string_view kBufferContainerInternalLookupFailed = "buffer.container.internal_lookup_failed";
  inline constexpr std::string_view kBufferContainerNoBuffers = "buffer.container.no_buffers";
  inline constexpr std::string_view kBufferContainerNoSubmissions = "buffer.container.no_submissions";
  inline constexpr std::string_view kBufferContainerReaderUnavailable = "buffer.container.reader_unavailable";
  inline constexpr std::string_view kBufferContainerRequestInvalid = "buffer.container.request_invalid";
  inline constexpr std::string_view kBufferContainerRequestInvalidJson = "buffer.container.request_invalid_json";
  inline constexpr std::string_view kBufferContainerRowInvalid = "buffer.container.row_invalid";
  inline constexpr std::string_view kBufferContainerSchemaValidationFailed = "buffer.container.schema_validation_failed";
  inline constexpr std::string_view kBufferContainerSchemaValidatorFailure = "buffer.container.schema_validator_failure";
  inline constexpr std::string_view kBufferContainerSidecarEmitFailed = "buffer.container.sidecar_emit_failed";
  inline constexpr std::string_view kBufferContainerSourceEmpty = "buffer.container.source_empty";
  inline constexpr std::string_view kBufferContainerSourceReadFailed = "buffer.container.source_read_failed";
  inline constexpr std::string_view kBufferContainerSourceTooLarge = "buffer.container.source_too_large";
  inline constexpr std::string_view kBufferContainerVirtualPathDuplicate = "buffer.container.virtual_path_duplicate";
  inline constexpr std::string_view kBufferContainerVirtualPathUnmounted = "buffer.container.virtual_path_unmounted";
  inline constexpr std::string_view kBufferViewElementStrideInvalid = "buffer.view.element_stride_invalid";
  inline constexpr std::string_view kBufferViewExplicitAllDisallowed = "buffer.view.explicit_all_disallowed";
  inline constexpr std::string_view kBufferViewNameDuplicate = "buffer.view.name_duplicate";
  inline constexpr std::string_view kBufferViewNameMissing = "buffer.view.name_missing";
  inline constexpr std::string_view kBufferViewRangeOutOfBounds = "buffer.view.range_out_of_bounds";
  inline constexpr std::string_view kBufferViewRangeOverflow = "buffer.view.range_overflow";
  inline constexpr std::string_view kBufferViewRangeShapeInvalid = "buffer.view.range_shape_invalid";
  inline constexpr std::string_view kBufferViewRangeUnaligned = "buffer.view.range_unaligned";
  inline constexpr std::string_view kBufferViewShapeInvalid = "buffer.view.shape_invalid";
  inline constexpr std::string_view kBufferViewValueInvalid = "buffer.view.value_invalid";
  //! What the FBX adapter found.
  inline constexpr std::string_view kFbxAxisUnknown = "fbx.axis_unknown";
  inline constexpr std::string_view kFbxInvalidCustomUnitScale = "fbx.invalid_custom_unit_scale";
  inline constexpr std::string_view kFbxLeftHandedAxesReplaced = "fbx.left_handed_axes_replaced";
  inline constexpr std::string_view kFbxLightDecayUnsupported = "fbx.light.decay_unsupported";
  inline constexpr std::string_view kFbxLightUnsupportedType = "fbx.light.unsupported_type";
  inline constexpr std::string_view kFbxMaterialFullyTransparent = "fbx.material_fully_transparent";
  inline constexpr std::string_view kFbxMemoryLimitExceeded = "fbx.memory_limit_exceeded";
  inline constexpr std::string_view kFbxNormalMapConventionAssumed = "fbx.normal_map_convention_assumed";
  inline constexpr std::string_view kFbxParseFailed = "fbx.parse_failed";
  inline constexpr std::string_view kFbxReadFailed = "fbx.read_failed";
  inline constexpr std::string_view kFbxSceneNotParsed = "fbx.scene.not_parsed";
  inline constexpr std::string_view kFbxTextureEmpty = "fbx.texture.empty";
  inline constexpr std::string_view kFbxTexturePathMissing = "fbx.texture.path_missing";
  inline constexpr std::string_view kFbxUnitsUnknown = "fbx.units_unknown";
  //! What a geometry descriptor job found.
  inline constexpr std::string_view kGeometryAssetMissing = "geometry.asset.missing";
  inline constexpr std::string_view kGeometryBufferContentsReadFailed = "geometry.buffer.contents_read_failed";
  inline constexpr std::string_view kGeometryBufferForeignRoot = "geometry.buffer.foreign_root";
  inline constexpr std::string_view kGeometryBufferLayoutInvalid = "geometry.buffer.layout_invalid";
  inline constexpr std::string_view kGeometryBufferNoSubmissions = "geometry.buffer.no_submissions";
  inline constexpr std::string_view kGeometryBufferReaderUnavailable = "geometry.buffer.reader_unavailable";
  inline constexpr std::string_view kGeometryBufferSidecarAmbiguous = "geometry.buffer.sidecar_ambiguous";
  inline constexpr std::string_view kGeometryBufferSidecarInvalid = "geometry.buffer.sidecar_invalid";
  inline constexpr std::string_view kGeometryBufferSidecarMissing = "geometry.buffer.sidecar_missing";
  inline constexpr std::string_view kGeometryBufferSidecarReadFailed = "geometry.buffer.sidecar_read_failed";
  inline constexpr std::string_view kGeometryBufferUsageMismatch = "geometry.buffer.usage_mismatch";
  inline constexpr std::string_view kGeometryBufferVerticesInvalid = "geometry.buffer.vertices_invalid";
  inline constexpr std::string_view kGeometryBufferViewInvalid = "geometry.buffer.view_invalid";
  inline constexpr std::string_view kGeometryBufferViewMissing = "geometry.buffer.view_missing";
  inline constexpr std::string_view kGeometryBufferViewOverflow = "geometry.buffer.view_overflow";
  inline constexpr std::string_view kGeometryDescriptorBoundsInvalid = "geometry.descriptor.bounds_invalid";
  inline constexpr std::string_view kGeometryDescriptorLodPolicyInvalid = "geometry.descriptor.lod_policy_invalid";
  inline constexpr std::string_view kGeometryDescriptorRequestInvalid = "geometry.descriptor.request_invalid";
  inline constexpr std::string_view kGeometryDescriptorRequestInvalidJson = "geometry.descriptor.request_invalid_json";
  inline constexpr std::string_view kGeometryDescriptorSchemaValidationFailed = "geometry.descriptor.schema_validation_failed";
  inline constexpr std::string_view kGeometryDescriptorSchemaValidatorFailure = "geometry.descriptor.schema_validator_failure";
  inline constexpr std::string_view kGeometryDescriptorSerializeFailed = "geometry.descriptor.serialize_failed";
  inline constexpr std::string_view kGeometryDescriptorSubmeshBoundsInvalid = "geometry.descriptor.submesh_bounds_invalid";
  inline constexpr std::string_view kGeometryDescriptorSurfaceDuplicate = "geometry.descriptor.surface_duplicate";
  inline constexpr std::string_view kGeometryDescriptorSurfaceIdInvalid = "geometry.descriptor.surface_id_invalid";
  inline constexpr std::string_view kGeometryDescriptorSurfaceUnknown = "geometry.descriptor.surface_unknown";
  inline constexpr std::string_view kGeometryDescriptorViewBoundsInvalid = "geometry.descriptor.view_bounds_invalid";
  inline constexpr std::string_view kGeometryDescriptorViewCountOverflow = "geometry.descriptor.view_count_overflow";
  inline constexpr std::string_view kGeometryMaterialMissing = "geometry.material.missing";
  inline constexpr std::string_view kGeometryMaterialTypeMismatch = "geometry.material.type_mismatch";
  inline constexpr std::string_view kGeometryProceduralGenerationFailed = "geometry.procedural.generation_failed";
  inline constexpr std::string_view kGeometryProceduralMeshTooLarge = "geometry.procedural.mesh_too_large";
  inline constexpr std::string_view kGeometryProceduralParamsInvalid = "geometry.procedural.params_invalid";
  inline constexpr std::string_view kGeometryProceduralViewRefInvalid = "geometry.procedural.view_ref_invalid";
  inline constexpr std::string_view kGeometrySkinningBuffersInvalid = "geometry.skinning.buffers_invalid";
  inline constexpr std::string_view kGeometrySkinningSkeletonMissing = "geometry.skinning.skeleton_missing";
  //! What the glTF adapter found.
  inline constexpr std::string_view kGltfImageDataUri = "gltf.image.data_uri";
  inline constexpr std::string_view kGltfImageMissing = "gltf.image.missing";
  inline constexpr std::string_view kGltfImageMissingUri = "gltf.image.missing_uri";
  inline constexpr std::string_view kGltfMeshoptDecodeFailed = "gltf.meshopt_decode_failed";
  inline constexpr std::string_view kGltfMissingIndices = "gltf.missing_indices";
  inline constexpr std::string_view kGltfParseFailed = "gltf.parse_failed";
  inline constexpr std::string_view kGltfPrimitiveDracoSkipped = "gltf.primitive.draco_skipped";
  inline constexpr std::string_view kGltfPrimitiveType = "gltf.primitive.type";
  inline constexpr std::string_view kGltfReadFailed = "gltf.read_failed";
  inline constexpr std::string_view kGltfSceneNotParsed = "gltf.scene.not_parsed";
  inline constexpr std::string_view kGltfTextNotUtf8 = "gltf.text_not_utf8";
  inline constexpr std::string_view kGltfUnknownFailure = "gltf.unknown_failure";
  inline constexpr std::string_view kGltfValidationFailed = "gltf.validation_failed";
  //! What an input job found.
  inline constexpr std::string_view kInputAssetActionConflict = "input.asset.action_conflict";
  inline constexpr std::string_view kInputAssetDescriptorEmitFailed = "input.asset.descriptor_emit_failed";
  inline constexpr std::string_view kInputContextActionTypeMismatch = "input.context.action_type_mismatch";
  inline constexpr std::string_view kInputContextActionUnresolved = "input.context.action_unresolved";
  inline constexpr std::string_view kInputContextDescriptorEmitFailed = "input.context.descriptor_emit_failed";
  inline constexpr std::string_view kInputContextNameDuplicate = "input.context.name_duplicate";
  inline constexpr std::string_view kInputContextSerializeFailed = "input.context.serialize_failed";
  inline constexpr std::string_view kInputContextStringTableOverflow = "input.context.string_table_overflow";
  inline constexpr std::string_view kInputContextTriggerAuxIgnored = "input.context.trigger_aux_ignored";
  inline constexpr std::string_view kInputContextTriggerCountOverflow = "input.context.trigger_count_overflow";
  inline constexpr std::string_view kInputContextTriggerInvalid = "input.context.trigger_invalid";
  inline constexpr std::string_view kInputImportParseFailed = "input.import.parse_failed";
  inline constexpr std::string_view kInputImportPipelineException = "input.import.pipeline_exception";
  inline constexpr std::string_view kInputImportReaderUnavailable = "input.import.reader_unavailable";
  inline constexpr std::string_view kInputImportSourceReadFailed = "input.import.source_read_failed";
  inline constexpr std::string_view kInputRequestInvalidJobType = "input.request.invalid_job_type";
  inline constexpr std::string_view kInputSchemaContractMismatch = "input.schema.contract_mismatch";
  inline constexpr std::string_view kInputSchemaValidationFailed = "input.schema.validation_failed";
  inline constexpr std::string_view kInputSchemaValidatorFailure = "input.schema.validator_failure";
  //! What material imports found.
  inline constexpr std::string_view kMaterialAlphaCutoffRange = "material.alpha_cutoff_range";
  inline constexpr std::string_view kMaterialDescriptorAlphaModeInvalid = "material.descriptor.alpha_mode_invalid";
  inline constexpr std::string_view kMaterialDescriptorDomainInvalid = "material.descriptor.domain_invalid";
  inline constexpr std::string_view kMaterialDescriptorOrmPolicyInvalid = "material.descriptor.orm_policy_invalid";
  inline constexpr std::string_view kMaterialDescriptorParametersInvalid = "material.descriptor.parameters_invalid";
  inline constexpr std::string_view kMaterialDescriptorRequestInvalid = "material.descriptor.request_invalid";
  inline constexpr std::string_view kMaterialDescriptorRequestInvalidJson = "material.descriptor.request_invalid_json";
  inline constexpr std::string_view kMaterialDescriptorSchemaValidationFailed = "material.descriptor.schema_validation_failed";
  inline constexpr std::string_view kMaterialDescriptorSchemaValidatorFailure = "material.descriptor.schema_validator_failure";
  inline constexpr std::string_view kMaterialDescriptorShaderStageInvalid = "material.descriptor.shader_stage_invalid";
  inline constexpr std::string_view kMaterialDescriptorTextureDescriptorMissing = "material.descriptor.texture_descriptor_missing";
  inline constexpr std::string_view kMaterialDescriptorTextureUvInvalid = "material.descriptor.texture_uv_invalid";
  inline constexpr std::string_view kMaterialDomainAlphaConflict = "material.domain_alpha_conflict";
  inline constexpr std::string_view kMaterialEmissiveFactorRange = "material.emissive_factor_range";
  inline constexpr std::string_view kMaterialGridInvalid = "material.grid_invalid";
  inline constexpr std::string_view kMaterialInputNotFinite = "material.input_not_finite";
  inline constexpr std::string_view kMaterialOrmPolicy = "material.orm_policy";
  inline constexpr std::string_view kMaterialSerializeFailed = "material.serialize_failed";
  inline constexpr std::string_view kMaterialShaderRefInvalid = "material.shader_ref_invalid";
  inline constexpr std::string_view kMaterialShaderStageCount = "material.shader_stage_count";
  inline constexpr std::string_view kMaterialShaderStageDuplicate = "material.shader_stage_duplicate";
  inline constexpr std::string_view kMaterialShaderStageInvalid = "material.shader_stage_invalid";
  inline constexpr std::string_view kMaterialTextureMissing = "material.texture_missing";
  inline constexpr std::string_view kMaterialUvDropped = "material.uv_dropped";
  //! What mesh building found.
  inline constexpr std::string_view kMeshAuxBufferCount = "mesh.aux_buffer_count";
  inline constexpr std::string_view kMeshBufferTooLarge = "mesh.buffer_too_large";
  inline constexpr std::string_view kMeshColorsMismatch = "mesh.colors.mismatch";
  inline constexpr std::string_view kMeshCountOverflow = "mesh.count_overflow";
  inline constexpr std::string_view kMeshDescriptorInvalid = "mesh.descriptor_invalid";
  inline constexpr std::string_view kMeshDropped = "mesh.dropped";
  inline constexpr std::string_view kMeshEmptyPrimitives = "mesh.empty_primitives";
  inline constexpr std::string_view kMeshFaceMaterialMissing = "mesh.face_material_missing";
  inline constexpr std::string_view kMeshFinalizeFailed = "mesh.finalize_failed";
  inline constexpr std::string_view kMeshIndexOob = "mesh.index_oob";
  inline constexpr std::string_view kMeshInvalidFace = "mesh.invalid_face";
  inline constexpr std::string_view kMeshInvalidIndex = "mesh.invalid_index";
  inline constexpr std::string_view kMeshInvalidIndices = "mesh.invalid_indices";
  inline constexpr std::string_view kMeshInvalidLodCount = "mesh.invalid_lod_count";
  inline constexpr std::string_view kMeshInvalidNormals = "mesh.invalid_normals";
  inline constexpr std::string_view kMeshInvalidPositions = "mesh.invalid_positions";
  inline constexpr std::string_view kMeshInvalidRange = "mesh.invalid_range";
  inline constexpr std::string_view kMeshInvalidTransformBake = "mesh.invalid_transform_bake";
  inline constexpr std::string_view kMeshInvalidUvs = "mesh.invalid_uvs";
  inline constexpr std::string_view kMeshLodDropped = "mesh.lod_dropped";
  inline constexpr std::string_view kMeshLodPolicyInvalid = "mesh.lod_policy_invalid";
  inline constexpr std::string_view kMeshMissingBuffers = "mesh.missing_buffers";
  inline constexpr std::string_view kMeshMissingIndices = "mesh.missing_indices";
  inline constexpr std::string_view kMeshMissingInverseBind = "mesh.missing_inverse_bind";
  inline constexpr std::string_view kMeshMissingJointRemap = "mesh.missing_joint_remap";
  inline constexpr std::string_view kMeshMissingLods = "mesh.missing_lods";
  inline constexpr std::string_view kMeshMissingPositions = "mesh.missing_positions";
  inline constexpr std::string_view kMeshMissingSkinning = "mesh.missing_skinning";
  inline constexpr std::string_view kMeshMissingTangentPrereq = "mesh.missing_tangent_prereq";
  inline constexpr std::string_view kMeshMissingUvs = "mesh.missing_uvs";
  inline constexpr std::string_view kMeshNoFaces = "mesh.no_faces";
  inline constexpr std::string_view kMeshNoRanges = "mesh.no_ranges";
  inline constexpr std::string_view kMeshNormalsMismatch = "mesh.normals.mismatch";
  inline constexpr std::string_view kMeshProceduralUnsupported = "mesh.procedural_unsupported";
  inline constexpr std::string_view kMeshSerializeFailed = "mesh.serialize_failed";
  inline constexpr std::string_view kMeshSkinningBuffers = "mesh.skinning_buffers";
  inline constexpr std::string_view kMeshSkinningBuffersMismatch = "mesh.skinning_buffers_mismatch";
  inline constexpr std::string_view kMeshSkinningMismatch = "mesh.skinning.mismatch";
  inline constexpr std::string_view kMeshSurfaceEmpty = "mesh.surface_empty";
  inline constexpr std::string_view kMeshSurfaceOob = "mesh.surface_oob";
  inline constexpr std::string_view kMeshSurfaceProvenanceInvalid = "mesh.surface_provenance_invalid";
  inline constexpr std::string_view kMeshTangentsMismatch = "mesh.tangents.mismatch";
  inline constexpr std::string_view kMeshTangentsUnusable = "mesh.tangents_unusable";
  inline constexpr std::string_view kMeshTexcoordsMismatch = "mesh.texcoords.mismatch";
  inline constexpr std::string_view kMeshTransformBakeRetained = "mesh.transform_bake_retained";
  inline constexpr std::string_view kMeshTriangulateFailed = "mesh.triangulate_failed";
  inline constexpr std::string_view kMeshUnsupportedType = "mesh.unsupported_type";
  inline constexpr std::string_view kMeshUvRangeSuspicious = "mesh.uv_range_suspicious";
  inline constexpr std::string_view kMeshUvSetConflict = "mesh.uv_set_conflict";
  inline constexpr std::string_view kMeshUvSetMissing = "mesh.uv_set_missing";
  inline constexpr std::string_view kMeshUvSetsDropped = "mesh.uv_sets_dropped";
  //! What physics imports found.
  inline constexpr std::string_view kPhysicsManifestDependencyAmbiguous = "physics.manifest.dependency_ambiguous";
  inline constexpr std::string_view kPhysicsManifestDependencyInferenceFailed = "physics.manifest.dependency_inference_failed";
  inline constexpr std::string_view kPhysicsMaterialRequestInvalid = "physics.material.request_invalid";
  inline constexpr std::string_view kPhysicsMaterialRequestInvalidJson = "physics.material.request_invalid_json";
  inline constexpr std::string_view kPhysicsMaterialSchemaValidationFailed = "physics.material.schema_validation_failed";
  inline constexpr std::string_view kPhysicsMaterialSchemaValidatorFailure = "physics.material.schema_validator_failure";
  //! A material value a 32-bit float cannot hold.
  inline constexpr std::string_view kPhysicsMaterialValueOutOfRange = "physics.material.value_out_of_range";
  inline constexpr std::string_view kPhysicsRequestInvalidImportKind = "physics.request.invalid_import_kind";
  inline constexpr std::string_view kPhysicsRequestMissingSettings = "physics.request.missing_settings";
  inline constexpr std::string_view kPhysicsRequestTargetSceneVirtualPathMissing = "physics.request.target_scene_virtual_path_missing";
  //! The physics backend refused to build a shape from its geometry.
  inline constexpr std::string_view kPhysicsShapeCookFailed = "physics.shape.cook_failed";
  inline constexpr std::string_view kPhysicsShapeGeometryRefNotGeometry = "physics.shape.geometry_ref_not_geometry";
  inline constexpr std::string_view kPhysicsShapeGeometryRefUnresolved = "physics.shape.geometry_ref_unresolved";
  //! A cooked geometry gives no triangle surface.
  inline constexpr std::string_view kPhysicsShapeGeometryUnreadable = "physics.shape.geometry_unreadable";
  //! Height samples that do not make a sample_count grid with a solid sample.
  inline constexpr std::string_view kPhysicsShapeHeightFieldInvalid = "physics.shape.height_field_invalid";
  inline constexpr std::string_view kPhysicsShapeMaterialRefNotPhysicsMaterial = "physics.shape.material_ref_not_physics_material";
  inline constexpr std::string_view kPhysicsShapeMaterialRefUnresolved = "physics.shape.material_ref_unresolved";
  //! A member the shape's type does not use.
  inline constexpr std::string_view kPhysicsShapeMemberNotApplicable = "physics.shape.member_not_applicable";
  //! collision_own_layer is not a single layer bit.
  inline constexpr std::string_view kPhysicsShapeOwnLayerInvalid = "physics.shape.own_layer_invalid";
  inline constexpr std::string_view kPhysicsShapePayloadEmitFailed = "physics.shape.payload_emit_failed";
  inline constexpr std::string_view kPhysicsShapeRequestInvalid = "physics.shape.request_invalid";
  inline constexpr std::string_view kPhysicsShapeRequestInvalidJson = "physics.shape.request_invalid_json";
  //! A non-uniform local_scale on a shape the runtime scales uniformly.
  inline constexpr std::string_view kPhysicsShapeScaleNotUniform = "physics.shape.scale_not_uniform";
  inline constexpr std::string_view kPhysicsShapeSchemaContractMismatch = "physics.shape.schema_contract_mismatch";
  inline constexpr std::string_view kPhysicsShapeSchemaValidationFailed = "physics.shape.schema_validation_failed";
  inline constexpr std::string_view kPhysicsShapeSchemaValidatorFailure = "physics.shape.schema_validator_failure";
  //! A shape value a 32-bit float cannot hold, or outside its domain.
  inline constexpr std::string_view kPhysicsShapeValueOutOfRange = "physics.shape.value_out_of_range";
  inline constexpr std::string_view kPhysicsShapeWorldBoundaryLimitsInvalid = "physics.shape.world_boundary_limits_invalid";
  inline constexpr std::string_view kPhysicsSidecarBackendMismatch = "physics.sidecar.backend_mismatch";
  inline constexpr std::string_view kPhysicsSidecarBackendUnsupported = "physics.sidecar.backend_unsupported";
  //! Two bindings of one kind name the same node.
  inline constexpr std::string_view kPhysicsSidecarBindingDuplicate = "physics.sidecar.binding_duplicate";
  //! The member is valid authoring the engine does not implement yet.
  inline constexpr std::string_view kPhysicsSidecarCapabilityUnsupported = "physics.sidecar.capability_unsupported";
  inline constexpr std::string_view kPhysicsSidecarCollisionMeshRefNotGeometry = "physics.sidecar.collision_mesh_ref_not_geometry";
  inline constexpr std::string_view kPhysicsSidecarCollisionMeshRefUnresolved = "physics.sidecar.collision_mesh_ref_unresolved";
  inline constexpr std::string_view kPhysicsSidecarDescriptorEmitFailed = "physics.sidecar.descriptor_emit_failed";
  inline constexpr std::string_view kPhysicsSidecarDescriptorSerializeFailed = "physics.sidecar.descriptor_serialize_failed";
  inline constexpr std::string_view kPhysicsSidecarInflightTargetSceneAmbiguous = "physics.sidecar.inflight_target_scene_ambiguous";
  inline constexpr std::string_view kPhysicsSidecarInnerShapeRefNotCollisionShape = "physics.sidecar.inner_shape_ref_not_collision_shape";
  inline constexpr std::string_view kPhysicsSidecarInnerShapeRefUnresolved = "physics.sidecar.inner_shape_ref_unresolved";
  //! A joint value on an axis or frame its constraint type does not use.
  inline constexpr std::string_view kPhysicsSidecarJointMemberNotApplicable = "physics.sidecar.joint_member_not_applicable";
  //! One member of a joint's member pair without the other.
  inline constexpr std::string_view kPhysicsSidecarJointMembersUnpaired = "physics.sidecar.joint_members_unpaired";
  inline constexpr std::string_view kPhysicsSidecarMaterialRefNotPhysicsMaterial = "physics.sidecar.material_ref_not_physics_material";
  inline constexpr std::string_view kPhysicsSidecarMaterialRefUnresolved = "physics.sidecar.material_ref_unresolved";
  inline constexpr std::string_view kPhysicsSidecarNodeRefOutOfBounds = "physics.sidecar.node_ref_out_of_bounds";
  inline constexpr std::string_view kPhysicsSidecarPayloadInvalid = "physics.sidecar.payload_invalid";
  inline constexpr std::string_view kPhysicsSidecarPayloadParseFailed = "physics.sidecar.payload_parse_failed";
  inline constexpr std::string_view kPhysicsSidecarPipelineException = "physics.sidecar.pipeline_exception";
  inline constexpr std::string_view kPhysicsSidecarReaderUnavailable = "physics.sidecar.reader_unavailable";
  inline constexpr std::string_view kPhysicsSidecarResourceEmitFailed = "physics.sidecar.resource_emit_failed";
  inline constexpr std::string_view kPhysicsSidecarResourceSerializeFailed = "physics.sidecar.resource_serialize_failed";
  inline constexpr std::string_view kPhysicsSidecarSchemaContractMismatch = "physics.sidecar.schema_contract_mismatch";
  inline constexpr std::string_view kPhysicsSidecarSchemaValidationFailed = "physics.sidecar.schema_validation_failed";
  inline constexpr std::string_view kPhysicsSidecarSchemaValidatorFailure = "physics.sidecar.schema_validator_failure";
  inline constexpr std::string_view kPhysicsSidecarShapeRefNotCollisionShape = "physics.sidecar.shape_ref_not_collision_shape";
  inline constexpr std::string_view kPhysicsSidecarShapeRefUnresolved = "physics.sidecar.shape_ref_unresolved";
  inline constexpr std::string_view kPhysicsSidecarSoftBodyPinInvalid = "physics.sidecar.soft_body_pin_invalid";
  inline constexpr std::string_view kPhysicsSidecarSoftBodySurfaceDisconnected = "physics.sidecar.soft_body_surface_disconnected";
  inline constexpr std::string_view kPhysicsSidecarSoftBodySurfaceNotClosed = "physics.sidecar.soft_body_surface_not_closed";
  inline constexpr std::string_view kPhysicsSidecarSoftBodySurfaceNotManifold = "physics.sidecar.soft_body_surface_not_manifold";
  inline constexpr std::string_view kPhysicsSidecarSourceMeshRefNotGeometry = "physics.sidecar.source_mesh_ref_not_geometry";
  inline constexpr std::string_view kPhysicsSidecarSourceMeshRefUnresolved = "physics.sidecar.source_mesh_ref_unresolved";
  inline constexpr std::string_view kPhysicsSidecarSourceMissing = "physics.sidecar.source_missing";
  inline constexpr std::string_view kPhysicsSidecarSourceReadFailed = "physics.sidecar.source_read_failed";
  //! The commit would list a physics sidecar and a scene whose nodes it was
  //! not cooked for: the import changed the scene's nodes or retired it and
  //! kept the sidecar, or cooked the sidecar for nodes it did not publish.
  inline constexpr std::string_view kPhysicsSidecarStale = "physics.sidecar.stale";
  inline constexpr std::string_view kPhysicsSidecarTargetSceneInvalid = "physics.sidecar.target_scene_invalid";
  inline constexpr std::string_view kPhysicsSidecarTargetSceneMissing = "physics.sidecar.target_scene_missing";
  inline constexpr std::string_view kPhysicsSidecarTargetSceneNotScene = "physics.sidecar.target_scene_not_scene";
  inline constexpr std::string_view kPhysicsSidecarTargetSceneReadFailed = "physics.sidecar.target_scene_read_failed";
  inline constexpr std::string_view kPhysicsSidecarTargetSceneVirtualPathInvalid = "physics.sidecar.target_scene_virtual_path_invalid";
  //! A number outside the domain its member allows.
  inline constexpr std::string_view kPhysicsSidecarValueOutOfRange = "physics.sidecar.value_out_of_range";
  //! What scene imports found.
  inline constexpr std::string_view kSceneAdapterMissing = "scene.adapter_missing";
  inline constexpr std::string_view kSceneCameraInvalidOwnership = "scene.camera.invalid_ownership";
  inline constexpr std::string_view kSceneCameraSerializeFailed = "scene.camera.serialize_failed";
  inline constexpr std::string_view kSceneCameraUnsupported = "scene.camera.unsupported";
  inline constexpr std::string_view kSceneCompositionInvalid = "scene.composition.invalid";
  inline constexpr std::string_view kSceneDescriptorCameraNodeIndexOutOfRange = "scene.descriptor.camera_node_index_out_of_range";
  inline constexpr std::string_view kSceneDescriptorExposureCurveWriteFailed = "scene.descriptor.exposure_curve_write_failed";
  inline constexpr std::string_view kSceneDescriptorExposureInvalid = "scene.descriptor.exposure_invalid";
  inline constexpr std::string_view kSceneDescriptorGeometryInventoryInvalid = "scene.descriptor.geometry_inventory_invalid";
  inline constexpr std::string_view kSceneDescriptorGeometryInventoryUnavailable = "scene.descriptor.geometry_inventory_unavailable";
  inline constexpr std::string_view kSceneDescriptorIndexLoadFailed = "scene.descriptor.index_load_failed";
  inline constexpr std::string_view kSceneDescriptorInstanceCycle = "scene.descriptor.instance_cycle";
  inline constexpr std::string_view kSceneDescriptorInstanceInvalid = "scene.descriptor.instance_invalid";
  inline constexpr std::string_view kSceneDescriptorInstanceOverrideDuplicate = "scene.descriptor.instance_override_duplicate";
  inline constexpr std::string_view kSceneDescriptorInstanceOverrideInvalid = "scene.descriptor.instance_override_invalid";
  //! An instance change names a node path the instanced scene does not hold.
  inline constexpr std::string_view kSceneDescriptorInstanceOverrideNodeMissing = "scene.descriptor.instance_override_node_missing";
  //! An instance change names a property its node does not have.
  inline constexpr std::string_view kSceneDescriptorInstanceOverrideTargetMissing = "scene.descriptor.instance_override_target_missing";
  inline constexpr std::string_view kSceneDescriptorInstanceUnreadable = "scene.descriptor.instance_unreadable";
  inline constexpr std::string_view kSceneDescriptorLayoutRevisionInvalid = "scene.descriptor.layout_revision_invalid";
  inline constexpr std::string_view kSceneDescriptorLightNodeIndexOutOfRange = "scene.descriptor.light_node_index_out_of_range";
  inline constexpr std::string_view kSceneDescriptorLocalFogNodeIndexOutOfRange = "scene.descriptor.local_fog_node_index_out_of_range";
  inline constexpr std::string_view kSceneDescriptorLodPolicyInvalid = "scene.descriptor.lod_policy_invalid";
  inline constexpr std::string_view kSceneDescriptorMaskFormatInvalid = "scene.descriptor.mask_format_invalid";
  inline constexpr std::string_view kSceneDescriptorNodeIdDuplicate = "scene.descriptor.node_id_duplicate";
  inline constexpr std::string_view kSceneDescriptorNodeIdInvalid = "scene.descriptor.node_id_invalid";
  inline constexpr std::string_view kSceneDescriptorNodeParentOutOfRange = "scene.descriptor.node_parent_out_of_range";
  inline constexpr std::string_view kSceneDescriptorNodePathInvalid = "scene.descriptor.node_path_invalid";
  inline constexpr std::string_view kSceneDescriptorOverrideUnknown = "scene.descriptor.override_unknown";
  inline constexpr std::string_view kSceneDescriptorOverrideUnsupported = "scene.descriptor.override_unsupported";
  inline constexpr std::string_view kSceneDescriptorPartKindUnknown = "scene.descriptor.part_kind_unknown";
  //! The physics sidecar of a re-cooked scene cannot be cooked again: its
  //! recorded source is in no mount the import has, or cannot be read.
  inline constexpr std::string_view kSceneDescriptorPhysicsSourceReadFailed = "scene.descriptor.physics_source_read_failed";
  inline constexpr std::string_view kSceneDescriptorPhysicsSourceUnlocated = "scene.descriptor.physics_source_unlocated";
  inline constexpr std::string_view kSceneDescriptorPostProcessInvalid = "scene.descriptor.post_process_invalid";
  inline constexpr std::string_view kSceneDescriptorPropertyOutOfRange = "scene.descriptor.property_out_of_range";
  inline constexpr std::string_view kSceneDescriptorRecookRequired = "scene.descriptor.recook_required";
  inline constexpr std::string_view kSceneDescriptorReferenceMissing = "scene.descriptor.reference_missing";
  inline constexpr std::string_view kSceneDescriptorReferenceTypeMismatch = "scene.descriptor.reference_type_mismatch";
  inline constexpr std::string_view kSceneDescriptorRenderableNodeIndexOutOfRange = "scene.descriptor.renderable_node_index_out_of_range";
  inline constexpr std::string_view kSceneDescriptorRequestInvalid = "scene.descriptor.request_invalid";
  inline constexpr std::string_view kSceneDescriptorRequestInvalidJson = "scene.descriptor.request_invalid_json";
  inline constexpr std::string_view kSceneDescriptorSchemaValidationFailed = "scene.descriptor.schema_validation_failed";
  inline constexpr std::string_view kSceneDescriptorSchemaValidatorFailure = "scene.descriptor.schema_validator_failure";
  inline constexpr std::string_view kSceneDescriptorStartingCameraOutOfRange = "scene.descriptor.starting_camera_out_of_range";
  inline constexpr std::string_view kSceneDescriptorStartingInputContextDuplicate = "scene.descriptor.starting_input_context_duplicate";
  inline constexpr std::string_view kSceneDescriptorSurfaceIdInvalid = "scene.descriptor.surface_id_invalid";
  inline constexpr std::string_view kSceneDescriptorSurfaceInvalid = "scene.descriptor.surface_invalid";
  inline constexpr std::string_view kSceneDescriptorTextureDescriptorMissing = "scene.descriptor.texture_descriptor_missing";
  inline constexpr std::string_view kSceneEnvironmentRecordSizeInvalid = "scene.environment.record_size_invalid";
  inline constexpr std::string_view kSceneEnvironmentRecordSizeMismatch = "scene.environment.record_size_mismatch";
  inline constexpr std::string_view kSceneEnvironmentRecordTooSmall = "scene.environment.record_too_small";
  inline constexpr std::string_view kSceneGeometryKeyMissing = "scene.geometry_key_missing";
  inline constexpr std::string_view kSceneImportPropertyInvalid = "scene.import.property_invalid";
  inline constexpr std::string_view kSceneLightInvalidParameters = "scene.light.invalid_parameters";
  inline constexpr std::string_view kSceneLightPhotometryInvalid = "scene.light.photometry_invalid";
  inline constexpr std::string_view kSceneLightUnsupported = "scene.light.unsupported";
  inline constexpr std::string_view kSceneLocalFogVolumeInvalidParameters = "scene.local_fog_volume.invalid_parameters";
  inline constexpr std::string_view kSceneNodeFlagsInvalid = "scene.node.flags_invalid";
  inline constexpr std::string_view kScenePruningReparentSkipped = "scene.pruning.reparent_skipped";
  inline constexpr std::string_view kScenePruningSingular = "scene.pruning.singular";
  inline constexpr std::string_view kSceneRequestMissing = "scene.request_missing";
  //! A re-cooked scene keeps the scripts of the scene it replaces on the same
  //! nodes; these name what it cannot keep, and a failure to keep them.
  inline constexpr std::string_view kSceneScriptsCarryFailed = "scene.scripts.carry_failed";
  inline constexpr std::string_view kSceneScriptsChangeNodeMissing = "scene.scripts.change_node_missing";
  inline constexpr std::string_view kSceneScriptsNodeMissing = "scene.scripts.node_missing";
  inline constexpr std::string_view kSceneScriptsNodeValueMissing = "scene.scripts.node_value_missing";
  inline constexpr std::string_view kSceneSerializeFailed = "scene.serialize_failed";
  inline constexpr std::string_view kSceneStageFailed = "scene.stage_failed";
  inline constexpr std::string_view kSceneStartingCameraNotACamera = "scene.starting_camera.not_a_camera";
  inline constexpr std::string_view kSceneStartingCameraNotAnInstanceRoot = "scene.starting_camera.not_an_instance_root";
  inline constexpr std::string_view kSceneStartingCameraUnresolved = "scene.starting_camera.unresolved";
  inline constexpr std::string_view kSceneTransformSanitized = "scene.transform_sanitized";
  //! What script imports found.
  inline constexpr std::string_view kScriptAssetCompileFailed = "script.asset.compile_failed";
  inline constexpr std::string_view kScriptAssetCompilerUnavailable = "script.asset.compiler_unavailable";
  inline constexpr std::string_view kScriptAssetDataOffsetOverflow = "script.asset.data_offset_overflow";
  inline constexpr std::string_view kScriptAssetDeclarationUnencodable = "script.asset.declaration_unencodable";
  inline constexpr std::string_view kScriptAssetDescriptorEmitFailed = "script.asset.descriptor_emit_failed";
  inline constexpr std::string_view kScriptAssetExternalSourceUnmounted = "script.asset.external_source_unmounted";
  inline constexpr std::string_view kScriptAssetIndexRegistrationFailed = "script.asset.index_registration_failed";
  inline constexpr std::string_view kScriptAssetIoUnavailable = "script.asset.io_unavailable";
  inline constexpr std::string_view kScriptAssetPayloadTooLarge = "script.asset.payload_too_large";
  inline constexpr std::string_view kScriptAssetPipelineException = "script.asset.pipeline_exception";
  inline constexpr std::string_view kScriptAssetReaderUnavailable = "script.asset.reader_unavailable";
  inline constexpr std::string_view kScriptAssetResourceIndexOverflow = "script.asset.resource_index_overflow";
  inline constexpr std::string_view kScriptAssetScriptsDataExistsCheckFailed = "script.asset.scripts_data_exists_check_failed";
  inline constexpr std::string_view kScriptAssetScriptsDataReadFailed = "script.asset.scripts_data_read_failed";
  inline constexpr std::string_view kScriptAssetScriptsDataWriteFailed = "script.asset.scripts_data_write_failed";
  inline constexpr std::string_view kScriptAssetScriptsPairMismatch = "script.asset.scripts_pair_mismatch";
  inline constexpr std::string_view kScriptAssetScriptsTableExistsCheckFailed = "script.asset.scripts_table_exists_check_failed";
  inline constexpr std::string_view kScriptAssetScriptsTableReadFailed = "script.asset.scripts_table_read_failed";
  inline constexpr std::string_view kScriptAssetScriptsTableSizeInvalid = "script.asset.scripts_table_size_invalid";
  inline constexpr std::string_view kScriptAssetScriptsTableWriteFailed = "script.asset.scripts_table_write_failed";
  inline constexpr std::string_view kScriptAssetSourceReadFailed = "script.asset.source_read_failed";
  inline constexpr std::string_view kScriptAssetTableRegistryUnavailable = "script.asset.table_registry_unavailable";
  inline constexpr std::string_view kScriptRequestInvalidImportKind = "script.request.invalid_import_kind";
  inline constexpr std::string_view kScriptRequestTargetSceneVirtualPathMissing = "script.request.target_scene_virtual_path_missing";
  inline constexpr std::string_view kScriptSidecarDuplicateSlotConflict = "script.sidecar.duplicate_slot_conflict";
  inline constexpr std::string_view kScriptSidecarInflightTargetSceneAmbiguous = "script.sidecar.inflight_target_scene_ambiguous";
  inline constexpr std::string_view kScriptSidecarInstanceOverrideInvalid = "script.sidecar.instance_override_invalid";
  inline constexpr std::string_view kScriptSidecarInstanceOverrideUnresolved = "script.sidecar.instance_override_unresolved";
  inline constexpr std::string_view kScriptSidecarInstanceRootInvalid = "script.sidecar.instance_root_invalid";
  inline constexpr std::string_view kScriptSidecarInstanceSceneUnavailable = "script.sidecar.instance_scene_unavailable";
  inline constexpr std::string_view kScriptSidecarInstanceScriptUnavailable = "script.sidecar.instance_script_unavailable";
  inline constexpr std::string_view kScriptSidecarIoUnavailable = "script.sidecar.io_unavailable";
  inline constexpr std::string_view kScriptSidecarNodePathInvalid = "script.sidecar.node_path_invalid";
  inline constexpr std::string_view kScriptSidecarNodeRefUnresolved = "script.sidecar.node_ref_unresolved";
  inline constexpr std::string_view kScriptSidecarParamAssetKindMismatch = "script.sidecar.param_asset_kind_mismatch";
  inline constexpr std::string_view kScriptSidecarParamAssetUnresolved = "script.sidecar.param_asset_unresolved";
  inline constexpr std::string_view kScriptSidecarParamCountOverflow = "script.sidecar.param_count_overflow";
  inline constexpr std::string_view kScriptSidecarParamDuplicate = "script.sidecar.param_duplicate";
  inline constexpr std::string_view kScriptSidecarParamInvalid = "script.sidecar.param_invalid";
  inline constexpr std::string_view kScriptSidecarParamNodeOutOfRange = "script.sidecar.param_node_out_of_range";
  inline constexpr std::string_view kScriptSidecarParamOffsetOverflow = "script.sidecar.param_offset_overflow";
  inline constexpr std::string_view kScriptSidecarParamTypeMismatch = "script.sidecar.param_type_mismatch";
  inline constexpr std::string_view kScriptSidecarParamUndeclared = "script.sidecar.param_undeclared";
  inline constexpr std::string_view kScriptSidecarParseFailed = "script.sidecar.parse_failed";
  inline constexpr std::string_view kScriptSidecarPipelineException = "script.sidecar.pipeline_exception";
  inline constexpr std::string_view kScriptSidecarReaderUnavailable = "script.sidecar.reader_unavailable";
  inline constexpr std::string_view kScriptSidecarSceneEmitFailed = "script.sidecar.scene_emit_failed";
  inline constexpr std::string_view kScriptSidecarScenePatchFailed = "script.sidecar.scene_patch_failed";
  inline constexpr std::string_view kScriptSidecarSchemaValidationFailed = "script.sidecar.schema_validation_failed";
  inline constexpr std::string_view kScriptSidecarSchemaValidatorFailure = "script.sidecar.schema_validator_failure";
  inline constexpr std::string_view kScriptSidecarScriptDeclarationsUnreadable = "script.sidecar.script_declarations_unreadable";
  inline constexpr std::string_view kScriptSidecarScriptRefNotScriptAsset = "script.sidecar.script_ref_not_script_asset";
  inline constexpr std::string_view kScriptSidecarScriptRefUnresolved = "script.sidecar.script_ref_unresolved";
  inline constexpr std::string_view kScriptSidecarSlotCountOverflow = "script.sidecar.slot_count_overflow";
  inline constexpr std::string_view kScriptSidecarSlotIdInvalid = "script.sidecar.slot_id_invalid";
  inline constexpr std::string_view kScriptSidecarSourceMissing = "script.sidecar.source_missing";
  inline constexpr std::string_view kScriptSidecarSourceReadFailed = "script.sidecar.source_read_failed";
  inline constexpr std::string_view kScriptSidecarTargetSceneInvalid = "script.sidecar.target_scene_invalid";
  inline constexpr std::string_view kScriptSidecarTargetSceneMissing = "script.sidecar.target_scene_missing";
  inline constexpr std::string_view kScriptSidecarTargetSceneNotScene = "script.sidecar.target_scene_not_scene";
  inline constexpr std::string_view kScriptSidecarTargetSceneReadFailed = "script.sidecar.target_scene_read_failed";
  inline constexpr std::string_view kScriptSidecarTargetSceneVirtualPathInvalid = "script.sidecar.target_scene_virtual_path_invalid";
  //! What texture imports found.
  inline constexpr std::string_view kTextureCookFailed = "texture.cook_failed";
  inline constexpr std::string_view kTextureCubemapFaceSizeMissing = "texture.cubemap_face_size_missing";
  inline constexpr std::string_view kTextureCubemapFacesMissing = "texture.cubemap_faces_missing";
  inline constexpr std::string_view kTextureDescInvalid = "texture.desc_invalid";
  inline constexpr std::string_view kTextureDescriptorInvalidJson = "texture.descriptor.invalid_json";
  inline constexpr std::string_view kTextureDescriptorSchemaValidationFailed = "texture.descriptor.schema_validation_failed";
  inline constexpr std::string_view kTextureDescriptorSchemaValidatorFailure = "texture.descriptor.schema_validator_failure";
  inline constexpr std::string_view kTextureEmitFailed = "texture.emit_failed";
  inline constexpr std::string_view kTextureFallbackDescriptorEmitFailed = "texture.fallback_descriptor_emit_failed";
  inline constexpr std::string_view kTextureFallbackDescriptorMissing = "texture.fallback_descriptor_missing";
  inline constexpr std::string_view kTextureHalfNarrowing = "texture.half_narrowing";
  inline constexpr std::string_view kTextureJobDescriptorMissing = "texture.descriptor_missing";
  inline constexpr std::string_view kTexturePackingPolicyUnknown = "texture.packing_policy_unknown";
  inline constexpr std::string_view kTexturePlaceholderUsed = "texture.placeholder_used";
  inline constexpr std::string_view kTextureReadFailed = "texture.read_failed";
  inline constexpr std::string_view kTextureReaderMissing = "texture.reader_missing";
  inline constexpr std::string_view kTextureSourceMissing = "texture.source_missing";
  //! Codes built for one use each, by the job that reports them.
  inline constexpr std::string_view kImportRequirementsIndexLoadFailed = "import.requirements.index_load_failed";
  inline constexpr std::string_view kMaterialRemapIndexLoadFailed = "import.material_remap.index_load_failed";
  inline constexpr std::string_view kPhysicsShapeIndexLoadFailed = "physics.shape.index_load_failed";
  inline constexpr std::string_view kGeometryDescriptorIndexLoadFailed = "geometry.descriptor.index_load_failed";
  inline constexpr std::string_view kMaterialDescriptorIndexLoadFailed = "material.descriptor.index_load_failed";
  inline constexpr std::string_view kInputImportIndexLoadFailed = "input.import.index_load_failed";
  inline constexpr std::string_view kScriptSidecarIndexLoadFailed = "script.sidecar.index_load_failed";
  inline constexpr std::string_view kPhysicsSidecarIndexLoadFailed = "physics.sidecar.index_load_failed";
  inline constexpr std::string_view kMaterialDescriptorTextureDescriptorInvalid = "material.descriptor.texture_descriptor_invalid";
  inline constexpr std::string_view kSceneDescriptorTextureDescriptorInvalid = "scene.descriptor.texture_descriptor_invalid";
  inline constexpr std::string_view kSceneDescriptorCubemapFormatInvalid = "scene.descriptor.cubemap_format_invalid";
// clang-format on
} // namespace oxygen::content::import::import_codes
