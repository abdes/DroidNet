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

  //! Local lights, at their `LocalLightIndex`.
  using LightMask = std::vector<bool>;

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
    auto touched = std::vector<LocalLightIndex> {};
    for (const auto& [one, other, shape] :
      std::views::zip(left, right, shapes)) {
      if (one == other) {
        continue;
      }
      if (const auto caster = CasterOf(shape)) {
        reach.FindTouched(caster->sphere, touched);
        for (const auto light : touched) {
          found.at(light.get()) = true;
        }
      }
    }
  }

  auto CanBeRead(const std::shared_ptr<ShadowMapOwner>& drawn) -> bool
  {
    return drawn != nullptr && CanReadVersion(*drawn->version);
  }

  //! The sides of a map of the light that have to be drawn before it is right.
  auto OutdatedSides(const LocalShadowMap& map, const LocalLight& light)
    -> ShadowSides
  {
    const auto all = AllSides(UsesCubeLocalShadow(light));
    return CanBeRead(map.drawn) ? map.outdated & all : all;
  }

  //! Nothing in it is right any more.
  auto MarkAllSides(LocalShadowMap& map) -> void
  {
    map.depth.reset();
    map.outdated.set();
    map.crossed.reset();
    map.still.outdated.set();
  }

  auto Mark(const ShadowChange& change, LocalShadowMap& map) -> void
  {
    if (change.everything) {
      MarkAllSides(map);
      return;
    }
    map.outdated |= change.by_still_casters | change.by_moving_casters;
    map.crossed |= change.by_moving_casters;
    map.still.outdated |= change.by_still_casters;
  }

  //! How often `from` would have to double or halve to be `to`.
  auto ResolutionSteps(const std::uint32_t from, const std::uint32_t to)
    -> std::uint32_t
  {
    const auto [low, high] = std::minmax(from, to);
    return static_cast<std::uint32_t>(
      std::bit_width(high) - std::bit_width(low));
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
        const auto sides = AllSides(
          UsesCubeLocalShadow(choice_.shadowed->lights.at(light.get())))
                             .count();
        if (sides <= sides_left) {
          sides_left -= static_cast<std::uint32_t>(sides);
          TakeOwn(*view, light, resolution);
        }
      }
    }

  private:
    //! A view that reads a map of another resolution, or with shapes at other
    //! LODs, for now.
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
        = (std::min)(ResolveLocalShadowCeiling(
                       light.shadow_resolution_hint, choice_.settings.tier),
          choice_.settings.max_resolution);
      const auto last = shadow.map != nullptr ? shadow.map->resolution : 0U;
      const auto [resolution, strength]
        = EvaluateLocalShadowQuality(light, view.camera.get(), ceiling, last);
      if (resolution == 0U) {
        shadow = { .coverage = kShadowCoverageQualityOmitted };
        return;
      }
      shadow.coverage = kShadowCoverageComplete;
      shadow.strength = strength;
      const auto outdated = shadow.map != nullptr
        ? OutdatedSides(*shadow.map, light)
        : ShadowSides {};
      const auto is_drawn_for = outdated.any()
        ? FindSharer(*view.kept, index)
        : observer_ptr<const ViewLocalShadows> {};
      // A shape that the two show at different LODs came near the light.
      if (shadow.suits && is_drawn_for != nullptr
        && ShowOtherLods(*view.kept, *is_drawn_for, index)) {
        shadow.suits = false;
      }
      const auto fits = shadow.suits && last == resolution;
      const auto shares
        = (!fits || outdated.any()) && Share(*view.kept, index, resolution);
      if (shares) {
        return;
      }
      if (fits) {
        shadow.waiting_since.reset();
        return;
      }
      // Each shadow is at its place in the map that the view reads now. It is
      // only finer or coarser than it should be. A lower limit counts at once.
      const auto keeps_a_side = shadow.map != nullptr
        && outdated != AllSides(UsesCubeLocalShadow(light));
      const auto is_drawn_at_other_lods
        = !shadow.suits && is_drawn_for != nullptr;
      const auto can_wait
        = keeps_a_side && last <= ceiling && !is_drawn_at_other_lods;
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

    //! Another view that reads the same map, and that it suits.
    [[nodiscard]] auto FindSharer(const ViewLocalShadows& view,
      const LocalLightIndex light) const -> observer_ptr<const ViewLocalShadows>
    {
      const auto& map = view.lights.at(light.get()).map;
      const auto found = std::ranges::find_if(
        choice_.all_views, [&](const auto& other) -> bool {
          return other.get() != &view && light.get() < other->lights.size()
            && other->lights.at(light.get()).map == map
            && other->lights.at(light.get()).suits;
        });
      return found != choice_.all_views.end()
        ? *found
        : observer_ptr<const ViewLocalShadows> {};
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
        && FindSharer(view, light) == nullptr;
      if (is_free) {
        MarkAllSides(*map);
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

  //! Brings one map up to date, with its still map where that saves work.
  class MapDrawing {
  public:
    //! \param outdated The sides that are not right in what was drawn last.
    MapDrawing(const LocalLight& light, LocalShadowMap& map,
      const ShadowSides outdated, ConventionalShadowTargetAllocator& allocator)
      : map_(&map)
      , place_(allocator.AcquireLocalMap(DepthOf(light, map), map.drawn))
      // A map at another place has nothing of the last one in it.
      , work_ {
        .map = place_.Version(),
        .outdated
        = place_.IsInPlace() ? outdated : AllSides(UsesCubeLocalShadow(light)),
      }
    {
    }

    //! Takes the sides from the still map that are right in it, or that are
    //! worth to be drawn there first.
    auto UseStillMap(ConventionalShadowTargetAllocator& allocator) -> void
    {
      const auto& still = map_->still;
      auto ready = CanBeRead(still.drawn) ? ~still.outdated : ShadowSides {};
      auto copied = work_.outdated & (ready | map_->crossed);
      if ((copied & ~ready).any()) {
        auto place
          = allocator.TryAcquireStillMap(work_.map->depth, still.drawn);
        if (!place) {
          copied &= ready;
        } else {
          if (!place->IsInPlace()) {
            ready.reset();
          }
          still_place_.emplace(std::move(*place));
        }
      }
      if (copied.any()) {
        work_.copied = copied;
        work_.still_outdated = copied & ~ready;
        work_.still_map
          = still_place_ ? still_place_->Version() : still.drawn->version;
      }
    }

    [[nodiscard]] auto Work() const -> const ShadowMapWork& { return work_; }

    //! It was submitted.
    auto Commit() -> void
    {
      map_->drawn = place_.Commit();
      map_->outdated.reset();
      map_->crossed.reset();
      if (still_place_) {
        if (!still_place_->IsInPlace()) {
          map_->still.outdated.set();
        }
        map_->still.drawn = still_place_->Commit();
        map_->still.outdated &= ~work_.still_outdated;
      }
    }

  private:
    static auto DepthOf(const LocalLight& light, LocalShadowMap& map)
      -> const LocalShadowDepth&
    {
      return map.depth
        ? *map.depth
        : map.depth.emplace(DescribeShadowDepth(light, map.resolution));
    }

    observer_ptr<LocalShadowMap> map_;
    ConventionalShadowTargetAllocator::LocalAcquisition place_;
    ShadowMapWork work_;
    //! Only when something is drawn into the still map.
    std::optional<ConventionalShadowTargetAllocator::LocalAcquisition>
      still_place_;
  };

} // namespace

auto UpdateShadowedLocalLights(
  const LocalLights& lights, ShadowedLocalLights& kept) -> ShadowChanges
{
  auto changes = ShadowChanges(lights.rows.size());
  if (lights.revision != LocalLightsRevision {}
    && std::exchange(kept.seen, lights.revision) == lights.revision) {
    return changes;
  }
  kept.lights.resize(lights.rows.size());
  kept.changes.resize(lights.rows.size());
  for (auto i = std::size_t { 0U }; i < lights.rows.size(); ++i) {
    const auto& now = lights.rows[i];
    auto& last = kept.lights.at(i);
    changes.at(i).everything = !HasSameShadowDepth(last, now);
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
  return changes;
}

auto FindTouchedShadows(
  const std::optional<std::span<const ChangedShape>> changed,
  const ShadowedLocalLights& shadowed, ShadowChanges& changes) -> void
{
  if (!changed) {
    std::ranges::fill(changes, ShadowChange { .everything = true });
    return;
  }
  // As when a ship sails with all its lights.
  const auto is_known = [&](const LocalLightIndex light) -> bool {
    return changes.at(light.get()).everything;
  };
  if (std::ranges::all_of(shadowed.casting, is_known)) {
    return;
  }

  auto touched = std::vector<LocalLightIndex> {};
  const auto touch = [&](const ShadowCaster& caster) -> void {
    shadowed.reach.FindTouched(caster.sphere, touched);
    for (const auto light : touched) {
      auto& change = changes.at(light.get());
      if (!change.everything) {
        (caster.has_moved ? change.by_moving_casters : change.by_still_casters)
          |= FindTouchedSides(shadowed.lights.at(light.get()), caster.sphere);
      }
    }
  };
  for (const auto& shape : *changed) {
    if (shape.caster_before) {
      touch(*shape.caster_before);
    }
    if (shape.caster_now && shape.caster_now != shape.caster_before) {
      touch(*shape.caster_now);
    }
  }
}

auto MarkOutdatedLocalShadows(const ShadowChanges& changes,
  const ShadowedLocalLights& shadowed, ViewLocalShadows& view) -> void
{
  view.lights.resize(changes.size());
  auto casts = LightMask(changes.size());
  for (const auto light : shadowed.casting) {
    casts.at(light.get()) = true;
  }
  for (const auto& [shadow, change, has_shadow] :
    std::views::zip(view.lights, changes, casts)) {
    if (!has_shadow) {
      shadow = {};
    } else if (shadow.map != nullptr) {
      Mark(change, *shadow.map);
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
  ConventionalShadowTargetAllocator& allocator, ShadowSidesPass& sides_pass,
  const bool has_still_maps) -> DrawnLocalShadows
{
  auto drawing = std::vector<MapDrawing> {};
  drawing.reserve(shadowed.casting.size());
  auto work = std::vector<ShadowMapWork> {};
  work.reserve(shadowed.casting.size());
  auto drawn = DrawnLocalShadows {};
  for (const auto index : shadowed.casting) {
    const auto& shadow = view.lights.at(index.get());
    const auto& light = shadowed.lights.at(index.get());
    if (shadow.coverage != kShadowCoverageComplete) {
      continue;
    }
    const auto outdated = OutdatedSides(*shadow.map, light);
    if (outdated.none()) {
      continue;
    }
    drawing.emplace_back(light, *shadow.map, outdated, allocator);
    if (has_still_maps) {
      drawing.back().UseStillMap(allocator);
    }
    work.push_back(drawing.back().Work());
    ++(UsesCubeLocalShadow(light) ? drawn.point_maps : drawn.spot_maps);
    const auto count = [](const ShadowSides sides) -> std::uint32_t {
      return static_cast<std::uint32_t>(sides.count());
    };
    drawn.side_count += count(work.back().outdated);
    drawn.copied_side_count += count(work.back().copied);
    drawn.still_side_count += count(work.back().still_outdated);
  }
  if (drawing.empty()) {
    return drawn;
  }
  const auto result = sides_pass.Record(input, work);
  if (!result) {
    throw std::runtime_error(
      "The shadow maps of local lights were not submitted");
  }
  for (auto& map : drawing) {
    map.Commit();
  }
  drawn.caster_count = result->caster_count;
  return drawn;
}

} // namespace oxygen::vortex::shadows::internal
