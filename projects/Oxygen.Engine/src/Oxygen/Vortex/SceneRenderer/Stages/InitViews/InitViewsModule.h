//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <memory>
#include <unordered_map>
#include <vector>

#include <glm/vec4.hpp>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Vortex/PreparedSceneFrame.h>
#include <Oxygen/Vortex/Resources/ResidencyStats.h>
#include <Oxygen/Vortex/ScenePrep/PreparedScene.h>
#include <Oxygen/Vortex/ScenePrep/RenderItemData.h>
#include <Oxygen/Vortex/ScenePrep/ScenePrepState.h>
#include <Oxygen/Vortex/ScenePrep/ViewSceneState.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::vortex {

struct RenderContext;
class Renderer;
class RowWritePass;
class SceneTextures;
class PostProcessService;

namespace sceneprep {
  class ScenePrepPipeline;
} // namespace sceneprep

namespace resources {
  class TextureResidency;
} // namespace resources

namespace upload {
  class TransientStructuredBuffer;
} // namespace upload

class InitViewsModule {
public:
  struct PreparedSceneViewStorage {
    bool published { false };
    std::vector<sceneprep::RenderItemData> render_items;
    std::vector<DrawMetadata> draw_metadata;
    std::vector<PreparedSceneFrame::PartitionRange> partitions;
    std::vector<glm::vec4> draw_bounding_spheres;
    std::vector<PreparedSceneFrame::DrawSource> draw_sources;
    std::vector<DrawCullRecord> draw_cull_records;
    std::vector<ShadowCasterSource> shadow_caster_sources;
    std::vector<MaterialShadingConstants> shadow_materials;
    std::vector<std::uint64_t> shadow_texture_revisions;
    std::vector<MaterialWpoPublication> current_material_wpo_publications;
    std::vector<MaterialWpoPublication> previous_material_wpo_publications;
    std::vector<MotionVectorStatusPublication>
      current_motion_vector_status_publications;
    std::vector<MotionVectorStatusPublication>
      previous_motion_vector_status_publications;
    std::vector<VelocityDrawMetadata> velocity_draw_metadata;
    PreparedSceneFrame prepared_frame {};
  };

  OXGN_VRTX_API explicit InitViewsModule(
    Renderer& renderer, observer_ptr<PostProcessService> post_process = {});
  OXGN_VRTX_API ~InitViewsModule();

  OXYGEN_MAKE_NON_COPYABLE(InitViewsModule)
  OXYGEN_MAKE_NON_MOVABLE(InitViewsModule)

  //! Lets go what the last frame has drawn, and all that is kept of scenes that
  //! have ended. The asset loader never evicts an asset that somebody holds.
  OXGN_VRTX_API auto OnFrameStart(frame::Slot slot) -> void;

  OXGN_VRTX_API void Execute(RenderContext& ctx, SceneTextures& scene_textures);

  //! Forgets what a view that is gone knew about the scene.
  OXGN_VRTX_API auto RemoveViewState(ViewId view_id) -> void;

  OXGN_VRTX_NDAPI auto GetPreparedSceneFrame(ViewId view_id) const
    -> const PreparedSceneFrame*;

  //! The places of the shapes of all scenes that are drawn.
  OXGN_VRTX_NDAPI auto GetShapeStats() const -> resources::ResidencyStats;

private:
  //! Keeps their memory for the next frame.
  auto ForgetPreparedViews() -> void;
  //! What is kept of the scene of `ctx` from frame to frame. Made when it is
  //! new. Null when there is nothing to draw it with.
  auto KeepScene(const RenderContext& ctx)
    -> observer_ptr<sceneprep::PreparedScene>;
  //! Sends the materials and places that changed, once all views are prepared,
  //! and tells the views where they are.
  /*!
   \throws std::runtime_error when they cannot be sent, so that no view is
   drawn with rows that are not there.
  */
  auto UploadRows(sceneprep::PreparedScene& scene) -> void;

  std::uint64_t next_preparation_revision_ { 1 };
  Renderer& renderer_;
  observer_ptr<PostProcessService> post_process_;
  observer_ptr<resources::TextureResidency> textures_;
  std::unique_ptr<upload::TransientStructuredBuffer>
    current_material_wpo_buffer_;
  std::unique_ptr<upload::TransientStructuredBuffer>
    previous_material_wpo_buffer_;
  std::unique_ptr<upload::TransientStructuredBuffer>
    current_motion_vector_status_buffer_;
  std::unique_ptr<upload::TransientStructuredBuffer>
    previous_motion_vector_status_buffer_;
  std::unique_ptr<upload::TransientStructuredBuffer>
    velocity_draw_metadata_buffer_;
  observer_ptr<RowWritePass> row_write_pass_;
  std::unordered_map<scene::Scene::LifetimeId,
    std::unique_ptr<sceneprep::PreparedScene>>
    prepared_scenes_;
  std::unique_ptr<sceneprep::ScenePrepPipeline> scene_prep_;
  sceneprep::ScenePrepState scene_prep_state_;
  std::unordered_map<ViewId, PreparedSceneViewStorage> prepared_views_;
  std::unordered_map<ViewId, sceneprep::ViewSceneState> view_scene_states_;
};

} // namespace oxygen::vortex
