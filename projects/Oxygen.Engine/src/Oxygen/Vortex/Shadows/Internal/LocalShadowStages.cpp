//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Vortex/ScenePrep/ShapeRows.h>
#include <Oxygen/Vortex/Shadows/Internal/ConventionalShadowTargetAllocator.h>
#include <Oxygen/Vortex/Shadows/Internal/LightReach.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowMaps.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowProjection.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowQuality.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowStages.h>
#include <Oxygen/Vortex/Shadows/Internal/ShadowEligibility.h>
#include <Oxygen/Vortex/Shadows/Internal/SharedShadowMap.h>
#include <Oxygen/Vortex/Shadows/Passes/ShadowSidesPass.h>
#include <Oxygen/Vortex/Shadows/Types/FrameShadowInputs.h>
#include <Oxygen/Vortex/Shadows/Types/Generated.ShadowContracts.h>
#include <Oxygen/Vortex/Types/ChangedShapes.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/Types/LocalLight.h>

namespace oxygen::vortex::shadows::internal {

namespace {

  //! Adds the lights near a shape that is at another LOD in the two lists.
  /*!
   Shapes that only one of them has are not looked at. They are new for the
   other one, and so among the shapes that changed.
  */
  auto FindOtherLods(const std::span<const std::uint8_t> left,
    const std::span<const std::uint8_t> right,
    const std::span<const sceneprep::ShapeOnCpu> shapes,
    const LightReach& reach, LightMask& found) -> void
  {
    for (const auto& [one, other, shape] :
      std::views::zip(left, right, shapes)) {
      if (one == other) {
        continue;
      }
      if (const auto caster = CasterSphere(shape)) {
        reach.FindTouched(*caster, found);
      }
    }
  }

  auto SideCount(const LocalLight& light) -> std::uint32_t
  {
    return UsesCubeLocalShadow(light) ? kCubeLocalShadowFaceCount : 1U;
  }

  //! How often `from` would have to double or halve to be `to`.
  auto ResolutionSteps(const std::uint32_t from, const std::uint32_t to)
    -> std::uint32_t
  {
    const auto [low, high] = std::minmax(from, to);
    return static_cast<std::uint32_t>(
      std::bit_width(high) - std::bit_width(low));
  }

  auto IsReadable(const LocalShadowMap& map) -> bool
  {
    return !map.is_outdated && map.drawn != nullptr
      && CanReadVersion(*map.drawn->version);
  }

  class MapChooser {
  public:
    explicit MapChooser(const MapChoice& choice)
      : choice_(choice)
    {
    }

    auto Choose(const ChoosingView& view) -> void
    {
      for (const auto light : choice_.shadowed->casting) {
        Choose(view, light);
      }
    }

    //! Gives those who wait the resolution that fits them, as long as there are
    //! sides left.
    auto Refine(std::uint32_t& sides_left) -> void
    {
      // The most wrong resolution first, then the one that waits longest.
      std::ranges::stable_sort(
        waiting_, [](const Waiting& left, const Waiting& right) -> bool {
          return left.steps != right.steps ? left.steps > right.steps
                                           : left.since < right.since;
        });
      for (const auto& [view, light, resolution, steps, since] : waiting_) {
        if (Share(*view, light, resolution)) {
          continue;
        }
        const auto sides = SideCount(choice_.shadowed->lights.at(light.get()));
        if (sides <= sides_left) {
          sides_left -= sides;
          TakeOwn(*view, light, resolution);
        }
      }
    }

  private:
    //! A view that reads a right map of another resolution for now.
    struct Waiting {
      observer_ptr<ViewLocalShadows> view;
      LocalLightIndex light {};
      std::uint32_t resolution { 0U };
      std::uint32_t steps { 0U };
      frame::SequenceNumber since;
    };

    //! The lights near which two views show a shape at different LODs.
    struct Difference {
      observer_ptr<const ViewLocalShadows> left;
      observer_ptr<const ViewLocalShadows> right;
      LightMask lights;
    };

    auto Choose(const ChoosingView& view, const LocalLightIndex index) -> void
    {
      const auto& light = choice_.shadowed->lights.at(index.get());
      auto& shadow = view.kept->lights.at(index.get());
      if (!HasLocalShadowInfluence(light, view.camera.get())) {
        shadow.coverage = kShadowCoverageNoInfluence;
        return;
      }
      const auto ceiling
        = ResolveLocalShadowCeiling(light.shadow_resolution_hint, choice_.tier);
      const auto last = shadow.map != nullptr ? shadow.map->resolution : 0U;
      const auto [resolution, strength]
        = EvaluateLocalShadowQuality(light, view.camera.get(), ceiling, last);
      if (resolution == 0U) {
        shadow = { .coverage = kShadowCoverageQualityOmitted };
        return;
      }
      shadow.coverage = kShadowCoverageComplete;
      shadow.strength = strength;
      if (shadow.suits && last == resolution) {
        shadow.waiting_since.reset();
        return;
      }
      if (Share(*view.kept, index, resolution)) {
        return;
      }
      // The map that the view reads now is right, only finer or coarser than it
      // should be. A lower limit counts at once.
      const auto can_wait
        = shadow.suits && last <= ceiling && IsReadable(*shadow.map);
      if (!can_wait) {
        TakeOwn(*view.kept, index, resolution);
        return;
      }
      shadow.waiting_since = shadow.waiting_since.value_or(choice_.frame);
      waiting_.push_back({
        .view = view.kept,
        .light = index,
        .resolution = resolution,
        .steps = ResolutionSteps(last, resolution),
        .since = *shadow.waiting_since,
      });
    }

    //! Takes the map of another view that shows the same, if there is one.
    auto Share(ViewLocalShadows& view, const LocalLightIndex light,
      const std::uint32_t resolution) -> bool
    {
      for (const auto& other : choice_.all_views) {
        if (other.get() == &view || light.get() >= other->lights.size()) {
          continue;
        }
        const auto& shadow = other->lights.at(light.get());
        if (shadow.map != nullptr && shadow.suits
          && shadow.map->resolution == resolution
          && !ShowOtherLods(view, *other, light)) {
          Take(view, light, shadow.map);
          return true;
        }
      }
      return false;
    }

    //! Has a map drawn for the view: the one that it has, when nobody else can
    //! use that one as it is.
    auto TakeOwn(ViewLocalShadows& view, const LocalLightIndex light,
      const std::uint32_t resolution) -> void
    {
      auto map = view.lights.at(light.get()).map;
      const auto is_free = map != nullptr && map->resolution == resolution
        && std::ranges::none_of(
          choice_.all_views, [&](const auto& other) -> bool {
            return other.get() != &view && light.get() < other->lights.size()
              && other->lights.at(light.get()).map == map
              && other->lights.at(light.get()).suits;
          });
      if (is_free) {
        map->is_outdated = true;
      } else {
        map = std::make_shared<LocalShadowMap>(
          LocalShadowMap { .resolution = resolution });
      }
      Take(view, light, std::move(map));
    }

    static auto Take(ViewLocalShadows& view, const LocalLightIndex light,
      std::shared_ptr<LocalShadowMap> map) -> void
    {
      auto& shadow = view.lights.at(light.get());
      shadow.map = std::move(map);
      shadow.suits = true;
      shadow.waiting_since.reset();
    }

    //! Whether two views show a shape near the light at different LODs.
    /*!
     It is worked out for all lights at once, the first time that somebody asks
     about the two.
    */
    auto ShowOtherLods(const ViewLocalShadows& view,
      const ViewLocalShadows& other, const LocalLightIndex light) -> bool
    {
      const auto known = std::ranges::find_if(
        differences_, [&](const Difference& difference) -> bool {
          const auto* const left = difference.left.get();
          const auto* const right = difference.right.get();
          return (left == &view && right == &other)
            || (left == &other && right == &view);
        });
      if (known != differences_.end()) {
        return known->lights.at(light.get());
      }
      auto lights = LightMask(choice_.shadowed->lights.size());
      FindOtherLods(
        view.lods, other.lods, choice_.shapes, choice_.shadowed->reach, lights);
      const bool is_other = lights.at(light.get());
      differences_.push_back({
        .left = observer_ptr { &view },
        .right = observer_ptr { &other },
        .lights = std::move(lights),
      });
      return is_other;
    }

    MapChoice choice_;
    std::vector<Waiting> waiting_;
    std::vector<Difference> differences_;
  };

} // namespace

auto UpdateShadowedLocalLights(
  const LocalLights& lights, ShadowedLocalLights& kept) -> LightMask
{
  auto have_other_depths = LightMask(lights.rows.size());
  if (lights.revision != LocalLightsRevision {}
    && std::exchange(kept.seen, lights.revision) == lights.revision) {
    return have_other_depths;
  }
  kept.lights.resize(lights.rows.size());
  kept.changes.resize(lights.rows.size());
  for (auto i = std::size_t { 0U }; i < lights.rows.size(); ++i) {
    const auto& now = lights.rows[i];
    auto& last = kept.lights.at(i);
    have_other_depths.at(i) = !HasSameShadowDepth(last, now);
    kept.changes.at(i) += HasSameShadow(last, now) ? 0U : 1U;
    last = now;
  }

  kept.casting.clear();
  auto spheres = std::vector<LightSphere> {};
  for (const auto index : lights.active) {
    const auto& light = lights.At(index);
    if (HasLocalShadowInfluence(light)) {
      kept.casting.push_back(index);
      spheres.push_back({
        .light = index,
        .position = light.position,
        .range = light.range,
      });
    }
  }
  kept.reach.Rebuild(spheres);
  return have_other_depths;
}

auto FindTouchedLights(
  const std::optional<std::span<const ChangedShape>> changed,
  const LightReach& reach, LightMask& touched) -> void
{
  if (!changed) {
    touched.assign(touched.size(), true);
    return;
  }
  for (const auto& shape : *changed) {
    if (shape.caster_before) {
      reach.FindTouched(*shape.caster_before, touched);
    }
    if (shape.caster_now && shape.caster_now != shape.caster_before) {
      reach.FindTouched(*shape.caster_now, touched);
    }
  }
}

auto MarkOutdatedLocalShadows(const LightMask& touched,
  const ShadowedLocalLights& shadowed, ViewLocalShadows& view) -> void
{
  view.lights.resize(touched.size());
  auto casts = LightMask(touched.size());
  for (const auto light : shadowed.casting) {
    casts.at(light.get()) = true;
  }
  for (auto i = std::size_t { 0U }; i < touched.size(); ++i) {
    auto& shadow = view.lights.at(i);
    if (!casts.at(i)) {
      shadow = {};
    } else if (touched.at(i)) {
      shadow.suits = false;
    }
  }
}

auto FollowLods(const std::span<const std::uint8_t> lods,
  const std::span<const sceneprep::ShapeOnCpu> shapes, const LightReach& reach,
  ViewLocalShadows& view) -> void
{
  if (std::ranges::equal(view.lods, lods)) {
    return;
  }
  auto touched = LightMask(view.lights.size());
  FindOtherLods(view.lods, lods, shapes, reach, touched);
  for (const auto& [shadow, is_touched] :
    std::views::zip(view.lights, touched)) {
    shadow.suits = shadow.suits && !is_touched;
  }
  view.lods.assign_range(lods);
}

auto ChooseMaps(const MapChoice& choice,
  const std::span<const ChoosingView> views, std::uint32_t& sides_left) -> void
{
  auto chooser = MapChooser { choice };
  for (const auto& view : views) {
    chooser.Choose(view);
  }
  chooser.Refine(sides_left);
}

auto DrawOutdatedMaps(const PreparedViewShadowInput& input,
  const ShadowedLocalLights& shadowed, ViewLocalShadows& view,
  ConventionalShadowTargetAllocator& allocator, ShadowSidesPass& sides_pass)
  -> DrawnLocalShadows
{
  struct Drawing {
    observer_ptr<LocalShadowMap> map;
    ConventionalShadowTargetAllocator::LocalAcquisition place;
  };
  auto drawing = std::vector<Drawing> {};
  auto versions = std::vector<std::shared_ptr<ShadowMapVersion>> {};
  auto drawn = DrawnLocalShadows {};
  for (const auto index : shadowed.casting) {
    const auto& shadow = view.lights.at(index.get());
    if (shadow.coverage != kShadowCoverageComplete || IsReadable(*shadow.map)) {
      continue;
    }
    const auto& light = shadowed.lights.at(index.get());
    drawing.push_back({
      .map = observer_ptr { shadow.map.get() },
      .place = allocator.AcquireLocalMap(
        DescribeShadowDepth(light, shadow.map->resolution), shadow.map->drawn),
    });
    versions.push_back(drawing.back().place.Version());
    ++(UsesCubeLocalShadow(light) ? drawn.point_maps : drawn.spot_maps);
  }
  if (drawing.empty()) {
    return drawn;
  }
  const auto result = sides_pass.Record(input, versions);
  if (!result) {
    throw std::runtime_error(
      "The shadow maps of local lights were not submitted");
  }
  for (auto& [map, place] : drawing) {
    map->drawn = place.Commit();
    map->is_outdated = false;
  }
  drawn.caster_count = result->caster_count;
  drawn.side_count = result->side_count;
  return drawn;
}

} // namespace oxygen::vortex::shadows::internal
