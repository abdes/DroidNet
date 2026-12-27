//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <string>

#include "MultiView/SampleScene.h"
#include "MultiView/Shapes.h"
#include "MultiView/Weather.h"
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Core/Transforms/NodeFrame.h>
#include <Oxygen/Data/MaterialDomain.h>
#include <Oxygen/Data/ProceduralMeshes.h>
#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Light/SpotLight.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/Flags.h>

namespace oxygen::examples::multiview {

SampleScene::SampleScene(scene::Scene& scene)
  : scene_(&scene)
  , weather_(scene, { -1.75F, -0.25F, 0.3F })
{
  constexpr auto kSegments = 16U;
  AddShape({
    .name = "Sphere",
    .geometry = MakeGeometry("Sphere", { data::MakeSphereMeshAsset(32U, 32U) },
      MakeSolidColorMaterial("Sphere", { 0.2F, 0.7F, 0.3F, 1.0F })),
    .position = { -2.0F, 1.0F, 0.0F },
  });
  cube_ = AddShape({
    .name = "Cube",
    .geometry = MakeGeometry("Cube", { data::MakeCubeMeshAsset() },
      MakeSolidColorMaterial("Cube", { 0.7F, 0.7F, 0.7F, 1.0F })),
    .position = { 1.0F, -1.0F, 0.0F },
  });
  cylinder_ = AddShape({
    .name = "Cylinder",
    .geometry
    = MakeGeometry("Cylinder", { data::MakeCylinderMeshAsset(kSegments) },
      MakeSolidColorMaterial("Cylinder", { 0.4F, 0.4F, 0.9F, 1.0F })),
    .position = { -0.5F, -0.5F, 0.0F },
    .angles = { 30.0F, 45.0F, 0.0F },
  });
  cone_ = AddShape({
    .name = "Cone",
    .geometry = MakeGeometry("Cone", { data::MakeConeMeshAsset(kSegments) },
      MakeSolidColorMaterial("Cone", { 0.9F, 0.4F, 0.4F, 1.0F })),
    .position = { -2.5F, -0.5F, 0.0F },
    .angles = { 30.0F, 20.0F, 0.0F },
  });
  AddGround();
  AddLocalLights();
}

auto SampleScene::AddShape(const Shape& shape) -> scene::SceneNode
{
  auto node = scene_->CreateNode(shape.name);
  node.GetRenderable().SetGeometry(shape.geometry);
  node.GetTransform().SetLocalPosition(shape.position);
  node.GetTransform().SetLocalRotation(
    glm::quat { glm::radians(shape.angles) });
  return node;
}

auto SampleScene::AddGround() -> void
{
  auto ground = scene_->CreateNode("Ground");
  ground.GetRenderable().SetGeometry(
    MakeGeometry("Ground", { data::MakeCubeMeshAsset() },
      MakeSolidColorMaterial("Ground", { 0.18F, 0.18F, 0.18F, 1.0F })));
  ground.GetTransform().SetLocalScale({ 20'000.0F, 20'000.0F, 0.1F });
  ground.GetTransform().SetLocalPosition({ 0.0F, 0.0F, -0.55F });
  // It would only cast one on what is below it.
  auto flags = ground.GetFlags();
  CHECK_F(flags.SetLocalValue(scene::SceneNodeFlags::kCastsShadows, false));
}

auto SampleScene::AddLocalLights() -> void
{
  constexpr auto kSpotPlace = glm::vec3 { 3.0F, 3.0F, 3.0F };
  auto spot = scene_->CreateNode("Spot light");
  CHECK_F(spot.GetLight<scene::SpotLight>().Attach({
    .common = {
      .color_rgb = { 1.0F, 0.98F, 0.95F },
      .casts_shadows = true,
    },
    .range = 250.0F,
    .inner_cone_angle_radians = glm::radians(35.0F),
    .outer_cone_angle_radians = glm::radians(45.0F),
    .source_radius = 0.4F,
    .luminous_flux_lm = 5'000.0F,
  }));
  spot.GetTransform().SetLocalPosition(kSpotPlace);
  spot.GetTransform().SetLocalRotation(
    transforms::LookRotation({ .forward = kMiddle - kSpotPlace }));

  auto point = scene_->CreateNode("Point light");
  CHECK_F(point.GetLight<scene::PointLight>().Attach({
    .common = {
      .color_rgb = { 0.7F, 0.85F, 1.0F },
      .casts_shadows = true,
    },
    .range = 300.0F,
    .source_radius = 0.2F,
    .luminous_flux_lm = 2'000.0F,
  }));
  point.GetTransform().SetLocalPosition({ -2.0F, 2.0F, 2.0F });
}

auto SampleScene::MixMaterials() -> void
{
  // As bright as what the sun lights.
  constexpr auto kGlow = 4'096.0F;
  Repaint(cube_,
    MakeSolidColorMaterial("Shining", { 0.7F, 0.65F, 0.5F, 1.0F },
      data::MaterialDomain::kOpaque, true, kGlow));
  Repaint(cylinder_,
    MakeSolidColorMaterial("Clear", { 0.3F, 0.4F, 0.9F, 0.5F },
      data::MaterialDomain::kAlphaBlended));
  Repaint(cone_,
    MakeSolidColorMaterial(
      "Mask", { 0.9F, 0.4F, 0.4F, 0.8F }, data::MaterialDomain::kMasked));
}

} // namespace oxygen::examples::multiview
