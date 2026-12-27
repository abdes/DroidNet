//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Vortex/PreparedSceneFrame.h>
#include <Oxygen/Vortex/RenderContext.h>
#include <Oxygen/Vortex/Resources/ResidencyStats.h>
#include <Oxygen/Vortex/ScenePrep/PreparedScene.h>
#include <Oxygen/Vortex/ScenePrep/SceneDraws.h>
#include <Oxygen/Vortex/Types/DrawRun.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::vortex {

struct MaterialMotion;
class Renderer;
class RowWritePass;
class SceneTextures;
class PostProcessService;

namespace upload {
  class TransientStructuredBuffer;
} // namespace upload

class InitViewsModule {
public:
  struct PreparedSceneViewStorage {
    bool published { false };
    std::vector<DrawRun> draw_runs;
    std::vector<DrawWithState> motion_vector_draws;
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
  //! The draws of all scenes that are drawn.
  OXGN_VRTX_NDAPI auto GetDrawStats() const -> resources::ResidencyStats;

private:
  //! Keeps their memory for the next frame.
  auto ForgetPreparedViews() -> void;
  //! What is kept of the scene of `ctx` from frame to frame. Made when it is
  //! new. Null when there is nothing to draw it with.
  auto KeepScene(const RenderContext& ctx)
    -> observer_ptr<sceneprep::PreparedScene>;
  //! Chooses what a view shows of the scene, and makes what is missing of it.
  auto PrepareView(sceneprep::PreparedScene& scene,
    const RenderContext::ViewExecutionEntry& entry) -> void;
  //! Sends the materials, places and draws that changed, once all views are
  //! prepared, and tells the views where they are.
  /*!
   \throws std::runtime_error when they cannot be sent, so that no view is
   drawn with rows that are not there.
  */
  auto UploadRows(sceneprep::PreparedScene& scene) -> void;
  //! Gives each view the draws of the scene, as the GPU has them now.
  auto PublishDraws(sceneprep::PreparedScene& scene) -> void;
  auto PublishMotion(const MaterialMotion& motion,
    const sceneprep::PreparedScene& prepared) -> void;

  std::uint64_t next_preparation_revision_ { 1 };
  Renderer& renderer_;
  observer_ptr<PostProcessService> post_process_;
  sceneprep::DrawContent content_;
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
  std::unordered_map<ViewId, PreparedSceneViewStorage> prepared_views_;
};

} // namespace oxygen::vortex
