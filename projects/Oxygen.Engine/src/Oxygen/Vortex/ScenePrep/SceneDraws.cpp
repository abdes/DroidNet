
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <optional>
#include <ranges>
#include <utility>
#include <vector>

#include <glm/mat3x3.hpp>
#include <glm/matrix.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Scene/Detail/RenderableComponent.h>
#include <Oxygen/Scene/Detail/TransformComponent.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNodeImpl.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/Resources/DrawPasses.h>
#include <Oxygen/Vortex/Resources/GeometryResidency.h>
#include <Oxygen/Vortex/Resources/MaterialResidency.h>
#include <Oxygen/Vortex/Resources/ResidencyStats.h>
#include <Oxygen/Vortex/Resources/ResidentMaterials.h>
#include <Oxygen/Vortex/Resources/ResidentMeshes.h>
#include <Oxygen/Vortex/ScenePrep/ChangedRows.h>
#include <Oxygen/Vortex/ScenePrep/DrawBins.h>
#include <Oxygen/Vortex/ScenePrep/DrawRows.h>
#include <Oxygen/Vortex/ScenePrep/GeometryRef.h>
#include <Oxygen/Vortex/ScenePrep/Handles.h>
#include <Oxygen/Vortex/ScenePrep/MaterialRef.h>
#include <Oxygen/Vortex/ScenePrep/PreparedShapes.h>
#include <Oxygen/Vortex/ScenePrep/SceneDraws.h>
#include <Oxygen/Vortex/ScenePrep/SceneStages.h>
#include <Oxygen/Vortex/ScenePrep/ShapeRows.h>
#include <Oxygen/Vortex/ScenePrep/ShownLods.h>
#include <Oxygen/Vortex/Types/DrawIndex.h>
#include <Oxygen/Vortex/Types/DrawRun.h>
#include <Oxygen/Vortex/Types/Generated.DrawContracts.h>
#include <Oxygen/Vortex/Types/PassMask.h>
#include <Oxygen/Vortex/Types/ShadowCaster.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>

namespace oxygen::vortex::sceneprep {

namespace {

  using scene::detail::RenderableComponent;
  using scene::detail::TransformComponent;

  auto IsMirrored(const scene::SceneNodeImpl& node) -> bool
  {
    const auto& world
      = node.GetComponent<TransformComponent>().GetWorldMatrix();
    return glm::determinant(glm::mat3 { world }) < 0.0F;
  }

  auto LodBit(const data::LodIndex lod) -> std::uint8_t
  {
    return static_cast<std::uint8_t>(1U << lod.get());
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

  //! The parts of a mesh that are not hidden.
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

} // namespace

struct SceneDraws::MakeInput {
  ShapeIndex shape;
  data::LodIndex lod;
  observer_ptr<const scene::SceneNodeImpl> node;
  observer_ptr<const RenderableComponent> look;
  observer_ptr<const data::Mesh> mesh;
  observer_ptr<const resources::ResidentMesh> resident;
  GeometryHandle handle;
  observer_ptr<resources::MaterialResidency> materials;
};

SceneDraws::SceneDraws(const observer_ptr<Graphics> gfx)
  : rows_(gfx)
  , bins_(gfx)
{
}

SceneDraws::~SceneDraws() = default;

auto SceneDraws::OnFrameStart(const frame::Slot slot) -> void
{
  rows_.OnFrameStart(slot);
}

auto SceneDraws::Update(
  const OutdatedShapes& outdated, const PreparedShapes& prepared) -> void
{
  if (!outdated.gone.empty() || !outdated.different.empty()) {
    Renew();
  }
  for (const auto& gone : outdated.gone) {
    const auto index = std::size_t { gone.row.index.get() };
    for (const auto& made : shapes_.at(index).lods) {
      Release(made);
    }
    shapes_.at(index) = {};
    made_lods_.at(index) = kNothingMissing;
  }

  for (const auto& now : outdated.different) {
    const auto* const known = prepared.Find(now.handle);
    CHECK_F(known != nullptr, "the shape has no row yet");
    const auto index = std::size_t { known->row.index.get() };
    if (index >= shapes_.size()) {
      shapes_.resize(index + 1U);
      made_lods_.resize(index + 1U, kNothingMissing);
    }
    auto& shape = shapes_.at(index);
    const auto mirrored = IsMirrored(*now.node);
    if (shape.look == known->look && shape.mirrored == mirrored) {
      continue;
    }
    shape.look = known->look;
    shape.shown = known->shown;
    shape.mirrored = mirrored;
    if (shape.shown) {
      made_lods_.at(index) = 0U;
      outdated_.push_back(known->row.index);
      continue;
    }
    // The rows stay, for when it is shown again.
    made_lods_.at(index) = kNothingMissing;
    for (const auto& made : shape.lods) {
      for (const auto& draw : made.draws) {
        bins_.Remove(draw.row.index);
      }
    }
  }
}

auto SceneDraws::Renew() -> void
{
  revision_ = DrawsRevision { revision_.get() + 1U };
}

auto SceneDraws::Forget(const ShapeIndex shape, const data::LodIndex lod)
  -> void
{
  Renew();
  made_lods_.at(shape.get())
    &= static_cast<std::uint8_t>(~std::uint32_t { LodBit(lod) });
  outdated_.push_back(shape);
}

//! Compares the draws with the meshes and materials as they are on the GPU now.
auto SceneDraws::FindOutdated(const ShapeRows& shapes,
  const DrawContent& content, ChangedRows<ShapeIndex>& changed) -> void
{
  const auto& meshes = content.meshes->Meshes();
  const auto& materials = content.materials->Materials();
  if (seen_meshes_ == meshes.LatestRevision()
    && seen_materials_ == materials.LatestRevision()) {
    return;
  }
  for (auto i = std::size_t { 0U }; i < shapes_.size(); ++i) {
    auto& shape = shapes_.at(i);
    if (!shape.shown) {
      continue;
    }
    const auto index = ShapeIndex { static_cast<std::uint32_t>(i) };
    auto has_other_holes = false;
    for (auto& made : shape.lods) {
      if (!HasDraws(index, made.lod)) {
        continue;
      }
      const auto mesh = meshes.Find(made.mesh);
      auto is_right = mesh != nullptr && mesh->revision == made.mesh_revision;
      for (auto& draw : made.draws) {
        is_right = is_right && materials.Contains(draw.material);
        const auto revision = materials.RevisionOf(draw.material);
        if (draw.holes != MaterialRevision {} && draw.holes != revision) {
          draw.holes = revision;
          has_other_holes = true;
        }
      }
      if (!is_right) {
        Forget(index, made.lod);
      }
    }
    if (has_other_holes) {
      Renew();
      changed.push_back(
        { .index = index, .sphere_before = shapes.At(index).sphere });
    }
  }
  seen_meshes_ = meshes.LatestRevision();
  seen_materials_ = materials.LatestRevision();
}

auto SceneDraws::MakeMissing(const scene::Scene& scene, const ShapeRows& shapes,
  ShownLods& lods, const DrawContent& content, ChangedRows<ShapeIndex>& changed)
  -> void
{
  FindOutdated(shapes, content, changed);
  for (auto i = std::size_t { 0U }; i < made_lods_.size(); ++i) {
    const auto index = ShapeIndex { static_cast<std::uint32_t>(i) };
    if (HasDraws(index, lods.At(index))) {
      continue;
    }
    const auto input = MeshResolver(index, scene, shapes, lods, content);
    if (!input) {
      continue;
    }
    Make(*input);
    changed.push_back(
      { .index = index, .sphere_before = shapes.At(index).sphere });
  }
}

/*!
 When the mesh of the LOD that was chosen is not on the GPU yet, it is asked
 for together with its materials, and the view goes on with the last one, as
 long as it has something to show with it.

 \return None when there is no draw to make: the draws are there, or no mesh is.
*/
auto SceneDraws::MeshResolver(const ShapeIndex shape, const scene::Scene& scene,
  const ShapeRows& shapes, ShownLods& lods, const DrawContent& content) const
  -> std::optional<MakeInput>
{
  const auto node = scene.TryGetNodeImpl(shapes.At(shape).node);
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
  auto handle = content.meshes->GetOrAllocate(mesh_at(chosen));
  if (!content.meshes->IsReady(mesh_at(chosen))) {
    if (handle.IsValid()) {
      // Its textures load at the same time as the mesh, not after it.
      for (const auto submesh :
        SubMeshVisibilityFilter(look, chosen, *geometry->MeshAt(chosen))) {
        AskForMaterial(
          *content.materials, look.ResolveSubmeshMaterial(chosen, submesh));
      }
    }
    shown = lods.LastAt(shape);
    if (shown == chosen || shown.get() >= geometry->LodCount()) {
      return std::nullopt;
    }
    if (HasDraws(shape, shown)) {
      lods.KeepLast(shape);
      return std::nullopt;
    }
    if (!content.meshes->IsReady(mesh_at(shown))) {
      return std::nullopt;
    }
    lods.KeepLast(shape);
    handle = content.meshes->GetOrAllocate(mesh_at(shown));
  }
  return MakeInput {
    .shape = shape,
    .lod = shown,
    .node = node,
    .look = observer_ptr { &look },
    .mesh = observer_ptr<const data::Mesh> { geometry->MeshAt(shown).get() },
    .resident = content.meshes->Meshes().Find(handle),
    .handle = handle,
    .materials = content.materials,
  };
}

auto SceneDraws::Make(const MakeInput& input) -> void
{
  Renew();
  auto& shape = shapes_.at(input.shape.get());
  auto made = std::ranges::find(shape.lods, input.lod, &MadeLod::lod);
  if (made == shape.lods.end()) {
    shape.lods.push_back(MadeLod { .lod = input.lod });
    made = std::prev(shape.lods.end());
  }
  made->mesh = input.handle;
  made->mesh_revision = input.resident->revision;
  auto last = std::exchange(made->draws, {});
  for (const auto submesh :
    SubMeshVisibilityFilter(*input.look, input.lod, *input.mesh)) {
    EmitPerVisibleSubmesh(input, submesh, last, *made);
  }
  for (const auto& gone : last) {
    bins_.Remove(gone.row.index);
    rows_.Release(gone.row);
  }
  made_lods_.at(input.shape.get()) |= LodBit(input.lod);
}

auto SceneDraws::EmitPerVisibleSubmesh(const MakeInput& input,
  const data::SubmeshIndex submesh, std::vector<MadeDraw>& last, MadeLod& made)
  -> void
{
  using enum scene::SceneNodeFlags;

  const auto asset = input.look->ResolveSubmeshMaterial(input.lod, submesh);
  const auto material = AskForMaterial(*input.materials, asset);
  if (!material.IsValid()) {
    // Its values are impossible, so shaders have no row to read.
    return;
  }
  const auto& flags = input.node->GetFlags();
  const auto traits = resources::DrawTraits {
    .casts_shadows = flags.GetEffectiveValue(kCastsShadows)
      && input.look->SubmeshCastsShadows(input.lod, submesh),
    .receives_shadows = flags.GetEffectiveValue(kReceivesShadows),
    .mirrored = shapes_.at(input.shape.get()).mirrored,
    .is_static = flags.GetEffectiveValue(kStatic),
  };
  const auto passes = resources::PassesOf(asset.get(), traits);
  const auto bin = BinOf(passes);
  const auto holes = passes.IsSet(PassMaskBit::kMasked)
    ? input.materials->Materials().RevisionOf(material)
    : MaterialRevision {};

  const auto submeshes = input.mesh->SubMeshes();
  const auto views = submeshes[submesh.get()].MeshViews();
  for (auto i = 0U; i < views.size(); ++i) {
    const auto& view = views[i];
    const auto index_count
      = static_cast<std::uint32_t>(view.IndexBuffer().Count());
    const auto is_indexed = index_count > 0U;
    const auto box = resources::FindBox(view);
    const auto row = DrawRow {
      .vertex_buffer_index = input.resident->vertices,
      .index_buffer_index = input.resident->indices,
      .first_index = is_indexed ? view.FirstIndex() : 0U,
      .base_vertex
      = is_indexed ? static_cast<std::int32_t>(view.FirstVertex()) : 0,
      .is_indexed = is_indexed ? 1U : 0U,
      .index_count = index_count,
      .vertex_count = is_indexed ? 0U : view.VertexCount(),
      .material_index = material.get(),
      .shape_index = input.shape,
      .lod = input.lod.get(),
      .submesh_index = submesh.get(),
      .passes = passes,
      .box_center = box.value_or(resources::DrawBox {}).center,
      .primitive_flags = resources::PrimitiveFlagsOf(traits),
      .box_extent = box.value_or(resources::DrawBox {}).extent,
      .always_visible = box.has_value() ? 0U : 1U,
    };
    const auto part = DrawPart {
      .shape = input.shape,
      .lod = input.lod,
      .submesh = submesh,
      .view = data::MeshViewIndex { i },
    };
    const auto known
      = std::ranges::find_if(last, [&](const MadeDraw& was) -> bool {
          return rows_.At(was.row.index).part == part;
        });
    auto handle = DrawHandle {};
    if (known == last.end()) {
      handle = rows_.Add(part, row);
    } else {
      handle = known->row;
      last.erase(known);
      rows_.Write(handle.index, row);
      bins_.Remove(handle.index);
    }
    bins_.Add(handle.index, bin);
    made.draws.push_back(
      { .row = handle, .material = material, .holes = holes });
  }
}

auto SceneDraws::Release(const MadeLod& made) -> void
{
  for (const auto& draw : made.draws) {
    bins_.Remove(draw.row.index);
    rows_.Release(draw.row);
  }
}

auto SceneDraws::ReleaseOutdated() -> void
{
  for (const auto index : outdated_) {
    auto& shape = shapes_.at(index.get());
    if (!shape.shown) {
      continue;
    }
    std::erase_if(shape.lods, [&](const MadeLod& made) -> bool {
      const auto is_right = HasDraws(index, made.lod);
      if (!is_right) {
        Release(made);
      }
      return !is_right;
    });
  }
  outdated_.clear();
}

auto SceneDraws::DrawsOf(const ShapeIndex shape, const data::LodIndex lod) const
  -> std::vector<DrawIndex>
{
  const auto index = std::size_t { shape.get() };
  if (index >= shapes_.size() || !shapes_.at(index).shown
    || !HasDraws(shape, lod)) {
    return {};
  }
  const auto& lods = shapes_.at(index).lods;
  const auto made = std::ranges::find(lods, lod, &MadeLod::lod);
  CHECK_F(made != lods.end(), "the draws of LOD {} are not there", lod.get());
  return made->draws
    | std::views::transform(
      [](const MadeDraw& draw) -> DrawIndex { return draw.row.index; })
    | std::ranges::to<std::vector>();
}

auto SceneDraws::ShadowCasters(const ShownLods& lods, const ShapeRows& shapes,
  const PreparedShapes& prepared) const -> std::vector<ShadowCaster>
{
  auto casters = std::vector<ShadowCaster> {};
  casters.reserve(rows_.RowCount());
  for (auto i = std::size_t { 0U }; i < shapes_.size(); ++i) {
    if (!shapes_.at(i).shown) {
      continue;
    }
    const auto index = ShapeIndex { static_cast<std::uint32_t>(i) };
    const auto& made_lods = shapes_.at(i).lods;
    const auto made
      = std::ranges::find(made_lods, lods.At(index), &MadeLod::lod);
    if (made == made_lods.end()) {
      continue; // Its mesh is on its way.
    }
    const auto& shape = shapes.At(index);
    const auto* const known = prepared.Find(shape.node);
    CHECK_F(known != nullptr, "a shape that is drawn has no row");
    const auto place = known->place;
    CHECK_F(place.has_value(), "a shape that is drawn has no place");
    for (const auto& draw : made->draws) {
      const auto& row = rows_.At(draw.row.index);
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
        .sphere = shape.sphere,
      });
    }
  }
  return casters;
}

auto SceneDraws::AddBatches(
  RowWritePass& row_write_pass, std::vector<RowBatch>& batches) -> bool
{
  return rows_.AddBatches(row_write_pass, batches)
    && bins_.AddBatches(row_write_pass, batches);
}

auto SceneDraws::OnSent() -> void
{
  sent_bytes_ += (rows_.UnsentCount() * sizeof(DrawRow))
    + (bins_.UnsentCount() * sizeof(DrawIndex));
  rows_.OnSent();
  bins_.OnSent();
}

auto SceneDraws::GetStats() const -> resources::ResidencyStats
{
  const auto added = rows_.AddedCount();
  const auto released = rows_.ReleasedCount();
  const auto coming = rows_.UnsentCount();
  return {
    .ready = static_cast<std::size_t>(added - released) - coming,
    .coming = coming,
    .bytes = rows_.OnGpu().GetSize() + bins_.GetSize(),
    .most = rows_.RowCount(),
    .added = added,
    .evicted = released,
    .sent_bytes = sent_bytes_,
  };
}

} // namespace oxygen::vortex::sceneprep
