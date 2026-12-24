//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <array>
#include <cstddef>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Time/SimulationClock.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/ResolvedView.h>
#include <Oxygen/Graphics/Common/Types/Color.h>
#include <Oxygen/Vortex/CompositionView.h>
#include <Oxygen/Vortex/RenderMode.h>
#include <Oxygen/Vortex/SceneRenderer/DepthPrePassPolicy.h>
#include <Oxygen/Vortex/SceneRenderer/ShadingMode.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Occlusion/Types/DrawVisibility.h>
#include <Oxygen/Vortex/ShaderDebugMode.h>
#include <Oxygen/Vortex/Upload/TransientConstantBuffer.h>

namespace oxygen {
class Graphics;
}

namespace oxygen::graphics {
class Buffer;
class Framebuffer;
class Texture;
} // namespace oxygen::graphics

namespace oxygen::scene {
class Scene;
} // namespace oxygen::scene

namespace oxygen::vortex {
namespace postprocess {
  struct FrameExposureResources;
}

struct CompositionView;
class Renderer;
class RenderPass;
class SceneRenderer;

namespace internal {
  class PerViewScope;
} // namespace internal

template <typename... Ts> struct PassTypeList {
  static constexpr std::size_t size = sizeof...(Ts);
};

template <typename T, typename List> struct PassIndexOf;

template <typename T, typename... Ts>
struct PassIndexOf<T, PassTypeList<T, Ts...>>
  : std::integral_constant<std::size_t, 0> { };

template <typename T, typename U, typename... Ts>
struct PassIndexOf<T, PassTypeList<U, Ts...>>
  : std::integral_constant<std::size_t,
      1 + PassIndexOf<T, PassTypeList<Ts...>>::value> { };

template <typename T> struct PassIndexOf<T, PassTypeList<>> {
  static_assert(sizeof(T) == 0, "Pass type not found in KnownPassTypes");
};

using KnownPassTypes = PassTypeList<>;
static constexpr std::size_t kNumPassTypes = KnownPassTypes::size;

// The frame's shared render state: stages read and write its fields directly.
// NOLINTBEGIN(cppcoreguidelines-non-private-member-variables-in-classes)
// The implicit move constructor moves `pass_enable_flags` and `view_outputs`;
// MSVC's `std::unordered_map` move constructor is not noexcept (it allocates
// buckets for the moved-from map). Nothing move-constructs a RenderContext:
// the renderer owns it through `unique_ptr` and the context pool is immovable.
// NOLINTNEXTLINE(bugprone-exception-escape)
struct RenderContext {
  struct ScreenHzbRequest {
    bool current_furthest { false };
    bool current_closest { false };
    bool publish_previous_furthest { false };

    [[nodiscard]] auto WantsCurrentHzb() const noexcept -> bool
    {
      return current_furthest || current_closest;
    }

    [[nodiscard]] auto WantsPreviousFurthest() const noexcept -> bool
    {
      return publish_previous_furthest;
    }
  };

  struct AuxiliaryResolvedInput {
    CompositionView::AuxInputDesc input {};
    CompositionView::AuxOutputKind kind {
      CompositionView::AuxOutputKind::kColorTexture,
    };
    oxygen::ViewId producer_view_id { kInvalidViewId };
    bool valid { false };
    std::string debug_name;
  };

  struct ViewExecutionEntry {
    oxygen::ViewId view_id { kInvalidViewId };
    oxygen::ViewId exposure_view_id { kInvalidViewId };
    CompositionView::ViewStateHandle view_state_handle {
      CompositionView::kInvalidViewStateHandle
    };
    CompositionView::ViewStateHandle exposure_view_state_handle {
      CompositionView::kInvalidViewStateHandle
    };
    bool is_scene_view { false };
    bool is_reflection_capture { false };
    bool with_atmosphere { false };
    bool with_height_fog { false };
    bool with_local_fog { false };
    std::string debug_name;
    CompositionView::ViewKind view_kind { CompositionView::ViewKind::kPrimary };
    CompositionView::ViewFeatureProfile feature_profile {
      CompositionView::ViewFeatureProfile::kDefault,
    };
    CompositionView::ViewFeatureMask feature_mask {};
    std::vector<CompositionView::AuxOutputDesc> produced_aux_outputs;
    std::vector<CompositionView::AuxInputDesc> consumed_aux_outputs;
    std::vector<AuxiliaryResolvedInput> resolved_aux_inputs;
    observer_ptr<const CompositionView> composition_view;
    std::optional<ShadingMode> shading_mode_override;
    std::optional<RenderMode> render_mode_override;
    std::optional<ShaderDebugMode> shader_debug_mode_override;
    observer_ptr<const oxygen::ResolvedView> resolved_view;
    observer_ptr<graphics::Framebuffer> render_target;
    observer_ptr<graphics::Framebuffer> composite_source;
    observer_ptr<graphics::Framebuffer> primary_target;
    std::optional<scene::ExposureSettings> exposure_override;
    bool rendered { false };
  };

  std::unordered_map<size_t, bool> pass_enable_flags;
  observer_ptr<const graphics::Framebuffer> pass_target;
  //! The current view's camera constants, bound at b1. Each write is a new
  //! record; work recorded earlier keeps the record it bound.
  upload::ConstantBufferRecord view_constants;
  std::shared_ptr<const graphics::Buffer> material_constants;
  ShaderDebugMode shader_debug_mode { ShaderDebugMode::kDisabled };
  RenderMode render_mode { RenderMode::kSolid };
  graphics::Color wireframe_color { 1.0F, 1.0F, 1.0F, 1.0F };

  struct ViewSpecific {
    //! Engine-selected HDR resource mode; absent uses the scene family default.
    std::optional<Format> hdr_color_format;
    //! Frame-pinned FP32-only control; exposure and range protection stay
    //! active.
    bool hdr_fp32_only { false };
    std::shared_ptr<const postprocess::FrameExposureResources> frame_exposure;
    //! Captured camera/world/device discontinuity for this view's history.
    bool history_discontinuity { false };
    oxygen::ViewId view_id { kInvalidViewId };
    oxygen::ViewId exposure_view_id { kInvalidViewId };
    CompositionView::ViewStateHandle view_state_handle {
      CompositionView::kInvalidViewStateHandle
    };
    CompositionView::ViewStateHandle exposure_view_state_handle {
      CompositionView::kInvalidViewStateHandle
    };
    observer_ptr<const CompositionView> composition_view;
    CompositionView::ViewFeatureProfile feature_profile {
      CompositionView::ViewFeatureProfile::kDefault,
    };
    CompositionView::ViewFeatureMask feature_mask {};
    std::optional<ShadingMode> shading_mode_override;
    observer_ptr<const oxygen::ResolvedView> resolved_view;
    observer_ptr<const struct PreparedSceneFrame> prepared_frame;
    mutable DepthPrePassMode depth_prepass_mode {
      DepthPrePassMode::kOpaqueAndMasked,
    };
    mutable DepthPrePassCompleteness depth_prepass_completeness {
      DepthPrePassCompleteness::kIncomplete,
    };
    ScreenHzbRequest screen_hzb_request {};
    bool scene_depth_product_valid { false };
    observer_ptr<const graphics::Texture> screen_hzb_closest_texture;
    observer_ptr<const graphics::Texture> screen_hzb_furthest_texture;
    observer_ptr<const graphics::Texture> screen_hzb_previous_furthest_texture;
    ShaderVisibleIndex screen_hzb_frame_slot { kInvalidShaderVisibleIndex };
    ShaderVisibleIndex screen_hzb_previous_furthest_srv {
      kInvalidShaderVisibleIndex
    };
    std::uint32_t screen_hzb_width { 0U };
    std::uint32_t screen_hzb_height { 0U };
    std::uint32_t screen_hzb_mip_count { 0U };
    bool screen_hzb_available { false };
    bool screen_hzb_has_previous { false };
    //! The ViewFrameBindings record the current b1 record routes to. Passes
    //! that do not bind b1 carry it in their inputs record to reach the same
    //! view values.
    ShaderVisibleIndex view_frame_bindings_slot { kInvalidShaderVisibleIndex };
    //! The view's `DebugFrameBindings` record while GPU debug primitives are
    //! enabled. Passes that do not bind b1 carry it to their producers.
    ShaderVisibleIndex gpu_debug_bindings_slot { kInvalidShaderVisibleIndex };
    //! This view's per-draw visibility from occlusion culling, for list
    //! builds.
    DrawVisibilityProducts draw_visibility {};
    bool is_reflection_capture { false };
    bool with_atmosphere { false };
    bool with_height_fog { false };
    bool with_local_fog { false };

    std::optional<scene::ExposureSettings> exposure_override;

    auto Reset() noexcept -> void { *this = ViewSpecific {}; }

    [[nodiscard]] auto HasPlannedDepthPrePass() const noexcept -> bool
    {
      return depth_prepass_mode != DepthPrePassMode::kDisabled;
    }

    [[nodiscard]] auto IsEarlyDepthComplete() const noexcept -> bool
    {
      return depth_prepass_completeness == DepthPrePassCompleteness::kComplete;
    }

    [[nodiscard]] auto HasValidSceneDepthProduct() const noexcept -> bool
    {
      return scene_depth_product_valid;
    }

    [[nodiscard]] auto WantsScreenHzb() const noexcept -> bool
    {
      return screen_hzb_request.WantsCurrentHzb();
    }

    [[nodiscard]] auto CanBuildScreenHzb() const noexcept -> bool
    {
      return screen_hzb_request.WantsCurrentHzb() && scene_depth_product_valid;
    }
  };

  ViewSpecific current_view {};
  std::vector<ViewExecutionEntry> frame_views;
  std::size_t active_view_index { std::numeric_limits<std::size_t>::max() };
  frame::Slot frame_slot { frame::kInvalidSlot };
  frame::SequenceNumber frame_sequence { 0 };
  std::unordered_map<oxygen::ViewId, observer_ptr<graphics::Framebuffer>>
    view_outputs;
  float delta_time { time::SimulationClock::kMinDeltaTimeSeconds };
  //! What is drawn. Nobody who draws may change it: all of them have to see the
  //! same scene, whatever the order in which they come.
  observer_ptr<const oxygen::scene::Scene> scene { nullptr };

  [[nodiscard]] auto GetScene() const noexcept
    -> observer_ptr<const oxygen::scene::Scene>
  {
    return scene;
  }

  [[nodiscard]] auto GetCurrentCompositionView() const noexcept
    -> const CompositionView*
  {
    return current_view.composition_view.get();
  }

  [[nodiscard]] auto GetActiveViewEntry() const noexcept
    -> const ViewExecutionEntry*
  {
    return active_view_index < frame_views.size()
      ? &frame_views.at(active_view_index)
      : nullptr;
  }

  auto GetRenderer() const -> auto& { return *renderer_; }
  auto GetGraphics() const -> auto& { return *graphics_; }

  template <typename PassT> auto GetPass() const -> PassT*
  {
    constexpr std::size_t idx = PassIndexOf<PassT, KnownPassTypes>::value;
    static_assert(idx < kNumPassTypes, "Pass type not in KnownPassTypes");
    return static_cast<PassT*>(known_passes_.at(idx).get());
  }

  template <typename PassT> auto RegisterPass(PassT* pass) const -> void
  {
    constexpr std::size_t idx = PassIndexOf<PassT, KnownPassTypes>::value;
    static_assert(idx < kNumPassTypes, "Pass type not in KnownPassTypes");
    known_passes_.at(idx).reset(pass);
  }

  auto ClearRegisteredPasses() const -> void
  {
    for (auto& pass : known_passes_) {
      pass.reset(nullptr);
    }
  }

  auto Reset() -> void
  {
    ClearRegisteredPasses();
    renderer_.reset(nullptr);
    graphics_.reset(nullptr);
    view_constants = {};
    material_constants.reset();
    shader_debug_mode = ShaderDebugMode::kDisabled;
    render_mode = RenderMode::kSolid;
    wireframe_color = graphics::Color { 1.0F, 1.0F, 1.0F, 1.0F };
    pass_target.reset(nullptr);
    current_view.Reset();
    frame_views.clear();
    std::exchange(active_view_index, std::numeric_limits<std::size_t>::max());
    per_view_scope_active_ = false;
    view_outputs.clear();
    scene.reset(nullptr);
    frame_slot = frame::kInvalidSlot;
    frame_sequence = frame::SequenceNumber {};
    delta_time = time::SimulationClock::kMinDeltaTimeSeconds;
    pass_enable_flags.clear();
  }

  // NOLINTEND(cppcoreguidelines-non-private-member-variables-in-classes)
private:
  friend class Renderer;
  friend class SceneRenderer;
  friend class internal::PerViewScope;

  auto SetRenderer(Renderer* renderer, oxygen::Graphics* graphics) const -> void
  {
    renderer_.reset(renderer);
    graphics_.reset(graphics);
  }

  mutable observer_ptr<Renderer> renderer_;
  mutable observer_ptr<oxygen::Graphics> graphics_;
  mutable std::array<observer_ptr<RenderPass>, kNumPassTypes> known_passes_ {};
  bool per_view_scope_active_ { false };
};

} // namespace oxygen::vortex
