# ===-----------------------------------------------------------------------===#
# Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
# copy at https://opensource.org/licenses/BSD-3-Clause.
# SPDX-License-Identifier: BSD-3-Clause
# ===-----------------------------------------------------------------------===#

# ------------------------------------------------------------------------------
# Dependencies
# ------------------------------------------------------------------------------

find_package(GTest REQUIRED CONFIG)
find_package(nlohmann_json REQUIRED CONFIG)

# ==============================================================================
# Build instructions
# ==============================================================================

include(GTestHelpers)

# -- Library Link Test ---------------------------------------------------------

set(link_test_target "Oxygen.Vortex.LinkTest")
add_executable(
  ${link_test_target}
  "Fakes/Graphics.h"
  "Link_test.cpp"
)
set_target_properties(
  ${link_test_target}
  PROPERTIES
    FOLDER
      "Testing"
)
target_compile_definitions(
  ${link_test_target}
  PRIVATE
    OXYGEN_VORTEX_SOURCE_DIR="${PROJECT_SOURCE_DIR}/src/Oxygen/Vortex"
)
target_link_libraries(${link_test_target} PRIVATE oxygen::vortex)
add_test(NAME ${link_test_target} COMMAND ${link_test_target})

# -- GTest Test Programs -------------------------------------------------------

m_gtest_program(RendererCapability SOURCES "RendererCapability_test.cpp")

m_gtest_program(GpuTimelineProfiler SOURCES "GpuTimelineProfiler_test.cpp")
m_gtest_program(IblWorkBudget SOURCES "IblWorkBudget_test.cpp")
target_link_libraries(
  Oxygen.Vortex.GpuTimelineProfiler.Tests
  PRIVATE
    nlohmann_json::nlohmann_json
)

m_gtest_program(
  DiagnosticsService
  SOURCES
    "Fakes/Graphics.h"
    "DiagnosticsService_test.cpp"
)

m_gtest_program(GpuWorkSummary SOURCES "GpuWorkSummarizer_test.cpp")

m_gtest_program(
  DiagnosticsFrameLedger
  SOURCES
    "DiagnosticsFrameLedger_test.cpp"
)

m_gtest_program(
  DiagnosticsCaptureManifest
  SOURCES
    "DiagnosticsCaptureManifest_test.cpp"
)
target_link_libraries(
  Oxygen.Vortex.DiagnosticsCaptureManifest.Tests
  PRIVATE
    nlohmann_json::nlohmann_json
)

m_gtest_program(
  ShaderDebugModeRegistry
  SOURCES
    "ShaderDebugModeRegistry_test.cpp"
    "ViewModeCatalog_test.cpp"
)

m_gtest_program(Highlights SOURCES "Highlights_test.cpp")

m_gtest_program(RenderContext SOURCES "RenderContext_test.cpp")

m_gtest_program(ViewPickPass SOURCES "Passes/ViewPickPass_test.cpp")

m_gtest_program(
  SceneRendererShell
  SOURCES
    "SceneRendererShell_test.cpp"
    "Exposure/Fixtures/ExposureTestTags.cpp"
)

m_gtest_program(SceneTextures SOURCES "SceneTextures_test.cpp")

m_gtest_program(SceneTextureLeasePool SOURCES "SceneTextureLeasePool_test.cpp")

m_gtest_program(RetainedTexturePool SOURCES "RetainedTexturePool_test.cpp")

m_gtest_program(
  LightingService
  SOURCES
    "Fixtures/LitScene.h"
    "LightingService_test.cpp"
    "Lighting/LightPhotometry_test.cpp"
    "Lighting/LightEvaluationRecords_test.cpp"
)
target_sources(
  Oxygen.Vortex.LightingService.Tests
  PRIVATE
    "../Lighting/Internal/LightGridBuilder.cpp"
    "../Lighting/Internal/LightEvaluationRecords.cpp"
)

m_gtest_program(
  SceneLocalLights
  SOURCES
    "Fakes/GpuRows.h"
    "Fakes/Graphics.h"
    "Fakes/StagingProvider.h"
    "Fixtures/LitScene.h"
    "Fixtures/SceneLocalLightsTest.cpp"
    "Fixtures/SceneLocalLightsTest.h"
    "Lighting/LightStages_test.cpp"
    "Lighting/SceneLocalLights_edits_test.cpp"
    "Lighting/SceneLocalLights_test.cpp"
)
target_sources(
  Oxygen.Vortex.SceneLocalLights.Tests
  PRIVATE
    "../Lighting/Internal/LightEvaluationRecords.cpp"
)

m_gtest_program(PostProcessService SOURCES "PostProcessService_test.cpp")

m_gtest_program(
  SceneLocalShadows
  SOURCES
    "Fakes/GpuRows.h"
    "Fakes/Graphics.h"
    "Fakes/StagingProvider.h"
    "Fixtures/CasterScene.h"
    "Fixtures/TestLights.h"
    "Shadows/LightReach_test.cpp"
    "Shadows/LocalShadowProjection_test.cpp"
    "Shadows/SceneLocalShadows_test.cpp"
)

m_gtest_program(
  ShadowService
  SOURCES
    "Fixtures/CasterScene.h"
    "Fixtures/MeshRasterStateTest.h"
    "Fixtures/TestLights.h"
    "ShadowService_test.cpp"
    "ShadowRetirement_test.cpp"
)
target_compile_definitions(
  Oxygen.Vortex.ShadowService.Tests
  PRIVATE
    OXYGEN_D3D12_VORTEX_SHADER_SOURCE_DIR="${PROJECT_SOURCE_DIR}/src/Oxygen/Graphics/Direct3D12/Shaders/Vortex"
)

m_gtest_program(
  EnvironmentLightingService
  SOURCES
    "EnvironmentLightingService_test.cpp"
)
target_link_libraries(
  Oxygen.Vortex.EnvironmentLightingService.Tests
  PRIVATE
    oxygen::serio::testing
)

m_gtest_program(
  SceneRendererPublication
  SOURCES
    "SceneRendererPublication_test.cpp"
)

m_gtest_program(
  SceneRendererDeferredCore
  SOURCES
    "Fixtures/MeshRasterStateTest.h"
    "SceneRendererDeferredCore_test.cpp"
)

m_gtest_program(
  OcclusionModule
  SOURCES
    "Fakes/Graphics.h"
    "OcclusionModule_test.cpp"
)

add_custom_target(
  Oxygen.Vortex.SceneRendererShell
  DEPENDS
    Oxygen.Vortex.SceneRendererShell.Tests
)

add_custom_target(
  Oxygen.Vortex.SceneTextures
  DEPENDS
    Oxygen.Vortex.SceneTextures.Tests
)

add_custom_target(
  Oxygen.Vortex.SceneTextureLeasePool
  DEPENDS
    Oxygen.Vortex.SceneTextureLeasePool.Tests
)

add_custom_target(
  Oxygen.Vortex.RetainedTexturePool
  DEPENDS
    Oxygen.Vortex.RetainedTexturePool.Tests
)

add_custom_target(
  Oxygen.Vortex.LightingService
  DEPENDS
    Oxygen.Vortex.LightingService.Tests
)

add_custom_target(
  Oxygen.Vortex.PostProcessService
  DEPENDS
    Oxygen.Vortex.PostProcessService.Tests
)

add_custom_target(
  Oxygen.Vortex.DiagnosticsService
  DEPENDS
    Oxygen.Vortex.DiagnosticsService.Tests
)

add_custom_target(
  Oxygen.Vortex.DiagnosticsFrameLedger
  DEPENDS
    Oxygen.Vortex.DiagnosticsFrameLedger.Tests
)

add_custom_target(
  Oxygen.Vortex.DiagnosticsCaptureManifest
  DEPENDS
    Oxygen.Vortex.DiagnosticsCaptureManifest.Tests
)

add_custom_target(
  Oxygen.Vortex.ShaderDebugModeRegistry
  DEPENDS
    Oxygen.Vortex.ShaderDebugModeRegistry.Tests
)

add_custom_target(
  Oxygen.Vortex.ShadowService
  DEPENDS
    Oxygen.Vortex.ShadowService.Tests
)

add_custom_target(
  Oxygen.Vortex.EnvironmentLightingService
  DEPENDS
    Oxygen.Vortex.EnvironmentLightingService.Tests
)

add_custom_target(
  Oxygen.Vortex.SceneRendererPublication
  DEPENDS
    Oxygen.Vortex.SceneRendererPublication.Tests
)

add_custom_target(
  Oxygen.Vortex.SceneRendererDeferredCore
  DEPENDS
    Oxygen.Vortex.SceneRendererDeferredCore.Tests
)

add_custom_target(
  Oxygen.Vortex.OcclusionModule
  DEPENDS
    Oxygen.Vortex.OcclusionModule.Tests
)

m_gtest_program(
  SceneCameraViewResolver
  SOURCES
    "SceneCameraViewResolver_test.cpp"
)

m_gtest_program(
  RenderContextMaterializer
  SOURCES
    "Fakes/Graphics.h"
    "Internal/RenderContextMaterializer_test.cpp"
)

m_gtest_program(CompositingPass SOURCES "Internal/CompositingPass_test.cpp")

m_gtest_program(
  RendererCompositionQueue
  SOURCES
    "RendererCompositionQueue_test.cpp"
)

m_gtest_program(
  SinglePassHarnessFacade
  SOURCES
    "Fakes/Graphics.h"
    "Harness/SinglePassHarnessFacade_test.cpp"
)

m_gtest_program(
  RenderGraphHarnessFacade
  SOURCES
    "Fakes/Graphics.h"
    "Harness/RenderGraphHarnessFacade_test.cpp"
)

m_gtest_program(
  OffscreenSceneFacade
  SOURCES
    "Fakes/Graphics.h"
    "Harness/OffscreenSceneFacade_test.cpp"
)

m_gtest_program(
  RendererPublicationSplit
  SOURCES
    "Fakes/Graphics.h"
    "Internal/RuntimeViewPublication_test.cpp"
)

m_gtest_program(
  DeformationHistoryCache
  SOURCES
    "Internal/DeformationHistoryCache_test.cpp"
)

m_gtest_program(MaterialMotion SOURCES "Internal/MaterialMotion_test.cpp")

m_gtest_program(
  PreviousViewHistoryCache
  SOURCES
    "Internal/PreviousViewHistoryCache_test.cpp"
)

m_gtest_program(
  RendererFacadePresets
  SOURCES
    "Fakes/Graphics.h"
    "Harness/FacadePresets_test.cpp"
)

m_gtest_program(
  UploadCoordinator
  SOURCES
    "Fakes/Graphics.h"
    "Fixtures/UploadCoordinatorTest.cpp"
    "Fixtures/UploadCoordinatorTest.h"
    "Upload/UploadCoordinator_buffer_test.cpp"
    "Upload/UploadCoordinator_async_test.cpp"
    "Upload/UploadCoordinator_retirement_test.cpp"
    "Upload/ImmutableTextureUpload_test.cpp"
    "Upload/UploadCoordinator_texture2d_test.cpp"
    "Upload/UploadCoordinator_texture3d_test.cpp"
    "Upload/UploadCoordinator_shutdown_test.cpp"
)

m_gtest_program(
  RingBufferStaging
  SOURCES
    "Fakes/Graphics.h"
    "Upload/RingBufferStaging_basic_test.cpp"
    "Upload/RingBufferStaging_error_test.cpp"
    "Fixtures/RingBufferStagingFixture.h"
    "Fixtures/UploadCoordinatorTest.cpp"
    "Fixtures/UploadCoordinatorTest.h"
)

m_gtest_program(UploadTracker SOURCES "Upload/UploadTracker_basic_test.cpp")

m_gtest_program(
  RowWritePass
  SOURCES
    "Fakes/Graphics.h"
    "Fakes/StagingProvider.h"
    "Passes/RowWritePass_test.cpp"
)

m_gtest_program(
  UploadPlanner
  SOURCES
    "Upload/UploadPlanner_basic_test.cpp"
    "Upload/UploadPlanner_buffer_test.cpp"
    "Upload/UploadPlanner_texture_test.cpp"
)

m_gtest_program(
  TransientStructuredBuffer
  SOURCES
    "Fakes/Graphics.h"
    "Upload/TransientStructuredBuffer_test.cpp"
    "Fixtures/RingBufferStagingFixture.h"
    "Fixtures/UploadCoordinatorTest.cpp"
    "Fixtures/UploadCoordinatorTest.h"
)

m_gtest_program(
  TransientConstantBuffer
  SOURCES
    "Fakes/Graphics.h"
    "Upload/TransientConstantBuffer_test.cpp"
    "Fixtures/RingBufferStagingFixture.h"
    "Fixtures/UploadCoordinatorTest.cpp"
    "Fixtures/UploadCoordinatorTest.h"
)

m_gtest_program(
  TextureResidency
  SOURCES
    "Fakes/Graphics.h"
    "Fixtures/TextureResidencyTest.cpp"
    "Fixtures/TextureResidencyTest.h"
    "Fixtures/TexturePayloads.h"
    "Resources/TextureResidency_basic_test.cpp"
    "Resources/TextureResidency_upload_test.cpp"
    "Resources/TextureResidency_eviction_test.cpp"
    "Resources/TextureResidency_failures_test.cpp"
    "Resources/CubeIlluminance_test.cpp"
)
target_link_libraries(
  Oxygen.Vortex.TextureResidency.Tests
  PRIVATE
    oxygen::serio::testing
)

m_gtest_program(
  MaterialResidency
  SOURCES
    "Fakes/Graphics.h"
    "Fakes/StagingProvider.h"
    "Fakes/TextureResidency.h"
    "Fixtures/MaterialResidencyTest.cpp"
    "Fixtures/MaterialResidencyTest.h"
    "Resources/MaterialResidency_lifetime_test.cpp"
    "Resources/MaterialResidency_values_test.cpp"
)

m_gtest_program(DrawPasses SOURCES "Resources/DrawPasses_test.cpp")

m_gtest_program(
  GeometryResidency
  SOURCES
    "Fakes/Graphics.h"
    "Fakes/StagingProvider.h"
    "Fixtures/GeometryResidencyTest.cpp"
    "Fixtures/GeometryResidencyTest.h"
    "Resources/GeometryResidency_lifetime_test.cpp"
    "Resources/GeometryResidency_sending_test.cpp"
    "Resources/GeometryMaintenance_bench.cpp"
)
target_link_libraries(
  Oxygen.Vortex.GeometryResidency.Tests
  PRIVATE
    oxygen::serio::testing
)

m_gtest_program(
  SceneDraws
  SOURCES
    "Fakes/GpuRows.h"
    "Fakes/Graphics.h"
    "Fakes/StagingProvider.h"
    "Fakes/TextureResidency.h"
    "Fixtures/GeometryResidencyTest.cpp"
    "Fixtures/GeometryResidencyTest.h"
    "Fixtures/SceneDrawsTest.cpp"
    "Fixtures/SceneDrawsTest.h"
    "ScenePrep/SceneDraws_edits_test.cpp"
    "ScenePrep/SceneDraws_test.cpp"
)

m_gtest_program(
  ScenePrep
  SOURCES
    "Fakes/Graphics.h"
    "Fakes/StagingProvider.h"
    "ScenePrep/ScenePrepHelpers.h"
    "ScenePrep/ChooseLods_test.cpp"
    "ScenePrep/DrawBins_test.cpp"
    "ScenePrep/PreparedScene_test.cpp"
    "ScenePrep/PreparedShapes_test.cpp"
    "ScenePrep/ShapeRows_test.cpp"
    "ScenePrep/Stages_test.cpp"
)

# Production exposure compute against controlled RGBA32 inputs on native D3D12.
if(WIN32)
  add_subdirectory(Support)
  add_subdirectory(Lighting)
  # Compile native fixture implementations once for correctness and benchmarks.
  add_library(
    oxygen-vortex-exposure-test-support
    STATIC
    "Exposure/Fixtures/ExposureAuxiliaryHandoff.cpp"
    "Exposure/Fixtures/ExposureGpuFixture.cpp"
    "Exposure/Fixtures/ExposureGpuFixture.h"
    "Exposure/Fixtures/ExposureGpuFixtureLifecycle.cpp"
    "Exposure/Fixtures/ExposureGpuFixtureService.cpp"
    "Exposure/Fixtures/ExposureLightingFixture.cpp"
    "Exposure/Fixtures/ExposureLightingFixture.h"
    "Exposure/Fixtures/ExposureSharedLifecycle.cpp"
    "Exposure/Fixtures/ExposureTestEngine.h"
    "Exposure/Fixtures/ExposureTestGraphics.cpp"
    "Exposure/Fixtures/ExposureTestGraphics.h"
    "Exposure/Fixtures/ExposureTestTags.cpp"
    "Exposure/Fixtures/ExposureTestTags.h"
  )
  set_target_properties(
    oxygen-vortex-exposure-test-support
    PROPERTIES
      FOLDER
        "Testing"
  )
  target_link_libraries(
    oxygen-vortex-exposure-test-support
    PUBLIC
      oxygen::vortex-test-support
      oxygen::cooker
      oxygen::vortex
      oxygen::graphics-direct3d12
      oxygen::serio::testing
      oxygen::testing
      nlohmann_json::nlohmann_json
  )
  gtest_program(
    "Oxygen.Vortex.Exposure.Tests"
    GPU
    SOURCES
      "Exposure/Adaptation_test.cpp"
      "Exposure/AtmosphereComposition_test.cpp"
      "Exposure/AtmospherePlanetShadow_test.cpp"
      "Exposure/CheckedConversion_test.cpp"
      "Exposure/ColorGrading_test.cpp"
      "Exposure/ComposedAdmission_test.cpp"
      "Exposure/Diagnostics_test.cpp"
      "Exposure/EnvironmentLifetime_test.cpp"
      "Exposure/FilterBounds_test.cpp"
      "Exposure/FogComposition_test.cpp"
      "Exposure/FogHistory_test.cpp"
      "Exposure/FogDirectionalShadows_test.cpp"
      "Exposure/DistantSky_test.cpp"
      "Exposure/Fp32Only_test.cpp"
      "Exposure/ProceduralGridMaterial_test.cpp"
      "Exposure/SceneDepthDebugMode_test.cpp"
      "Exposure/EditorAids_test.cpp"
      "Exposure/GpuDebugPrimitives_test.cpp"
      "Exposure/Fp32Reference_test.cpp"
      "Exposure/FrameDomain_test.cpp"
      "Exposure/IblSurface_test.cpp"
      "Exposure/ImmutableLutUpload_test.cpp"
      "Exposure/GpuFeedback_test.cpp"
      "Exposure/LargeMesh_test.cpp"
      "Exposure/LightingRadiance_test.cpp"
      "Exposure/LocalFog_test.cpp"
      "Exposure/Masks_test.cpp"
      "Exposure/MaterialTextures_test.cpp"
      "Exposure/Metering_test.cpp"
      "Exposure/ObjectEffects_test.cpp"
      "Exposure/PrecisionLifecycle_test.cpp"
      "Exposure/ProducerComposition_test.cpp"
      "Exposure/ProducerMaximum_test.cpp"
      "Exposure/ProducerPublication_test.cpp"
      "Exposure/QueuedConsumers_test.cpp"
      "Exposure/RangeGuards_test.cpp"
      "Exposure/ResidencyStats_test.cpp"
      "Exposure/RowWrite_test.cpp"
      "Exposure/SceneLifecycle_test.cpp"
      "Exposure/ScenePrecision_test.cpp"
      "Exposure/ScenePreparation_test.cpp"
      "Exposure/ShapeRows_test.cpp"
      "Exposure/SceneSharing_test.cpp"
      "Exposure/Sharing_test.cpp"
      "Exposure/SkyRadiance_test.cpp"
      "Exposure/SourceLoss_test.cpp"
      "Exposure/StateLifetime_test.cpp"
      "Exposure/Suitability_test.cpp"
      "Exposure/Tonemap_test.cpp"
      "Exposure/Transitions_test.cpp"
      "Exposure/ViewConstantsRecords_test.cpp"
    DEPS
      oxygen-vortex-exposure-test-support
  )
  gtest_program(
    "Oxygen.Vortex.Occlusion.Tests"
    GPU
    SOURCES
      "Occlusion/HzbPyramid_test.cpp"
      "Occlusion/IndirectDrawReference_test.cpp"
      "Occlusion/IndirectLists_test.cpp"
      "Occlusion/OcclusionGpuTest.h"
      "Occlusion/TwoPhaseOcclusion_test.cpp"
    DEPS
      oxygen-vortex-exposure-test-support
  )
  target_compile_definitions(
    oxygen-vortex-exposure-test-support
    PUBLIC
      OXYGEN_EXPOSURE_WORKSPACE="${PROJECT_SOURCE_DIR}"
  )
  # The native GPU fixtures exceed the standard COFF section-count limit.
  target_compile_options(
    oxygen-vortex-exposure-test-support
    PUBLIC
      $<$<CXX_COMPILER_ID:MSVC>:/bigobj>
  )
  # The arithmetic probe reaches camera helpers.
  oxygen_add_dxc_compute_probe(
    oxygen-vortex-tone-bounds-probe
    SOURCE "Shaders/ToneBoundsProbe.hlsl"
    PROFILE cs_6_8
    CONSUMER oxygen-vortex-exposure-test-support
    DEFINITION OXYGEN_EXPOSURE_TONE_PROBE
    CAMERA_VIEW_ENTRY
  )
  oxygen_add_dxc_compute_probe(
    oxygen-vortex-view-record-probe
    SOURCE "Shaders/ViewRecordProbe.hlsl"
    PROFILE cs_6_8
    CONSUMER "Oxygen.Vortex.Exposure.Tests"
    DEFINITION OXYGEN_VIEW_RECORD_PROBE
    CAMERA_VIEW_ENTRY
  )
  # The ExecuteIndirect reference draws also stay out of shaders.bin.
  set(
    indirect_reference_source
    "${CMAKE_CURRENT_SOURCE_DIR}/Shaders/IndirectDrawReference.hlsl"
  )
  set(
    indirect_reference_vs
    "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/IndirectDrawReference.VS.dxil"
  )
  set(
    indirect_reference_ps
    "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/IndirectDrawReference.PS.dxil"
  )
  add_custom_command(
    OUTPUT
      "${indirect_reference_vs}"
      "${indirect_reference_ps}"
    COMMAND
      ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>"
    COMMAND
      "${OXYGEN_DXC_EXECUTABLE}" -T vs_6_8 -E VS -O3 -HV 2021 -Fo
      "${indirect_reference_vs}" "${indirect_reference_source}"
    COMMAND
      "${OXYGEN_DXC_EXECUTABLE}" -T ps_6_8 -E PS -O3 -HV 2021 -Fo
      "${indirect_reference_ps}" "${indirect_reference_source}"
    DEPENDS
      "${OXYGEN_DXC_EXECUTABLE}"
      "Shaders/IndirectDrawReference.hlsl"
    VERBATIM
  )
  add_custom_target(
    oxygen-vortex-indirect-draw-reference
    DEPENDS
      "${indirect_reference_vs}"
      "${indirect_reference_ps}"
  )
  add_dependencies(
    "Oxygen.Vortex.Occlusion.Tests"
    oxygen-vortex-indirect-draw-reference
  )
  target_compile_definitions(
    "Oxygen.Vortex.Occlusion.Tests"
    PRIVATE
      OXYGEN_INDIRECT_DRAW_REFERENCE_VS="${indirect_reference_vs}"
      OXYGEN_INDIRECT_DRAW_REFERENCE_PS="${indirect_reference_ps}"
  )
endif()
