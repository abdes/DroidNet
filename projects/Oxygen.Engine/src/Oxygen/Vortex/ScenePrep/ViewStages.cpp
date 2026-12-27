//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_access.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/ResolvedView.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Scene/Detail/RenderableComponent.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNodeImpl.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Vortex/Resources/DrawPasses.h>
#include <Oxygen/Vortex/Resources/GeometryResidency.h>
#include <Oxygen/Vortex/Resources/MaterialResidency.h>
#include <Oxygen/Vortex/Resources/ResidentMaterials.h>
#include <Oxygen/Vortex/Resources/ResidentMeshes.h>
#include <Oxygen/Vortex/ScenePrep/ChangedRows.h>
#include <Oxygen/Vortex/ScenePrep/DrawBins.h>
#include <Oxygen/Vortex/ScenePrep/DrawRows.h>
#include <Oxygen/Vortex/ScenePrep/GeometryRef.h>
#include <Oxygen/Vortex/ScenePrep/Handles.h>
#include <Oxygen/Vortex/ScenePrep/LodInputs.h>
#include <Oxygen/Vortex/ScenePrep/MaterialRef.h>
#include <Oxygen/Vortex/ScenePrep/PreparedShapes.h>
#include <Oxygen/Vortex/ScenePrep/ShapeRows.h>
#include <Oxygen/Vortex/ScenePrep/ShownLods.h>
#include <Oxygen/Vortex/ScenePrep/ViewStages.h>
#include <Oxygen/Vortex/Types/DrawIndex.h>
#include <Oxygen/Vortex/Types/DrawRun.h>
#include <Oxygen/Vortex/Types/Generated.DrawContracts.h>
#include <Oxygen/Vortex/Types/MaterialRevision.h>
#include <Oxygen/Vortex/Types/PassMask.h>
#include <Oxygen/Vortex/Types/ShadowCaster.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>

namespace oxygen::vortex::sceneprep {

namespace {

  using scene::detail::RenderableComponent;

  //! The shapes from this one on, as many as the arrays have that go with it.
  auto MeasureDistances(const LodInputs& shapes, const std::size_t first,
    const LodCamera& camera, const std::span<float> squared) -> void
  {
    // Without a picture, every shape is as large as can be.
    const auto per_size = camera.focal_length > 0.0F
      ? 1.0F / (camera.focal_length * camera.focal_length)
      : 0.0F;
    // A copy: the compiler makes no SIMD code when `squared` could overlap it.
    const auto from = camera.position;
    const auto x = std::span { shapes.center_x }.subspan(first);
    const auto y = std::span { shapes.center_y }.subspan(first);
    const auto z = std::span { shapes.center_z }.subspan(first);
    const auto by_size = std::span { shapes.by_size }.subspan(first);
    for (auto i = std::size_t { 0U }; i < squared.size(); ++i) {
      const auto dx = x[i] - from.x;
      const auto dy = y[i] - from.y;
      const auto dz = z[i] - from.z;
      const auto scale = by_size[i] != 0U ? per_size : 1.0F;
      squared[i] = ((dx * dx) + (dy * dy) + (dz * dz)) * scale;
    }
  }

  //! What a border decides about some shapes, from the first one of them on.
  struct Border {
    std::uint32_t lod { 0U }; //!< The one in front of it.
    std::span<const float> coarser_beyond;
    std::span<const float> finer_within;
  };

  //! Counts a border for all shapes that are beyond it.
  /*!
   A shape that is at a coarser LOD now has to come nearer to go back. To choose
   one of the two distances would be simpler, but the compiler makes SIMD code
   only when both are compared.
  */
  auto CountBorder(const Border& border, const std::span<const float> squared,
    const std::span<const std::uint32_t> last,
    const std::span<std::uint32_t> chosen) -> void
  {
    const auto [lod, coarser_beyond, finer_within] = border;
    for (auto i = std::size_t { 0U }; i < chosen.size(); ++i) {
      const auto goes_beyond = squared[i] >= coarser_beyond[i] ? 1U : 0U;
      const auto was_beyond = lod < last[i] ? 1U : 0U;
      const auto stays_beyond = squared[i] >= finer_within[i] ? 1U : 0U;
      chosen[i] += goes_beyond | (was_beyond & stays_beyond);
    }
  }

  auto AskForMaterial(resources::MaterialResidency& materials,
    const std::shared_ptr<const data::MaterialAsset>& material)
    -> MaterialHandle
  {
    const auto key = material->GetAssetKey();
    return materials.GetOrAllocate(MaterialRef {
      .source_asset_key = key,
      .resolved_asset_key = key,
      .resolved_asset = material,
    });
  }

  //! What all draws of one part of a shape have in common.
  struct PartLook {
    data::SubmeshIndex submesh;
    MaterialHandle material;
    PassMask passes;
    std::uint32_t primitive_flags { 0U };
  };

  auto MakeRow(const ResolvedMesh& mesh, const PartLook& part,
    const data::MeshView& view) -> DrawRow
  {
    const auto index_count
      = static_cast<std::uint32_t>(view.IndexBuffer().Count());
    const auto is_indexed = index_count > 0U;
    const auto box = resources::FindBox(view);
    return {
      .vertex_buffer_index = mesh.on_gpu.vertices,
      .index_buffer_index = mesh.on_gpu.indices,
      .first_index = is_indexed ? view.FirstIndex() : 0U,
      .base_vertex
      = is_indexed ? static_cast<std::int32_t>(view.FirstVertex()) : 0,
      .is_indexed = is_indexed ? 1U : 0U,
      .index_count = index_count,
      .vertex_count = is_indexed ? 0U : view.VertexCount(),
      .material_index = part.material.get(),
      .shape_index = mesh.shape,
      .lod = mesh.lod.get(),
      .submesh_index = part.submesh.get(),
      .passes = part.passes,
      .box_center = box.value_or(resources::DrawBox {}).center,
      .primitive_flags = part.primitive_flags,
      .box_extent = box.value_or(resources::DrawBox {}).extent,
      .always_visible = box.has_value() ? 0U : 1U,
    };
  }

  //! Writes the row of a draw. It is the one that the draw had before, if any,
  //! which is then taken out of `last`.
  auto WriteRow(const DrawPart& part, const DrawRow& row,
    std::vector<PreparedDraw>& last, DrawRows& draws) -> DrawHandle
  {
    const auto known
      = std::ranges::find_if(last, [&](const PreparedDraw& was) -> bool {
          return draws.At(was.row.index).part == part;
        });
    if (known == last.end()) {
      return draws.Add(part, row);
    }
    const auto handle = known->row;
    last.erase(known);
    draws.Write(handle.index, row);
    return handle;
  }

} // namespace

/*!
 One loop for each border, without branches, so that the compiler makes SIMD
 code of them. The borders of a shape never decrease, so those that it is beyond
 are the number of its LOD. The shapes go in blocks, whose numbers stay in the
 cache from loop to loop.
*/
auto ChooseLods(
  const LodInputs& shapes, const LodCamera& camera, ShownLods& lods) -> void
{
  constexpr auto kBlock = std::size_t { 1024U };

  const auto all = lods.StartChoice(shapes.ShapeCount());
  for (auto first = std::size_t { 0U }; first < all.size(); first += kBlock) {
    const auto shown
      = all.subspan(first, (std::min)(kBlock, all.size() - first));
    // The loops need 32 bits for each number.
    auto last_lods = std::array<std::uint32_t, kBlock> {};
    auto chosen_lods = std::array<std::uint32_t, kBlock> {};
    auto distances = std::array<float, kBlock> {};
    const auto last = std::span { last_lods }.first(shown.size());
    const auto chosen = std::span { chosen_lods }.first(shown.size());
    const auto squared = std::span { distances }.first(shown.size());

    std::ranges::copy(shown, last.begin());
    MeasureDistances(shapes, first, camera, squared);
    for (auto k = 0U; k < LodInputs::kBorderCount; ++k) {
      CountBorder(
        {
          .lod = k,
          .coarser_beyond
          = std::span { shapes.coarser_beyond.at(k) }.subspan(first),
          .finer_within
          = std::span { shapes.finer_within.at(k) }.subspan(first),
        },
        squared, last, chosen);
    }
    std::ranges::transform(
      chosen, shown.begin(), [](const std::uint32_t lod) -> std::uint8_t {
        return static_cast<std::uint8_t>(lod);
      });
  }
}

auto MeshResolver(const scene::Scene& scene, const PreparedShapes& prepared,
  const ShapeRows& shapes, resources::GeometryResidency& meshes,
  resources::MaterialResidency& materials, ShownLods& lods)
  -> std::vector<ResolvedMesh>
{
  const auto resolve
    = [&](const ShapeIndex shape) -> std::optional<ResolvedMesh> {
    const auto handle = shapes.At(shape).node;
    const auto node = scene.TryGetNodeImpl(handle);
    if (node == nullptr || !node->HasComponent<RenderableComponent>()) {
      // It went after the update of the scene. The next one tells of it.
      return std::nullopt;
    }
    const auto& look = node->GetComponent<RenderableComponent>();
    const auto& geometry = look.GetGeometry();
    const auto chosen = lods.At(shape);
    if (geometry == nullptr || chosen.get() >= geometry->LodCount()) {
      // The same, for its geometry.
      return std::nullopt;
    }

    const auto mesh_at = [&](const data::LodIndex lod) -> GeometryRef {
      return {
        .asset_key = geometry->GetAssetKey(),
        .lod_index = lod,
        .mesh = geometry->MeshAt(lod),
      };
    };
    auto shown = chosen;
    auto mesh = meshes.GetOrAllocate(mesh_at(chosen));
    if (!meshes.IsReady(mesh_at(chosen))) {
      if (mesh.IsValid()) {
        // Its textures load at the same time as the mesh, not after it.
        for (const auto part :
          SubMeshVisibilityFilter(look, chosen, *geometry->MeshAt(chosen))) {
          AskForMaterial(materials, look.ResolveSubmeshMaterial(chosen, part));
        }
      }
      shown = lods.LastAt(shape);
      if (shown == chosen || shown.get() >= geometry->LodCount()) {
        return std::nullopt;
      }
      if (!prepared.NeedsDraws(shape, shown)) {
        lods.KeepLast(shape);
        return std::nullopt;
      }
      if (!meshes.IsReady(mesh_at(shown))) {
        return std::nullopt;
      }
      lods.KeepLast(shape);
      mesh = meshes.GetOrAllocate(mesh_at(shown));
    }
    return ResolvedMesh {
      .handle = handle,
      .node = node,
      .look = observer_ptr { &look },
      .shape = shape,
      .lod = shown,
      .mesh = observer_ptr<const data::Mesh> { geometry->MeshAt(shown).get() },
      .mesh_handle = mesh,
      .on_gpu = *meshes.Meshes().Find(mesh),
    };
  };

  auto resolved = std::vector<ResolvedMesh> {};
  for (auto i = 0U; i < prepared.IndexCount(); ++i) {
    const auto shape = ShapeIndex { i };
    if (!prepared.NeedsDraws(shape, lods.At(shape))) {
      continue;
    }
    if (const auto mesh = resolve(shape)) {
      resolved.push_back(*mesh);
    }
  }
  return resolved;
}

auto SubMeshVisibilityFilter(const RenderableComponent& look,
  const data::LodIndex lod, const data::Mesh& mesh)
  -> std::vector<data::SubmeshIndex>
{
  const auto count = static_cast<std::uint32_t>(mesh.SubMeshes().size());
  return std::views::iota(0U, count)
    | std::views::transform(
      [](const std::uint32_t index) -> data::SubmeshIndex {
        return data::SubmeshIndex { index };
      })
    | std::views::filter([&](const data::SubmeshIndex submesh) -> bool {
        return look.IsSubmeshVisible(lod, submesh);
      })
    | std::ranges::to<std::vector>();
}

auto EmitPerVisibleSubmesh(const ResolvedMesh& mesh,
  const std::span<const data::SubmeshIndex> parts, const ShapeRows& shapes,
  resources::MaterialResidency& materials, PreparedShapes& prepared,
  DrawRows& draws, DrawBins& bins, ChangedRows<ShapeIndex>& changed) -> void
{
  using enum scene::SceneNodeFlags;

  const auto* const shape = prepared.Find(mesh.handle);
  CHECK_F(shape != nullptr, "the shape has no row yet");
  auto made = PreparedLod {
    .lod = mesh.lod,
    .look = shape->look,
    .mirrored = shape->mirrored,
    .mesh = mesh.mesh_handle,
    .mesh_revision = mesh.on_gpu.revision,
  };
  auto last = std::vector<PreparedDraw> {};
  if (const auto was
    = std::ranges::find(shape->lods, mesh.lod, &PreparedLod::lod);
    was != shape->lods.end()) {
    last = was->draws;
  }

  const auto& flags = mesh.node->GetFlags();
  const auto submeshes = mesh.mesh->SubMeshes();
  for (const auto submesh : parts) {
    const auto asset = mesh.look->ResolveSubmeshMaterial(mesh.lod, submesh);
    const auto material = AskForMaterial(materials, asset);
    if (!material.IsValid()) {
      // Its values are impossible, so shaders have no row to read.
      continue;
    }
    const auto traits = resources::DrawTraits {
      .casts_shadows = flags.GetEffectiveValue(kCastsShadows)
        && mesh.look->SubmeshCastsShadows(mesh.lod, submesh),
      .receives_shadows = flags.GetEffectiveValue(kReceivesShadows),
      .mirrored = shape->mirrored,
      .is_static = flags.GetEffectiveValue(kStatic),
    };
    const auto part = PartLook {
      .submesh = submesh,
      .material = material,
      .passes = resources::PassesOf(asset.get(), traits),
      .primitive_flags = resources::PrimitiveFlagsOf(traits),
    };
    const auto holes = part.passes.IsSet(PassMaskBit::kMasked)
      ? materials.Materials().RevisionOf(material)
      : MaterialRevision {};

    const auto views = submeshes[submesh.get()].MeshViews();
    for (auto i = 0U; i < views.size(); ++i) {
      const auto row = WriteRow(
        {
          .shape = mesh.shape,
          .lod = mesh.lod,
          .submesh = submesh,
          .view = data::MeshViewIndex { i },
        },
        MakeRow(mesh, part, views[i]), last, draws);
      bins.Remove(row.index);
      bins.Add(row.index, BinOf(part.passes));
      made.draws.push_back(
        { .row = row, .material = material, .holes = holes });
    }
  }
  for (const auto& gone : last) {
    bins.Remove(gone.row.index);
    draws.Release(gone.row);
  }

  prepared.Change(mesh.handle, [&](PreparedShape& now) -> void {
    std::erase_if(now.lods,
      [&](const PreparedLod& was) -> bool { return was.lod == mesh.lod; });
    now.lods.push_back(std::move(made));
  });
  changed.push_back({
    .index = mesh.shape,
    .sphere_before = shapes.At(mesh.shape).sphere,
  });
}

ViewDepth::ViewDepth(const ResolvedView& view)
  // The view looks along its negative Z.
  : axis_(-glm::row(view.ViewMatrix(), 2))
  , is_perspective_(!view.IsOrthographic())
{
}

auto ViewDepth::Of(const glm::vec4& sphere) const -> float
{
  const auto depth
    = (std::max)(glm::dot(axis_, glm::vec4 { glm::vec3 { sphere }, 1.0F }),
      0.0F);
  return is_perspective_ ? depth + sphere.w : depth;
}

/*!
 Draws at the same depth, as the parts of one shape, go in an order that does
 not depend on which rows they have.
*/
auto SortTransparent(const DrawBins& bins, const DrawRows& draws,
  const PreparedShapes& prepared, const ShapeRows& shapes,
  const ShownLods& lods, const ViewDepth& depth) -> std::vector<DrawIndex>
{
  struct Candidate {
    float depth { 0.0F };
    std::uint32_t node { 0U };
    data::SubmeshIndex submesh;
    data::MeshViewIndex view;
    DrawIndex draw;
  };

  auto candidates = std::vector<Candidate> {};
  for (const auto draw : bins.Draws(DrawBin::kTransparent)) {
    const auto& part = draws.At(draw).part;
    if (lods.At(part.shape) != part.lod
      || prepared.NeedsDraws(part.shape, part.lod)) {
      continue;
    }
    const auto& shape = shapes.At(part.shape);
    candidates.push_back({
      .depth = depth.Of(shape.sphere),
      .node = shape.node.Index(),
      .submesh = part.submesh,
      .view = part.view,
      .draw = draw,
    });
  }
  std::ranges::sort(
    candidates, [](const Candidate& left, const Candidate& right) -> bool {
      if (left.depth != right.depth) {
        return left.depth > right.depth;
      }
      return std::tie(left.node, left.submesh, left.view)
        < std::tie(right.node, right.submesh, right.view);
    });

  return candidates | std::views::transform(&Candidate::draw)
    | std::ranges::to<std::vector>();
}

auto FindShadowCasters(const PreparedShapes& prepared, const ShapeRows& shapes,
  const DrawRows& draws, const ShownLods& lods) -> std::vector<ShadowCaster>
{
  auto casters = std::vector<ShadowCaster> {};
  casters.reserve(draws.RowCount());
  for (const auto& shape : prepared.ByNodeIndex()) {
    if (!shape.shown) {
      continue;
    }
    const auto* const made = shape.DrawsAt(lods.At(shape.row.index));
    if (made == nullptr) {
      continue; // Its mesh is on its way.
    }
    const auto place = shape.place;
    CHECK_F(place.has_value(), "a shape that is drawn has no place");
    for (const auto& draw : made->draws) {
      const auto& row = draws.At(draw.row.index);
      if (!row.passes.IsSet(PassMaskBit::kShadowCaster)) {
        continue;
      }
      const auto has_holes = row.passes.IsSet(PassMaskBit::kMasked);
      casters.push_back({
        .record = {
          .node = shape.node,
          .place = *place,
          .lod = made->lod,
          .submesh = row.part.submesh,
          .mesh_view = row.part.view,
          .mesh = made->mesh,
          .mesh_revision = made->mesh_revision,
          .state = PipelineStateOf(row.passes),
          .material = has_holes ? draw.material : MaterialHandle {},
          .material_revision = draw.holes,
        },
        .sphere = shapes.At(shape.row.index).sphere,
      });
    }
  }
  return casters;
}

} // namespace oxygen::vortex::sceneprep
