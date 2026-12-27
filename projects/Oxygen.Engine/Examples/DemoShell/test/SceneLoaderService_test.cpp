//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "DemoShell/Services/SceneLoaderService.h"

#include <Oxygen/Base/Types/Geometry.h>
#include <Oxygen/Config/PathFinder.h>
#include <Oxygen/Config/PathFinderConfig.h>
#include <Oxygen/Content/IAssetLoader.h>
#include <Oxygen/Content/test/Fakes/StubAssetLoader.h>
#include <Oxygen/Cooker/testing/SceneBuilder.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/Asset.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/PakFormat_geometry.h>
#include <Oxygen/Data/PakFormat_render.h>
#include <Oxygen/Data/PakFormat_world.h>
#include <Oxygen/Data/SceneAsset.h>
#include <Oxygen/Data/Schema/Generated.SceneComponents.h>
#include <Oxygen/Data/Vertex.h>
#include <Oxygen/OxCo/Run.h>
#include <Oxygen/OxCo/test/Utils/TestEventLoop.h>
#include <Oxygen/Scene/Environment/LocalFogVolume.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/Light/LightCommon.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::examples::testing {

namespace {
  namespace pakw = data::pak::world;

  // Values the descriptor builders write and the hydration tests read back.
  constexpr float kFogRadialExtinction = 0.3F;
  constexpr float kFogHeightExtinction = 0.2F;
  constexpr float kFogHeightFalloff = 0.15F;
  constexpr float kFogHeightOffset = 1.25F;
  constexpr float kFogPhaseG = 0.4F;
  constexpr auto kFogAlbedo = std::array { 0.7F, 0.8F, 0.9F };
  constexpr auto kFogEmissive = std::array { 0.1F, 0.2F, 0.3F };
  constexpr int32_t kFogSortPriority = 2;

  constexpr float kSunShadowBias = 0.0007F;
  constexpr float kSunShadowNormalBias = 0.03F;
  constexpr float kSunAngularSizeRadians = 0.00951F;
  constexpr auto kSunCascadeDistances
    = std::array { 250.0F, 900.0F, 2200.0F, 4200.0F };
  constexpr float kSunDistributionExponent = 2.5F;
  constexpr float kSunMaxShadowDistance = 4200.0F;
  constexpr float kSunTransitionFraction = 0.12F;
  constexpr float kSunFadeoutFraction = 0.18F;
  constexpr float kSunIntensityLux = 95000.0F;

  constexpr auto kViewportExtent = Extent<uint32_t> {
    .width = 1280U,
    .height = 720U,
  };

  //! A scene of `node_count` nodes, the first the root of the others.
  auto MinimalScene(const uint32_t node_count) -> cooker::testing::SceneBuilder
  {
    auto builder = cooker::testing::SceneBuilder { "Minimal" };
    const auto root = builder.Node("Root");
    for (uint32_t i = 1U; i < node_count; ++i) {
      builder.Node("Node" + std::to_string(i), root);
    }
    return builder;
  }

  auto SceneWithLocalFog() -> cooker::testing::SceneBuilder
  {
    auto builder = cooker::testing::SceneBuilder { "LocalFog" };
    const auto root = builder.Node("Root");
    const auto fog_node = builder.Node("FogNode", root);
    auto local_fog = cooker::testing::SceneBuilder::DefaultLocalFogVolume();
    local_fog.enabled = 1U;
    local_fog.radial_fog_extinction = kFogRadialExtinction;
    local_fog.height_fog_extinction = kFogHeightExtinction;
    local_fog.height_fog_falloff = kFogHeightFalloff;
    local_fog.height_fog_offset = kFogHeightOffset;
    local_fog.fog_phase_g = kFogPhaseG;
    std::ranges::copy(kFogAlbedo, std::begin(local_fog.fog_albedo));
    std::ranges::copy(kFogEmissive, std::begin(local_fog.fog_emissive));
    local_fog.sort_priority = kFogSortPriority;
    builder.LocalFogVolume(fog_node, local_fog);
    return builder;
  }

  auto SceneWithFlagModes() -> cooker::testing::SceneBuilder
  {
    auto builder = cooker::testing::SceneBuilder { "FlagModes" };
    const auto root = builder.Node("Root");
    const auto inherited = builder.Node("Inherited", root);
    const auto local = builder.Node("Local", root);
    builder.Flags(inherited,
      { .values = 0U, .inherited = pakw::kSceneNodeFlags_Inheritable });
    builder.Flags(local,
      {
        .values = pakw::kSceneNodeFlag_Visible,
        .inherited = pakw::kSceneNodeFlag_ReceivesShadows,
      });
    return builder;
  }

  auto SceneWithDirectionalLight() -> cooker::testing::SceneBuilder
  {
    auto builder = cooker::testing::SceneBuilder { "Sun" };
    const auto root = builder.Node("Root");
    const auto sun_node = builder.Node("SunNode", root);
    auto directional = cooker::testing::SceneBuilder::DefaultDirectionalLight();
    directional.common.casts_shadows = 1U;
    directional.common.shadow.bias = kSunShadowBias;
    directional.common.shadow.normal_bias = kSunShadowNormalBias;
    directional.angular_size_radians = kSunAngularSizeRadians;
    directional.atmosphere_light_slot = 1U;
    directional.cascade_count
      = static_cast<uint32_t>(kSunCascadeDistances.size());
    std::ranges::copy(
      kSunCascadeDistances, std::begin(directional.cascade_distances));
    directional.distribution_exponent = kSunDistributionExponent;
    directional.split_mode
      = static_cast<uint8_t>(scene::DirectionalCsmSplitMode::kManualDistances);
    directional.max_shadow_distance = kSunMaxShadowDistance;
    directional.transition_fraction = kSunTransitionFraction;
    directional.distance_fadeout_fraction = kSunFadeoutFraction;
    directional.intensity_lux = kSunIntensityLux;
    builder.DirectionalLight(sun_node, directional);
    return builder;
  }

  //! Assets a renderable material override scene refers to.
  struct RenderableOverrideKeys final {
    data::AssetKey geometry;
    data::AssetKey material;
  };

  auto SceneWithRenderableMaterialOverride(const RenderableOverrideKeys& keys,
    const data::GeometryAsset& geometry) -> cooker::testing::SceneBuilder
  {
    auto builder = cooker::testing::SceneBuilder { "MaterialOverride" };
    const auto root = builder.Node("Root");
    const auto mesh_node = builder.Node("MeshNode", root);
    builder.Renderable(mesh_node, keys.geometry);
    const auto& inventory = geometry.Surfaces();
    auto assignment = pakw::OverrideValue {};
    assignment.as_asset = keys.material;
    builder.Override(mesh_node,
      data::schema::OverrideId::kGeometrySurfaceMaterial, assignment,
      inventory.surfaces.at(0).surface_id, inventory.layout_revision);
    return builder;
  }

  auto BuildSingleSubmeshGeometry(
    std::shared_ptr<const data::MaterialAsset> mat)
    -> std::shared_ptr<data::GeometryAsset>
  {
    using data::GeometryAsset;
    using data::MeshBuilder;
    using data::Vertex;
    using data::pak::geometry::GeometryAssetDesc;

    std::vector<Vertex> vertices(3);
    vertices.at(0).position = { -1.0F, -1.0F, 0.0F };
    vertices.at(1).position = { 1.0F, -1.0F, 0.0F };
    vertices.at(2).position = { 0.0F, 1.0F, 0.0F };
    std::vector<std::uint32_t> indices { 0U, 1U, 2U };

    auto builder = MeshBuilder {};
    builder.WithVertices(vertices)
      .WithIndices(indices)
      .BeginSubMesh("surface", std::move(mat))
      .WithMeshView({
        .first_index = 0U,
        .index_count = static_cast<uint32_t>(indices.size()),
        .first_vertex = 0U,
        .vertex_count = static_cast<uint32_t>(vertices.size()),
      })
      .EndSubMesh();

    auto mesh = builder.Build();
    GeometryAssetDesc desc {};
    desc.lod_count = 1U;
    desc.bounding_box_min[0] = -1.0F;
    desc.bounding_box_min[1] = -1.0F;
    desc.bounding_box_min[2] = 0.0F;
    desc.bounding_box_max[0] = 1.0F;
    desc.bounding_box_max[1] = 1.0F;
    desc.bounding_box_max[2] = 0.0F;

    std::vector<std::shared_ptr<data::Mesh>> lods;
    lods.push_back(std::shared_ptr<data::Mesh>(std::move(mesh)));
    return std::make_shared<GeometryAsset>(
      data::AssetKey {}, desc, std::move(lods));
  }

  auto BuildTestMaterial(const data::AssetKey& key)
    -> std::shared_ptr<data::MaterialAsset>
  {
    auto desc = data::pak::render::MaterialAssetDesc {};
    desc.header.asset_type = static_cast<uint8_t>(data::AssetType::kMaterial);
    return std::make_shared<data::MaterialAsset>(key, desc);
  }

  auto FindNodeByName(scene::Scene& scene, std::string_view name)
    -> std::optional<scene::SceneNode>
  {
    auto roots = scene.GetRootNodes();
    std::vector<scene::SceneNode> stack {};
    stack.reserve(roots.size());
    for (auto& root : roots) {
      stack.push_back(root);
    }

    while (!stack.empty()) {
      auto node = stack.back();
      stack.pop_back();
      if (!node.IsAlive()) {
        continue;
      }
      if (node.GetName() == name) {
        return node;
      }
      auto child = node.GetFirstChild();
      while (child.has_value()) {
        stack.push_back(*child);
        child = child->GetNextSibling();
      }
    }

    return std::nullopt;
  }

  //! Has the scenes, geometries and materials that a test gives it.
  class SceneLoaderTestAssetLoader final
    : public content::testing::StubAssetLoader {
  public:
    using StubAssetLoader::GetGeometryAsset;
    using StubAssetLoader::GetMaterialAsset;
    using StubAssetLoader::StartLoadScene;

    auto PutScene(const data::AssetKey& key,
      std::shared_ptr<data::SceneAsset> scene) -> void
    {
      scenes_.insert_or_assign(key, std::move(scene));
    }

    auto PutGeometry(const data::AssetKey& key,
      std::shared_ptr<data::GeometryAsset> geometry) -> void
    {
      geometries_.insert_or_assign(key, std::move(geometry));
    }

    auto PutMaterial(const data::AssetKey& key,
      std::shared_ptr<data::MaterialAsset> material) -> void
    {
      materials_.insert_or_assign(key, std::move(material));
    }

    void StartLoadScene(
      const data::AssetKey& key, SceneCallback on_complete) override
    {
      const auto it = scenes_.find(key);
      on_complete(it == scenes_.end() ? nullptr : it->second);
    }

    [[nodiscard]] auto GetGeometryAsset(
      const data::AssetKey& key, const data::Asset& /*context_asset*/)
      -> std::shared_ptr<data::GeometryAsset> override
    {
      const auto it = geometries_.find(key);
      return it == geometries_.end() ? nullptr : it->second;
    }

    [[nodiscard]] auto GetMaterialAsset(
      const data::AssetKey& key, const data::Asset& /*context_asset*/)
      -> std::shared_ptr<data::MaterialAsset> override
    {
      const auto it = materials_.find(key);
      return it == materials_.end() ? nullptr : it->second;
    }

  private:
    std::unordered_map<data::AssetKey, std::shared_ptr<data::SceneAsset>>
      scenes_;
    std::unordered_map<data::AssetKey, std::shared_ptr<data::GeometryAsset>>
      geometries_;
    std::unordered_map<data::AssetKey, std::shared_ptr<data::MaterialAsset>>
      materials_;
  };

  auto MakeService(content::IAssetLoader& loader)
    -> std::shared_ptr<SceneLoaderService>
  {
    return std::make_shared<SceneLoaderService>(loader, kViewportExtent,
      std::filesystem::path {}, nullptr,
      PathFinder(std::make_shared<const PathFinderConfig>(),
        std::filesystem::current_path()));
  }

  auto BuildScene(SceneLoaderService& service, scene::Scene& runtime_scene,
    std::shared_ptr<const data::SceneAsset> asset) -> void
  {
    co::testing::TestEventLoop loop;
    co::Run(loop, service.BuildSceneAsync(runtime_scene, std::move(asset)));
  }

  auto SceneKey() -> data::AssetKey
  {
    return data::AssetKey::FromVirtualPath("/Game/Tests/SceneLoader/a.oscene");
  }

} // namespace

//=== Loading a scene ===----------------------------------------------------//

NOLINT_TEST(SceneLoaderServiceLoadTest, LoadsAScene)
{
  auto loader = SceneLoaderTestAssetLoader {};
  loader.PutScene(SceneKey(), MinimalScene(1U).Build(SceneKey()));
  auto service = MakeService(loader);

  service->StartLoad(SceneKey());

  ASSERT_TRUE(service->IsReady());
  const auto result = service->GetResult();
  EXPECT_EQ(result.scene_key, SceneKey());
  EXPECT_THAT(result.asset, ::testing::NotNull());
}

NOLINT_TEST(SceneLoaderServiceLoadTest, FailsWithoutTheScene)
{
  auto loader = SceneLoaderTestAssetLoader {};
  auto service = MakeService(loader);

  service->StartLoad(SceneKey());

  EXPECT_TRUE(service->IsFailed());
  EXPECT_FALSE(service->IsReady());
}

//=== Building the runtime scene ===-----------------------------------------//

//! Each node flag keeps its cooked source mode: an inherited flag follows its
//! parent, a local one keeps its own value.
NOLINT_TEST(SceneLoaderServiceBuildTest, KeepsEachNodeFlagSourceMode)
{
  using scene::SceneNodeFlags;
  constexpr auto kInheritable = std::array {
    SceneNodeFlags::kVisible,
    SceneNodeFlags::kCastsShadows,
    SceneNodeFlags::kReceivesShadows,
  };
  auto loader = SceneLoaderTestAssetLoader {};
  const auto asset = SceneWithFlagModes().Build(SceneKey());
  loader.PutScene(SceneKey(), asset);
  auto service = MakeService(loader);
  auto runtime_scene = std::make_shared<scene::Scene>("FlagsHydration");

  BuildScene(*service, *runtime_scene, asset);
  runtime_scene->Update();

  auto root = FindNodeByName(*runtime_scene, "Root");
  auto inherited = FindNodeByName(*runtime_scene, "Inherited");
  auto local = FindNodeByName(*runtime_scene, "Local");
  if (!root.has_value() || !inherited.has_value() || !local.has_value()) {
    FAIL() << "the built scene lacks a cooked node";
  }
  auto inherited_flags = inherited->GetFlags().Get();
  auto local_flags = local->GetFlags().Get();
  if (!inherited_flags.has_value() || !local_flags.has_value()) {
    FAIL() << "a built node has no flags";
  }
  for (const auto flag : kInheritable) {
    EXPECT_TRUE(inherited_flags->IsInherited(flag));
    EXPECT_FALSE(inherited_flags->GetEffectiveValue(flag));
  }
  EXPECT_FALSE(local_flags->IsInherited(SceneNodeFlags::kVisible));
  EXPECT_TRUE(local_flags->GetEffectiveValue(SceneNodeFlags::kVisible));
  EXPECT_FALSE(local_flags->IsInherited(SceneNodeFlags::kCastsShadows));
  EXPECT_FALSE(local_flags->GetEffectiveValue(SceneNodeFlags::kCastsShadows));
  EXPECT_TRUE(local_flags->IsInherited(SceneNodeFlags::kReceivesShadows));

  for (const auto flag : kInheritable) {
    ASSERT_TRUE(root->GetFlags().SetLocalValue(flag, true));
  }
  runtime_scene->Update();
  inherited_flags = inherited->GetFlags().Get();
  local_flags = local->GetFlags().Get();
  ASSERT_HAS_VALUE(inherited_flags);
  ASSERT_HAS_VALUE(local_flags);

  for (const auto flag : kInheritable) {
    EXPECT_TRUE(inherited_flags->GetEffectiveValue(flag));
  }
  EXPECT_FALSE(local_flags->GetEffectiveValue(SceneNodeFlags::kCastsShadows));
  EXPECT_TRUE(local_flags->GetEffectiveValue(SceneNodeFlags::kReceivesShadows));
}

//! A directional light gets its cooked shadow, atmosphere and cascade
//! settings.
NOLINT_TEST(SceneLoaderServiceBuildTest, BuildsADirectionalLightFromItsRecord)
{
  auto loader = SceneLoaderTestAssetLoader {};
  auto scene_asset = SceneWithDirectionalLight().Build(SceneKey());
  loader.PutScene(SceneKey(), scene_asset);
  auto service = MakeService(loader);
  auto runtime_scene
    = std::make_shared<scene::Scene>("DemoShell.DirectionalCsmHydration");

  BuildScene(*service, *runtime_scene, scene_asset);

  auto sun_node = FindNodeByName(*runtime_scene, "SunNode");
  if (!sun_node.has_value()) {
    FAIL() << "the built scene lacks the sun node";
  }
  auto light = sun_node->GetLightAs<scene::DirectionalLight>();
  if (!light.has_value()) {
    FAIL() << "the sun node has no directional light";
  }
  const auto& sun = light->get();
  EXPECT_TRUE(sun.Common().casts_shadows);
  EXPECT_FLOAT_EQ(sun.Common().shadow.bias, kSunShadowBias);
  EXPECT_FLOAT_EQ(sun.Common().shadow.normal_bias, kSunShadowNormalBias);
  EXPECT_EQ(sun.GetAtmosphereLightSlot(), scene::AtmosphereLightSlot::kPrimary);
  EXPECT_FLOAT_EQ(sun.GetIntensityLux(), kSunIntensityLux);
  const auto& csm = sun.CascadedShadows();
  EXPECT_EQ(csm.cascade_count, kSunCascadeDistances.size());
  EXPECT_EQ(csm.split_mode, scene::DirectionalCsmSplitMode::kManualDistances);
  EXPECT_FLOAT_EQ(csm.max_shadow_distance, kSunMaxShadowDistance);
  EXPECT_THAT(csm.cascade_distances,
    ::testing::Pointwise(::testing::FloatEq(), kSunCascadeDistances));
  EXPECT_FLOAT_EQ(csm.distribution_exponent, kSunDistributionExponent);
  EXPECT_FLOAT_EQ(csm.transition_fraction, kSunTransitionFraction);
  EXPECT_FLOAT_EQ(csm.distance_fadeout_fraction, kSunFadeoutFraction);
}

//! A local fog volume gets every cooked fog value.
NOLINT_TEST(SceneLoaderServiceBuildTest, BuildsALocalFogVolumeFromItsRecord)
{
  auto loader = SceneLoaderTestAssetLoader {};
  auto scene_asset = SceneWithLocalFog().Build(SceneKey());
  loader.PutScene(SceneKey(), scene_asset);
  auto service = MakeService(loader);
  auto runtime_scene
    = std::make_shared<scene::Scene>("DemoShell.LocalFogHydration");

  BuildScene(*service, *runtime_scene, scene_asset);

  auto fog_node = FindNodeByName(*runtime_scene, "FogNode");
  if (!fog_node.has_value()) {
    FAIL() << "the built scene lacks the fog node";
  }
  const auto impl = fog_node->GetImpl();
  if (!impl.has_value()) {
    FAIL() << "the fog node has no implementation";
  }
  ASSERT_TRUE(impl->get().HasComponent<scene::environment::LocalFogVolume>());
  const auto& local_fog
    = impl->get().GetComponent<scene::environment::LocalFogVolume>();
  EXPECT_TRUE(local_fog.IsEnabled());
  EXPECT_FLOAT_EQ(local_fog.GetRadialFogExtinction(), kFogRadialExtinction);
  EXPECT_FLOAT_EQ(local_fog.GetHeightFogExtinction(), kFogHeightExtinction);
  EXPECT_FLOAT_EQ(local_fog.GetHeightFogFalloff(), kFogHeightFalloff);
  EXPECT_FLOAT_EQ(local_fog.GetHeightFogOffset(), kFogHeightOffset);
  EXPECT_FLOAT_EQ(local_fog.GetFogPhaseG(), kFogPhaseG);
  EXPECT_EQ(local_fog.GetFogAlbedo(),
    glm::vec3(kFogAlbedo.at(0), kFogAlbedo.at(1), kFogAlbedo.at(2)));
  EXPECT_EQ(local_fog.GetFogEmissive(),
    glm::vec3(kFogEmissive.at(0), kFogEmissive.at(1), kFogEmissive.at(2)));
  EXPECT_EQ(local_fog.GetSortPriority(), kFogSortPriority);
}

//! A surface material override replaces the geometry's own material.
NOLINT_TEST(SceneLoaderServiceBuildTest, AppliesASurfaceMaterialOverride)
{
  auto loader = SceneLoaderTestAssetLoader {};
  const auto geometry_key
    = data::AssetKey::FromVirtualPath("/Game/Tests/SceneLoader/cube.ogeo");
  const auto material_key
    = data::AssetKey::FromVirtualPath("/Game/Tests/SceneLoader/override.omat");
  auto override_material = BuildTestMaterial(material_key);
  auto geometry
    = BuildSingleSubmeshGeometry(data::MaterialAsset::CreateDefault());
  auto scene_asset = SceneWithRenderableMaterialOverride(
    { .geometry = geometry_key, .material = material_key }, *geometry)
                       .Build(SceneKey());
  loader.PutScene(SceneKey(), scene_asset);
  loader.PutGeometry(geometry_key, geometry);
  loader.PutMaterial(material_key, override_material);
  auto service = MakeService(loader);
  auto runtime_scene
    = std::make_shared<scene::Scene>("DemoShell.RenderableOverride");

  BuildScene(*service, *runtime_scene, scene_asset);

  auto mesh_node = FindNodeByName(*runtime_scene, "MeshNode");
  if (!mesh_node.has_value()) {
    FAIL() << "the built scene lacks the mesh node";
  }
  auto renderable = mesh_node->GetRenderable();
  ASSERT_TRUE(renderable.HasGeometry());
  EXPECT_EQ(renderable.ResolveSubmeshMaterial(
              data::LodIndex { 0U }, data::SubmeshIndex { 0U }),
    override_material);
}

} // namespace oxygen::examples::testing
