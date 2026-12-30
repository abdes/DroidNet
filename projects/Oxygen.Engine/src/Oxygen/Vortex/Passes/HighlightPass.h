//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <unordered_map>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::graphics {
class CommandRecorder;
class Framebuffer;
class Texture;
} // namespace oxygen::graphics

namespace oxygen::vortex {

struct RenderContext;
class Renderer;
namespace internal {
  struct Highlights;
  template <typename Payload> class PerViewStructuredPublisher;
} // namespace internal
namespace upload {
  class TransientStructuredBuffer;
} // namespace upload

//! Draws outlines and silhouettes over the post-processed output of a view.
/*!
 First, the shapes are drawn into a mask of the view: which style is at a pixel,
 and whether the shape is seen there. Then a fullscreen pass draws a band around
 the outlined ones, and fills the others where they are hidden. The output is
 display-referred, so exposure and grading never see any of it.
*/
class HighlightPass {
public:
  struct Inputs {
    //! The view output that it is composed into.
    observer_ptr<const graphics::Framebuffer> target;
    //! Scene depth and its SRV for the occlusion test; without them every
    //! surface counts as visible.
    observer_ptr<const graphics::Texture> scene_depth;
    ShaderVisibleIndex scene_depth_srv { kInvalidShaderVisibleIndex };
  };

  OXGN_VRTX_API explicit HighlightPass(Renderer& renderer);
  OXGN_VRTX_API ~HighlightPass();

  OXYGEN_MAKE_NON_COPYABLE(HighlightPass)
  OXYGEN_MAKE_NON_MOVABLE(HighlightPass)

  //! Records it for the current view, whose scene the nodes are of.
  /*!
   \return How many draws the mask has; zero when nothing is rendered.
  */
  OXGN_VRTX_API auto Record(RenderContext& ctx,
    graphics::CommandRecorder& recorder, const internal::Highlights& highlights,
    const Inputs& inputs) -> std::uint32_t;

  //! Releases the mask kept for a removed view.
  OXGN_VRTX_API auto RemoveView(ViewId view_id) -> void;

private:
  struct MaskConstants;
  struct CompositeConstants;
  struct ViewMask {
    std::shared_ptr<graphics::Texture> texture;
    std::shared_ptr<graphics::Texture> depth;
    std::shared_ptr<graphics::Framebuffer> framebuffer;
    bool reverse_z { true };
    ShaderVisibleIndex srv { kInvalidShaderVisibleIndex };
  };

  auto EnsureMask(ViewId view_id, std::uint32_t width, std::uint32_t height,
    bool reverse_z) -> ViewMask*;
  auto RetireMask(ViewMask& mask) -> void;
  auto BeginConstantsFrame(const RenderContext& ctx) -> void;

  Renderer& renderer_;
  std::unordered_map<ViewId, ViewMask> masks_;
  std::unique_ptr<internal::PerViewStructuredPublisher<MaskConstants>>
    mask_constants_;
  std::unique_ptr<internal::PerViewStructuredPublisher<CompositeConstants>>
    composite_constants_;
  std::unique_ptr<upload::TransientStructuredBuffer> styles_;
  std::optional<frame::SequenceNumber> constants_frame_;
  bool said_too_many_ { false };
};

} // namespace oxygen::vortex
