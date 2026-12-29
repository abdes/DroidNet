//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <memory>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/EditorInterface/Api.h>
#include <Oxygen/EditorInterface/EngineContext.h>
#include <Oxygen/Engine/AsyncEngine.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Graphics/Common/Surface.h>
#include <Oxygen/Graphics/Common/Types/QueueRole.h>
#include <Oxygen/Graphics/Direct3D12/Detail/CompositionSurface.h>

namespace oxygen::engine::interop {

auto CreateCompositionSurface(const std::shared_ptr<EngineContext>& ctx,
  void** swap_chain_out) -> std::shared_ptr<graphics::Surface>
{
  const auto engine = ctx ? ctx->AccessEngine() : nullptr;
  const auto gfx = engine ? engine->GetGraphics().lock() : nullptr;
  if (!gfx) {
    return nullptr;
  }
  auto queue = gfx->GetCommandQueue(graphics::QueueRole::kGraphics);
  if (!queue) {
    return nullptr;
  }

  auto surface = gfx->CreateSurfaceFromNative(nullptr, queue);
  if (surface && swap_chain_out != nullptr) {
    // The engine runs with the Direct3D 12 backend, whose surfaces without a
    // window are composition surfaces.
    const auto composition_surface
      = std::static_pointer_cast<graphics::d3d12::detail::CompositionSurface>(
        surface);
    *swap_chain_out = composition_surface->GetSwapChain();
  }
  return surface;
}

auto RequestCompositionSurfaceResize(
  const std::shared_ptr<graphics::Surface>& surface, const uint32_t width,
  const uint32_t height) -> void
{
  if (!surface) {
    return;
  }

  auto composition_surface
    = std::static_pointer_cast<graphics::d3d12::detail::CompositionSurface>(
      surface);
  if (!composition_surface) {
    LOG_F(2,
      "RequestCompositionSurfaceResize ignored: surface '{}' is not a"
      " CompositionSurface",
      surface->GetName());
    return;
  }

  composition_surface->RequestResize(width, height);
}

} // namespace oxygen::engine::interop
