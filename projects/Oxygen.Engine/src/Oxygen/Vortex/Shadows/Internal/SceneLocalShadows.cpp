//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <ranges>
#include <stdexcept>
#include <utility>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowMaps.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowStages.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowTables.h>
#include <Oxygen/Vortex/Shadows/Internal/SceneLocalShadows.h>
#include <Oxygen/Vortex/Shadows/Types/FrameShadowInputs.h>
#include <Oxygen/Vortex/Shadows/Types/LocalShadowSettings.h>
#include <Oxygen/Vortex/Types/ChangedShapes.h>

namespace oxygen::vortex::shadows::internal {

SceneLocalShadows::SceneLocalShadows(
  const observer_ptr<Graphics> gfx, std::weak_ptr<const scene::Scene> scene)
  : gfx_(gfx)
  , scene_(std::move(scene))
{
}

SceneLocalShadows::~SceneLocalShadows() = default;

//! Views that were not there when the scene was drawn last are let go.
auto SceneLocalShadows::StartFrame(const frame::SequenceNumber frame) -> void
{
  const auto last = std::exchange(frame_, frame);
  if (last != frame) {
    std::erase_if(views_,
      [&](const auto& entry) -> bool { return entry.second.prepared != last; });
  }
}

auto SceneLocalShadows::Prepare(const SceneLocalShadowInputs& inputs,
  const frame::SequenceNumber frame, const LocalShadowSettings& settings,
  std::uint32_t& sides_left) -> void
{
  StartFrame(frame);

  auto changes = UpdateShadowedLocalLights(inputs.lights, shadowed_);
  if (inputs.changed_shapes != nullptr) {
    FindTouchedShadows(
      inputs.changed_shapes->Since(seen_shapes_), shadowed_, changes);
    seen_shapes_ = inputs.changed_shapes->Count();
  }

  auto choosing = std::vector<ChoosingView> {};
  for (const auto& input : inputs.views) {
    auto& view = views_.try_emplace(input.view_id, gfx_).first->second;
    view.prepared = frame;
    choosing.push_back(
      { .camera = input.camera, .kept = observer_ptr { &view.shadows } });
  }
  auto all_views = std::vector<observer_ptr<const ViewLocalShadows>> {};
  for (auto& [_, view] : views_) {
    MarkOutdatedLocalShadows(changes, shadowed_, view.shadows);
    all_views.emplace_back(&view.shadows);
  }
  for (const auto& [input, view] : std::views::zip(inputs.views, choosing)) {
    FollowLods(input.lods, inputs.shapes, shadowed_.reach, *view.kept);
  }
  ChooseMaps(
    {
      .shadowed = observer_ptr<const ShadowedLocalLights> { &shadowed_ },
      .shapes = inputs.shapes,
      .all_views = all_views,
      .frame = frame,
      .settings = settings,
    },
    choosing, sides_left);
}

auto SceneLocalShadows::Draw(const PreparedViewShadowInput& input,
  const Drawer& drawer) -> DrawnLocalShadows
{
  auto& view = views_.at(input.view_id);
  const auto drawn = DrawOutdatedMaps(input, shadowed_, view.shadows,
    *drawer.allocator, *drawer.sides_pass, drawer.has_still_maps);
  if (drawer.row_write_pass == nullptr
    || !view.tables.Send(
      DescribeLocalShadows(shadowed_, view.shadows, drawer.point_pcf_samples),
      shadowed_, *drawer.row_write_pass)) {
    throw std::runtime_error("The shadow maps of a view cannot be sent");
  }
  return drawn;
}

auto SceneLocalShadows::FindView(const ViewId view) const
  -> observer_ptr<const ViewLocalShadows>
{
  const auto found = views_.find(view);
  return observer_ptr<const ViewLocalShadows> {
    found != views_.end() ? &found->second.shadows : nullptr,
  };
}

auto SceneLocalShadows::FindTables(const ViewId view) const
  -> observer_ptr<const LocalShadowTables>
{
  const auto found = views_.find(view);
  return observer_ptr<const LocalShadowTables> {
    found != views_.end() ? &found->second.tables : nullptr,
  };
}

auto SceneLocalShadows::MapUseCount() const -> std::size_t
{
  auto count = std::size_t { 0U };
  for (const auto& [_, view] : views_) {
    count += static_cast<std::size_t>(std::ranges::count_if(
      view.shadows.lights, [](const ViewLocalShadow& shadow) -> bool {
        return shadow.map != nullptr && shadow.map->drawn != nullptr;
      }));
  }
  return count;
}

auto SceneLocalShadows::MakeRoom(const frame::SequenceNumber frame) -> bool
{
  if (frame_ == frame || MapUseCount() == 0U) {
    return false;
  }
  views_.clear();
  return true;
}

auto SceneLocalShadows::DropStillMaps() -> bool
{
  auto had_any = false;
  for (auto& [_, view] : views_) {
    for (const auto& shadow : view.shadows.lights) {
      if (shadow.map != nullptr && shadow.map->still.drawn != nullptr) {
        shadow.map->still = {};
        had_any = true;
      }
    }
  }
  return had_any;
}

} // namespace oxygen::vortex::shadows::internal
