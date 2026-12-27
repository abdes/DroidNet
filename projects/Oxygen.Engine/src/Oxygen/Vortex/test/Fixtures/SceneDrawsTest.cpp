
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/mat3x3.hpp>
#include <glm/matrix.hpp>
#include <glm/vec3.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/ResolvedView.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/MaterialDomain.h>
#include <Oxygen/Data/PakFormat_geometry.h>
#include <Oxygen/Data/PakFormat_render.h>
#include <Oxygen/Data/ShaderReference.h>
#include <Oxygen/Data/SurfaceId.h>
#include <Oxygen/Data/Vertex.h>
#include <Oxygen/Scene/Detail/RenderableComponent.h>
#include <Oxygen/Scene/Detail/TransformComponent.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/SceneNodeImpl.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/RenderablePolicies.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Passes/Generated.RowWriteContracts.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/RendererTag.h>
#include <Oxygen/Vortex/Resources/DrawPasses.h>
#include <Oxygen/Vortex/Resources/MaterialResidency.h>
#include <Oxygen/Vortex/Resources/ResidentMeshes.h>
#include <Oxygen/Vortex/ScenePrep/DrawBins.h>
#include <Oxygen/Vortex/ScenePrep/GeometryRef.h>
#include <Oxygen/Vortex/ScenePrep/MaterialRef.h>
#include <Oxygen/Vortex/ScenePrep/PreparedScene.h>
#include <Oxygen/Vortex/ScenePrep/ViewDraws.h>
#include <Oxygen/Vortex/Types/DrawIndex.h>
#include <Oxygen/Vortex/Types/Generated.DrawContracts.h>
#include <Oxygen/Vortex/Types/PassMask.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>
#include <Oxygen/Vortex/test/Fakes/StagingProvider.h>
#include <Oxygen/Vortex/test/Fixtures/GeometryResidencyTest.h>
#include <Oxygen/Vortex/test/Fixtures/SceneDrawsTest.h>

namespace oxygen::vortex::testing {

namespace {

  constexpr auto kSlotCount = 2U;
  constexpr auto kPartIndices = 3U;

  //! It sees the whole harbour, wherever the camera is.
  auto MakeView(const glm::vec3& camera, const glm::vec3& direction)
    -> ResolvedView
  {
    constexpr auto kFar = 10'000.0F;
    constexpr auto kUp = glm::vec3 { 0.0F, 0.0F, 1.0F };
    auto params = ResolvedView::Params {
      .view_matrix = glm::lookAtRH(camera, camera + direction, kUp),
      .proj_matrix = glm::orthoRH_ZO(-kFar, kFar, -kFar, kFar, -kFar, kFar),
      .camera_position = camera,
      .near_plane = -kFar,
      .far_plane = kFar,
    };
    params.view_config.viewport = { .width = 1000.0F, .height = 1000.0F };
    return ResolvedView { params };
  }

  //! Each part has indices and a box of its own.
  auto MakeMeshOfParts(
    const std::vector<std::shared_ptr<const data::MaterialAsset>>& materials,
    const std::vector<data::SurfaceId>& surfaces, const data::LodIndex lod)
    -> std::shared_ptr<data::Mesh>
  {
    const auto part_count = static_cast<std::uint32_t>(materials.size());
    auto vertices
      = std::vector<data::Vertex>(std::size_t { part_count } * kPartIndices);
    auto indices = std::vector<std::uint32_t> {};
    for (auto part = 0U; part < part_count; ++part) {
      const auto x = static_cast<float>(part);
      const auto first = std::size_t { part } * kPartIndices;
      vertices.at(first).position = { x, 0.0F, 0.0F };
      vertices.at(first + 1U).position = { x + 1.0F, 0.0F, 0.0F };
      vertices.at(first + 2U).position = { x, 1.0F, 0.0F };
      indices.insert(indices.end(), { 0U, 1U, 2U });
    }
    auto builder = data::MeshBuilder { lod };
    builder.WithVertices(vertices).WithIndices(indices);
    for (auto part = 0U; part < part_count; ++part) {
      const auto x = static_cast<float>(part);
      builder.BeginSubMesh("Part", materials.at(part))
        .WithDescriptor({
          .surface_id = surfaces.at(part),
          .mesh_view_count = 1U,
          .bounding_box_min = { x, 0.0F, 0.0F },
          .bounding_box_max = { x + 1.0F, 1.0F, 0.0F },
        })
        .WithMeshView({
          .first_index = part * kPartIndices,
          .index_count = kPartIndices,
          .first_vertex = part * kPartIndices,
          .vertex_count = kPartIndices,
          .bounding_box_min = { x, 0.0F, 0.0F },
          .bounding_box_max = { x + 1.0F, 1.0F, 0.0F },
        })
        .EndSubMesh();
    }
    return builder.Build();
  }

} // namespace

auto SceneDrawsTest::SetUp() -> void
{
  GeometryResidencyTest::SetUp();
  const auto gfx = observer_ptr<Graphics> { &Gfx() };
  row_write_pass_ = std::make_unique<RowWritePass>(gfx, Staging(), nullptr);
  materials_ = std::make_unique<resources::MaterialResidency>(gfx,
    observer_ptr { row_write_pass_.get() }, observer_ptr { &textures_ },
    observer_ptr { &Loader() });
  scene_ = std::make_shared<scene::Scene>("Harbour");
  prepared_ = std::make_unique<sceneprep::PreparedScene>(gfx, scene_);
  StartFrame();
}

auto SceneDrawsTest::TearDown() -> void
{
  prepared_.reset();
  scene_.reset();
  materials_.reset();
  row_write_pass_.reset();
  GeometryResidencyTest::TearDown();
}

auto SceneDrawsTest::MakeMaterial(const std::string& name,
  const data::MaterialDomain domain, const bool two_sided,
  const content::ResourceKey texture) -> Material
{
  auto desc = data::pak::render::MaterialAssetDesc {};
  desc.material_domain = static_cast<std::uint8_t>(domain);
  if (two_sided) {
    desc.flags |= data::pak::render::kMaterialFlag_DoubleSided;
  }
  // Materials with equal values are one.
  desc.base_color[0]
    = static_cast<float>(std::hash<std::string> {}(name) % 1000U) / 1000.0F;
  auto textures = std::vector<content::ResourceKey> {};
  if (texture != content::ResourceKey {}) {
    textures.push_back(texture);
  }
  return std::make_shared<const data::MaterialAsset>(
    data::AssetKey::FromVirtualPath(
      "/Engine/Tests/Vortex/Materials/" + name + ".omat"),
    desc, std::vector<data::ShaderReference> {}, std::move(textures));
}

auto SceneDrawsTest::MakeGeometry(const std::string& name,
  const std::vector<Material>& materials, const std::uint32_t lod_count)
  -> Geometry
{
  auto surfaces = std::vector<data::SurfaceId>(materials.size());
  std::ranges::generate(surfaces, data::SurfaceId::Generate);
  auto lods = std::vector<std::shared_ptr<data::Mesh>> {};
  for (auto lod = 0U; lod < lod_count; ++lod) {
    lods.push_back(
      MakeMeshOfParts(materials, surfaces, data::LodIndex { lod }));
  }
  auto desc = data::pak::geometry::GeometryAssetDesc {};
  desc.lod_count = lod_count;
  std::ranges::fill(desc.bounding_box_min, -1.0F);
  std::ranges::fill(desc.bounding_box_max, 1.0F);
  return std::make_shared<const data::GeometryAsset>(
    MakeKey(name), desc, std::move(lods));
}

auto SceneDrawsTest::AddCrate(const Geometry& geometry, const glm::vec3& place,
  const float lod_distance) -> scene::SceneNode
{
  auto crate = scene_->CreateNode("Crate");
  auto look = crate.GetRenderable();
  look.SetGeometry(geometry);
  auto policy = scene::DistancePolicy { .hysteresis_ratio = 0.0F };
  auto distance = lod_distance;
  for (auto lod = std::size_t { 1U }; lod < geometry->LodCount(); ++lod) {
    policy.thresholds.push_back(distance);
    distance *= 2.0F;
  }
  look.SetLodPolicyOverride(policy);
  crate.GetTransform().SetLocalPosition(place);
  return crate;
}

auto SceneDrawsTest::SurfaceOf(
  const Geometry& geometry, const std::uint32_t part) -> data::SurfaceId
{
  return geometry->MeshAt(data::LodIndex {})
    ->SubMeshes()[part]
    .SurfaceIdentity();
}

auto SceneDrawsTest::StartFrame() -> void
{
  BeginFrame();
  ++frame_;
  const auto tag = internal::RendererTagFactory::Get();
  const auto sequence = frame::SequenceNumber { frame_ };
  const auto slot = frame::Slot { frame_ % kSlotCount };
  Staging().NotifyFrameStart(tag, sequence, slot);
  materials_->OnFrameStart(tag, slot);
  prepared_->OnFrameStart(slot);
}

auto SceneDrawsTest::Draw(const std::vector<Pane>& panes) -> bool
{
  const auto sequence = frame::SequenceNumber { frame_ };
  scene_->Update();
  prepared_->Prepare(sequence);
  for (const auto& pane : panes) {
    drawn_views_.insert(pane.view);
    auto& view = prepared_->StartView(pane.view, true);
    view.lods.Choose(prepared_->GetLodInputs(), { .position = pane.camera });
    prepared_->PrepareDraws(view,
      sceneprep::ViewDepth { MakeView(pane.camera, pane.direction) },
      {
        .meshes = observer_ptr { &Residency() },
        .materials = observer_ptr { materials_.get() },
      });
  }
  Residency().EnsureFrameResources();

  written_rows_ = 0U;
  Gfx().command_lists_.clear();
  if (!materials_->SendChanges()) {
    return false;
  }
  Staging().ForgetUploads();
  const auto before = UavsOfLists();
  if (!prepared_->SendChanges(*row_write_pass_)) {
    return false;
  }
  WriteRows(before);

  CheckLists();
  for (const auto& pane : panes) {
    SCOPED_TRACE(pane.view.get());
    EXPECT_EQ(DrawsOfView(pane), DrawsOfScene(pane));
    CheckCasters(pane);
  }
  return true;
}

auto SceneDrawsTest::DrawUntilReady(const std::vector<Pane>& panes) -> void
{
  // Asked for, then sent, then there.
  constexpr auto kFrames = 3U;
  for (auto i = 0U; i < kFrames; ++i) {
    ASSERT_TRUE(DrawNextFrame(panes));
  }
}

auto SceneDrawsTest::DrawsOf(const scene::SceneNode& crate) const
  -> std::set<DrawIndex>
{
  const auto shape = ShapeOf(crate);
  auto found = std::set<DrawIndex> {};
  for (auto bin = 0U; bin < static_cast<unsigned>(sceneprep::DrawBin::kCount);
    ++bin) {
    for (const auto draw :
      prepared_->Draws().Bins().Draws(static_cast<sceneprep::DrawBin>(bin))) {
      if (prepared_->Draws().Rows().At(draw).part.shape == shape) {
        found.insert(draw);
      }
    }
  }
  return found;
}

auto SceneDrawsTest::RowOf(const DrawIndex draw) const -> DrawRow
{
  constexpr auto kWords = sizeof(DrawRow) / sizeof(std::uint32_t);
  const auto& words = gpu_.at(prepared_->Draws().Rows().OnGpu().GetUav());
  const auto first = std::size_t { draw.get() } * kWords;
  if (first + kWords > words.size()) {
    throw std::out_of_range("the GPU has no such row");
  }
  auto row = DrawRow {};
  std::memcpy(&row, std::span { words }.subspan(first).data(), sizeof(row));
  return row;
}

auto SceneDrawsTest::CommandListCount() const -> std::size_t
{
  return Gfx().command_lists_.size();
}

auto SceneDrawsTest::UavsOfLists() const -> std::vector<ShaderVisibleIndex>
{
  auto uavs = std::vector<ShaderVisibleIndex> {
    prepared_->Draws().Rows().OnGpu().GetUav(),
  };
  for (auto bin = 0U;
    bin < static_cast<unsigned>(sceneprep::DrawBin::kTransparent); ++bin) {
    uavs.push_back(prepared_->Draws()
        .Bins()
        .OnGpu(static_cast<sceneprep::DrawBin>(bin))
        ->GetUav());
  }
  for (const auto view : drawn_views_) {
    const auto& kept = prepared_->StartView(view, true);
    uavs.push_back(kept.draws.OnGpu().GetUav());
    uavs.push_back(kept.lods_on_gpu.OnGpu().GetUav());
  }
  return uavs;
}

auto SceneDrawsTest::WriteRows(const std::vector<ShaderVisibleIndex>& before)
  -> void
{
  // A buffer that grew has a copy of what the old one had.
  const auto after = UavsOfLists();
  for (auto i = std::size_t { 0U }; i < after.size(); ++i) {
    if (after.at(i) != before.at(i) && gpu_.contains(before.at(i))) {
      gpu_[after.at(i)] = gpu_.at(before.at(i));
    }
  }
  const auto uploads = Staging().Uploads();
  if (uploads.empty()) {
    return;
  }
  // One upload for each batch, and at last one that describes them.
  auto batches = std::vector<RowWriteBatch>(uploads.size() - 1U);
  std::memcpy(batches.data(), uploads.back().data(),
    batches.size() * sizeof(RowWriteBatch));
  constexpr auto kShapeWords = sizeof(ShapeRow) / sizeof(std::uint32_t);
  constexpr auto kDrawWords = sizeof(DrawRow) / sizeof(std::uint32_t);
  for (auto i = std::size_t { 0U }; i < batches.size(); ++i) {
    const auto& batch = batches.at(i);
    if (batch.row_words == kShapeWords) {
      continue; // Another shader writes places.
    }
    if (batch.row_words == kDrawWords) {
      written_rows_ += batch.row_count;
    }
    const auto entry_words = std::size_t { batch.row_words } + 1U;
    auto entries = std::vector<std::uint32_t>(batch.row_count * entry_words);
    std::memcpy(entries.data(), uploads[i].data(),
      entries.size() * sizeof(std::uint32_t));
    auto& rows = gpu_[batch.rows_uav];
    for (auto entry = std::span { std::as_const(entries) }; !entry.empty();
      entry = entry.subspan(entry_words)) {
      const auto first = std::size_t { entry.front() } * batch.row_words;
      rows.resize((std::max)(rows.size(), first + batch.row_words));
      std::ranges::copy(entry.subspan(1U, batch.row_words),
        std::span { rows }.subspan(first).begin());
    }
  }
}

auto SceneDrawsTest::ListOnGpu(const sceneprep::DrawListBuffer& list,
  const std::size_t count) const -> std::vector<DrawIndex>
{
  auto draws = std::vector<DrawIndex> {};
  for (auto i = std::size_t { 0U }; i < count; ++i) {
    draws.emplace_back(gpu_.at(list.GetUav()).at(i));
  }
  return draws;
}

//! Each draw is in the bin of its pipeline once, and the GPU has the same bins.
auto SceneDrawsTest::CheckLists() -> void
{
  const auto& draws = prepared_->Draws();
  auto seen = std::set<DrawIndex> {};
  for (auto i = 0U; i < static_cast<unsigned>(sceneprep::DrawBin::kCount);
    ++i) {
    const auto bin = static_cast<sceneprep::DrawBin>(i);
    const auto in_bin = draws.Bins().Draws(bin);
    for (const auto draw : in_bin) {
      EXPECT_TRUE(seen.insert(draw).second) << "it is in two places";
      EXPECT_EQ(sceneprep::BinOf(RowOf(draw).passes), bin);
      const auto& on_cpu = draws.Rows().At(draw);
      EXPECT_EQ(on_cpu.passes, RowOf(draw).passes);
      EXPECT_EQ(on_cpu.vertex_count, RowOf(draw).index_count);
      const auto& part = on_cpu.part;
      EXPECT_TRUE(draws.HasDraws(part.shape, part.lod));
      EXPECT_EQ(RowOf(draw).shape_index, part.shape);
      EXPECT_EQ(RowOf(draw).lod, part.lod.get());
    }
    if (const auto on_gpu = draws.Bins().OnGpu(bin); on_gpu != nullptr) {
      EXPECT_THAT(
        ListOnGpu(*on_gpu, in_bin.size()), ::testing::ElementsAreArray(in_bin));
    }
  }
}

auto SceneDrawsTest::DrawsOfScene(const Pane& pane) -> std::multiset<DrawValues>
{
  using scene::detail::RenderableComponent;
  using scene::detail::TransformComponent;
  using enum scene::SceneNodeFlags;

  const auto& lods = prepared_->View(pane.view).lods;
  auto values = std::multiset<DrawValues> {};
  scene_->ForEachNodeWith<RenderableComponent>(
    [&](const scene::NodeHandle& handle, const scene::SceneNodeImpl& node,
      const RenderableComponent& look) -> void {
      const auto& flags = node.GetFlags();
      if (!flags.GetEffectiveValue(kVisible)) {
        return;
      }
      const auto shape = prepared_->FindShape(handle);
      const auto lod = lods.At(shape);
      const auto& mesh = look.GetGeometry()->MeshAt(lod);
      const auto geometry = sceneprep::GeometryRef {
        .asset_key = look.GetGeometry()->GetAssetKey(),
        .lod_index = lod,
        .mesh = mesh,
      };
      if (!Residency().IsReady(geometry)) {
        return;
      }
      const auto resident
        = Residency().Meshes().Find(Residency().GetOrAllocate(geometry));
      const auto& world
        = node.GetComponent<TransformComponent>().GetWorldMatrix();
      for (auto i = 0U; i < mesh->SubMeshes().size(); ++i) {
        const auto part = data::SubmeshIndex { i };
        if (!look.IsSubmeshVisible(lod, part)) {
          continue;
        }
        const auto material = look.ResolveSubmeshMaterial(lod, part);
        const auto row = materials_->GetOrAllocate(sceneprep::MaterialRef {
          .source_asset_key = material->GetAssetKey(),
          .resolved_asset_key = material->GetAssetKey(),
          .resolved_asset = material,
        });
        const auto traits = resources::DrawTraits {
          .casts_shadows = flags.GetEffectiveValue(kCastsShadows)
            && look.SubmeshCastsShadows(lod, part),
          .receives_shadows = flags.GetEffectiveValue(kReceivesShadows),
          .mirrored = glm::determinant(glm::mat3 { world }) < 0.0F,
          .is_static = flags.GetEffectiveValue(kStatic),
        };
        for (const auto& view : mesh->SubMeshes()[i].MeshViews()) {
          const auto box = resources::FindBox(view);
          if (!box) {
            ADD_FAILURE() << "each part has a box here";
            return;
          }
          values.insert({
            resident->vertices.get(),
            resident->indices.get(),
            view.FirstIndex(),
            static_cast<std::int32_t>(view.FirstVertex()),
            1U,
            static_cast<std::uint32_t>(view.IndexBuffer().Count()),
            0U,
            row.get(),
            shape.get(),
            resources::PassesOf(material.get(), traits).get(),
            resources::PrimitiveFlagsOf(traits),
            box->center.x,
            box->center.y,
            box->center.z,
            box->extent.x,
            box->extent.y,
            box->extent.z,
          });
        }
      }
    });
  return values;
}

auto SceneDrawsTest::CheckCasters(const Pane& pane) -> void
{
  using Part = std::tuple<std::uint32_t, data::LodIndex, data::SubmeshIndex,
    data::MeshViewIndex, float, float, float, float>;
  const auto& view = prepared_->View(pane.view);
  const auto& rows = prepared_->Draws().Rows();
  auto expected = std::multiset<Part> {};
  for (auto i = 0U; i < static_cast<unsigned>(sceneprep::DrawBin::kTransparent);
    ++i) {
    for (const auto draw :
      prepared_->Draws().Bins().Draws(static_cast<sceneprep::DrawBin>(i))) {
      const auto& [part, passes, _] = rows.At(draw);
      if (passes.IsSet(PassMaskBit::kShadowCaster)
        && view.lods.At(part.shape) == part.lod) {
        const auto& shape = prepared_->Shapes().At(part.shape);
        const auto& sphere = shape.sphere;
        expected.insert({ shape.node.Index(), part.lod, part.submesh, part.view,
          sphere.x, sphere.y, sphere.z, sphere.w });
      }
    }
  }
  auto casters = std::multiset<Part> {};
  const auto kept = prepared_->ShadowCastersOf(pane.view);
  for (const auto& [record, sphere] : *kept) {
    casters.insert({ record.node.Index(), record.lod, record.submesh,
      record.mesh_view, sphere.x, sphere.y, sphere.z, sphere.w });
    EXPECT_GT(sphere.w, 0.0F);
  }
  EXPECT_EQ(casters, expected);
}

auto SceneDrawsTest::DrawsOfView(const Pane& pane) -> std::multiset<DrawValues>
{
  const auto& draws = prepared_->Draws();
  const auto& view = prepared_->StartView(pane.view, true);
  auto shown = std::vector<DrawIndex> {};
  for (auto i = 0U; i < static_cast<unsigned>(sceneprep::DrawBin::kTransparent);
    ++i) {
    for (const auto draw :
      draws.Bins().Draws(static_cast<sceneprep::DrawBin>(i))) {
      const auto& part = draws.Rows().At(draw).part;
      if (view.lods.At(part.shape) == part.lod) {
        shown.push_back(draw);
      }
    }
  }
  const auto transparent = view.draws.Transparent();
  if (!transparent.empty()) {
    EXPECT_THAT(ListOnGpu(view.draws.OnGpu(), transparent.size()),
      ::testing::ElementsAreArray(transparent));
  }
  shown.insert(shown.end(), transparent.begin(), transparent.end());

  if (const auto lods = view.lods.All(); !lods.empty()) {
    const auto& on_gpu = gpu_.at(view.lods_on_gpu.OnGpu().GetUav());
    EXPECT_EQ(std::memcmp(on_gpu.data(), lods.data(), lods.size()), 0)
      << "the GPU leaves out other LODs";
  }

  auto values = std::multiset<DrawValues> {};
  for (const auto draw : shown) {
    const auto row = RowOf(draw);
    EXPECT_EQ(row.always_visible, 0U);
    values.insert({ row.vertex_buffer_index.get(), row.index_buffer_index.get(),
      row.first_index, row.base_vertex, row.is_indexed, row.index_count,
      row.vertex_count, row.material_index, row.shape_index.get(),
      row.passes.get(), row.primitive_flags, row.box_center.x, row.box_center.y,
      row.box_center.z, row.box_extent.x, row.box_extent.y, row.box_extent.z });
  }
  return values;
}

} // namespace oxygen::vortex::testing
