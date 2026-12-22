//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <vector>

#include <glm/common.hpp>
#include <glm/vec3.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Content/ContentLoadError.h>
#include <Oxygen/Content/LoaderContext.h>
#include <Oxygen/Content/Loaders/GeometryLoader.h>
#include <Oxygen/Content/Loaders/InputActionLoader.h>
#include <Oxygen/Content/Loaders/InputMappingContextLoader.h>
#include <Oxygen/Content/Loaders/MaterialLoader.h>
#include <Oxygen/Content/Loaders/PhysicsAssetLoader.h>
#include <Oxygen/Cooker/testing/AssetDescriptors.h>
#include <Oxygen/Cooker/testing/GeometryBuilder.h>
#include <Oxygen/Cooker/testing/MaterialBuilder.h>
#include <Oxygen/Cooker/testing/ProductRefusal.h>
#include <Oxygen/Core/Meta/Data/ResourceIndex.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Core/Types/ShaderType.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/CookedFormatError.h>
#include <Oxygen/Data/PakFormat_geometry.h>
#include <Oxygen/Data/PakFormat_input.h>
#include <Oxygen/Data/PakFormat_physics.h>
#include <Oxygen/Data/PakFormat_render.h>
#include <Oxygen/Data/ProceduralMeshes.h>
#include <Oxygen/Data/SurfaceId.h>
#include <Oxygen/Data/SurfaceInventory.h>
#include <Oxygen/Serio/MemoryStream.h>
#include <Oxygen/Serio/Reader.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::content::ContentLoadFailure;
using oxygen::cooker::testing::CollisionShapeDescriptor;
using oxygen::cooker::testing::CompoundShapeDescriptor;
using oxygen::cooker::testing::DescriptorRefused;
using oxygen::cooker::testing::GeometryBuilder;
using oxygen::cooker::testing::InputActionDescriptor;
using oxygen::cooker::testing::InputContextBuilder;
using oxygen::cooker::testing::MaterialBuilder;
using oxygen::cooker::testing::PhysicsMaterialDescriptor;
using oxygen::data::CookedDefect;
namespace data = oxygen::data;
namespace input = oxygen::data::pak::input;
namespace loaders = oxygen::content::loaders;
namespace physics = oxygen::data::pak::physics;
namespace render = oxygen::data::pak::render;

auto Key(const char* path) -> data::AssetKey
{
  return data::AssetKey::FromVirtualPath(path);
}

//! What the product loader `load` reads from `bytes`, checking that
//! `references` are the ones the descriptor uses.
template <typename Load>
auto Read(const std::span<const std::byte> bytes,
  const data::AssetReferences& references, Load load)
{
  auto stream = oxygen::serio::ReadOnlyMemoryStream { bytes };
  auto reader = oxygen::serio::Reader<oxygen::serio::ReadOnlyMemoryStream> {
    stream,
  };
  return load(oxygen::content::LoaderContext {
    .current_asset_key = {},
    .desc_reader = &reader,
    .asset_references = oxygen::observer_ptr { &references },
    .work_offline = true,
    .parse_only = true,
  });
}

//! The code the product refuses what `build` builds with; none when it
//! builds. Any other exception fails the test.
auto BuildRefusal(const auto& build) -> std::optional<DescriptorRefused::Code>
{
  try {
    static_cast<void>(build());
  } catch (const DescriptorRefused& refused) {
    return refused.Reason();
  }
  return std::nullopt;
}

//! The code of a defect of the format.
auto Code(const data::CookedDefect defect) -> DescriptorRefused::Code
{
  return defect;
}

//! The code of a rule of the engine.
auto Code(const ContentLoadFailure failure) -> DescriptorRefused::Code
{
  return failure;
}

//! A physics material reads back with its values and references nothing.
NOLINT_TEST(AssetDescriptorsTest, PhysicsMaterialReadsBackItsValues)
{
  const auto material
    = PhysicsMaterialDescriptor("Ice", { .static_friction = 0.05F });

  const auto read = Read(material.bytes, material.references,
    loaders::LoadPhysicsMaterialDescriptor);

  EXPECT_FLOAT_EQ(read.static_friction, 0.05F);
  EXPECT_TRUE(material.references.Keys().empty());
}

//! The loader accepts any values of a physics material, so the builder
//! refuses only a name no descriptor can hold.
NOLINT_TEST(AssetDescriptorsTest, PhysicsMaterialWithAMalformedNameIsRefused)
{
  EXPECT_THROW(static_cast<void>(PhysicsMaterialDescriptor("\xFF")),
    std::invalid_argument);
}

//! A collision shape references its material and its cooked payload, as the
//! collision shape cook records them.
NOLINT_TEST(AssetDescriptorsTest, CollisionShapeReferencesItsMaterialAndPayload)
{
  auto record = physics::CollisionShapeAssetDesc {};
  record.shape_type = physics::ShapeType::kConvexHull;
  record.material_asset_key = Key("/Game/Wood.opmat");
  record.cooked_shape_ref = {
    .payload_asset_key = Key("/Game/Crate.ophys"),
    .payload_type = physics::ShapePayloadType::kConvex,
  };

  const auto shape = CollisionShapeDescriptor("Crate", record);
  const auto read = Read(
    shape.bytes, shape.references, loaders::LoadCollisionShapeDescriptor);

  EXPECT_EQ(read.descriptor.material_asset_key, Key("/Game/Wood.opmat"));
  EXPECT_TRUE(read.children.empty());
  EXPECT_EQ(shape.references.Keys().size(), 2U);
}

//! A compound child of a payload kind, `type` with the payload `payload`.
auto Child(const physics::ShapeType type,
  const oxygen::data::AssetKey& payload = {}) -> physics::CompoundShapeChildDesc
{
  auto child = physics::CompoundShapeChildDesc {};
  child.shape_type = static_cast<uint32_t>(type);
  child.radius = 0.5F;
  child.payload_asset_key = payload;
  return child;
}

auto CompoundRecord() -> physics::CollisionShapeAssetDesc
{
  auto record = physics::CollisionShapeAssetDesc {};
  record.material_asset_key = Key("/Game/Wood.opmat");
  return record;
}

//! A compound reads back with its children, and references the cooked
//! payload of each child that has one.
NOLINT_TEST(AssetDescriptorsTest, CompoundShapeReadsBackItsChildren)
{
  const auto children = std::array {
    Child(physics::ShapeType::kConvexHull, Key("/Game/Rock.ophys")),
    Child(physics::ShapeType::kSphere),
  };

  const auto shape
    = CompoundShapeDescriptor("Pile", CompoundRecord(), children);
  const auto read = Read(
    shape.bytes, shape.references, loaders::LoadCollisionShapeDescriptor);

  ASSERT_EQ(read.children.size(), 2U);
  EXPECT_EQ(read.children[0].payload_asset_key, Key("/Game/Rock.ophys"));
  EXPECT_FLOAT_EQ(read.children[1].radius, 0.5F);
  EXPECT_EQ(shape.references.Keys().size(), 2U);
}

//! The loader refuses a compound without children, a child of no shape kind
//! or of the compound kind, and a child whose payload is not its kind's.
NOLINT_TEST(AssetDescriptorsTest, CompoundShapeDefectsAreRefused)
{
  using physics::ShapeType;
  const auto refusal
    = [](const std::span<const physics::CompoundShapeChildDesc> children)
    -> std::optional<DescriptorRefused::Code> {
    return BuildRefusal([children] -> auto {
      return CompoundShapeDescriptor("Pile", CompoundRecord(), children);
    });
  };

  EXPECT_EQ(refusal({}), Code(CookedDefect::kInconsistent));
  EXPECT_EQ(refusal(std::array { Child(ShapeType::kCompound) }),
    Code(CookedDefect::kInvalidValue));
  EXPECT_EQ(refusal(std::array { Child(ShapeType::kInvalid) }),
    Code(CookedDefect::kInvalidValue));
  EXPECT_EQ(refusal(std::array { Child(ShapeType::kConvexHull) }),
    Code(CookedDefect::kInconsistent));
  EXPECT_EQ(
    refusal(std::array { Child(ShapeType::kSphere, Key("/Game/Stray.ophys")) }),
    Code(CookedDefect::kInconsistent));
}

//! A shape the product refuses, such as one without a material or with the
//! payload of another kind, fails where it is built.
NOLINT_TEST(AssetDescriptorsTest, CollisionShapeDefectsAreRefused)
{
  auto without_material = physics::CollisionShapeAssetDesc {};
  without_material.shape_type = physics::ShapeType::kSphere;
  auto without_payload = CompoundRecord();
  without_payload.shape_type = physics::ShapeType::kConvexHull;

  EXPECT_EQ(BuildRefusal([&without_material] -> auto {
    return CollisionShapeDescriptor("Ball", without_material);
  }),
    Code(ContentLoadFailure::kContentInvalid));
  EXPECT_EQ(BuildRefusal([&without_payload] -> auto {
    return CollisionShapeDescriptor("Rock", without_payload);
  }),
    Code(CookedDefect::kInconsistent));
}

//! A compound has children, which only `CompoundShapeDescriptor` takes.
NOLINT_TEST(AssetDescriptorsTest, CollisionShapeDoesNotBuildACompound)
{
  auto record = CompoundRecord();
  record.shape_type = physics::ShapeType::kCompound;

  EXPECT_THROW(static_cast<void>(CollisionShapeDescriptor("Pile", record)),
    std::invalid_argument);
}

//! An input action reads back with its flags and references nothing.
NOLINT_TEST(AssetDescriptorsTest, InputActionReadsBackItsFlags)
{
  const auto action = InputActionDescriptor(
    "Jump", { .flags = input::InputActionAssetFlags::kConsumesInput });

  const auto read
    = Read(action.bytes, action.references, loaders::LoadInputActionAsset);

  EXPECT_EQ(read->GetAssetName(), "Jump");
  EXPECT_EQ(read->GetFlags(), input::InputActionAssetFlags::kConsumesInput);
}

//! An action has a value type the format defines, and a name.
NOLINT_TEST(AssetDescriptorsTest, InputActionDefectsAreRefused)
{
  EXPECT_EQ(BuildRefusal([] -> auto {
    return InputActionDescriptor("Jump",
      { .value_type = static_cast<input::InputActionValueType>(0xFFU) });
  }),
    Code(CookedDefect::kInvalidValue));
  EXPECT_EQ(BuildRefusal([] -> auto { return InputActionDescriptor(""); }),
    Code(ContentLoadFailure::kContentInvalid));
}

//! A context's mappings read back with their slots and triggers, and it
//! references every action its mappings and triggers name.
NOLINT_TEST(AssetDescriptorsTest, InputContextReadsBackMappingsAndTriggers)
{
  const auto jump = Key("/Game/Input/Jump.oiact");
  const auto crouch = Key("/Game/Input/Crouch.oiact");
  auto chord = input::InputTriggerRecord {};
  chord.type = input::InputTriggerType::kChord;
  chord.linked_action_asset_key = crouch;
  auto context = InputContextBuilder { "Gameplay" };
  context.Mapping(jump, "Space", { input::InputTriggerRecord {}, chord })
    .Mapping(crouch, "LeftCtrl");

  const auto references = context.References();
  const auto read
    = Read(context.Bytes(), references, loaders::LoadInputMappingContextAsset);

  ASSERT_EQ(read->GetMappings().size(), 2U);
  const auto& first = read->GetMappings().front();
  EXPECT_EQ(first.action_asset_key, jump);
  EXPECT_EQ(read->TryGetString(first.slot_name_offset), "Space");
  EXPECT_EQ(first.trigger_count, 2U);
  EXPECT_EQ(read->GetMappings().back().trigger_start_index, 2U);
  EXPECT_EQ(read->GetTriggers().size(), 2U);
  EXPECT_EQ(references.Keys().size(), 2U);
}

//! A combo reads back as one trigger that names its steps, after those of
//! the combos before it, and the context references each step's action.
NOLINT_TEST(AssetDescriptorsTest, InputContextReadsBackItsCombos)
{
  const auto step = [](const char* action) -> input::InputTriggerAuxRecord {
    auto record = input::InputTriggerAuxRecord {};
    record.action_asset_key = Key(action);
    return record;
  };
  auto context = InputContextBuilder { "Gameplay" };
  context
    .Combo(Key("/Game/Input/Roll.oiact"), "Space",
      { step("/Game/Input/Crouch.oiact") })
    .Combo(Key("/Game/Input/Dash.oiact"), "LeftCtrl",
      { step("/Game/Input/Left.oiact"), step("/Game/Input/Right.oiact") });

  const auto references = context.References();
  const auto read
    = Read(context.Bytes(), references, loaders::LoadInputMappingContextAsset);

  ASSERT_EQ(read->GetTriggers().size(), 2U);
  const auto& dash = read->GetTriggers().back();
  EXPECT_EQ(dash.type, input::InputTriggerType::kCombo);
  EXPECT_EQ(dash.aux_start_index, 1U);
  EXPECT_EQ(dash.aux_count, 2U);
  ASSERT_EQ(read->GetTriggerAuxRecords().size(), 3U);
  EXPECT_EQ(read->GetTriggerAuxRecords().back().action_asset_key,
    Key("/Game/Input/Right.oiact"));
  EXPECT_EQ(references.Keys().size(), 5U);
}

//! A context sets no reserved flag, and maps slots the platform registers.
NOLINT_TEST(AssetDescriptorsTest, InputContextDefectsAreRefused)
{
  const auto flagged = InputContextBuilder {
    "Gameplay",
    { .flags = static_cast<input::InputMappingContextFlags>(1U) },
  };
  auto unknown_slot = InputContextBuilder { "Gameplay" };
  unknown_slot.Mapping(Key("/Game/Input/Jump.oiact"), "NoSuchKey");

  EXPECT_EQ(BuildRefusal([&flagged] -> auto { return flagged.Bytes(); }),
    Code(CookedDefect::kReservedNotZero));
  EXPECT_EQ(
    BuildRefusal([&unknown_slot] -> auto { return unknown_slot.Bytes(); }),
    Code(ContentLoadFailure::kContentInvalid));
}

//! Two slots bound to one texture row share one binding; another source's
//! texture is bound by its key.
NOLINT_TEST(AssetDescriptorsTest, MaterialBindsItsTextures)
{
  constexpr auto kRow = oxygen::ResourceIndexT { 3U };
  const auto external = Key("/Props/Textures/Brick.otex");
  auto material = MaterialBuilder { "Wood" };
  material.Texture(&render::MaterialAssetDesc::base_color_texture, kRow)
    .Texture(&render::MaterialAssetDesc::normal_texture, kRow)
    .ExternalTexture(&render::MaterialAssetDesc::emissive_texture, external);

  const auto references = material.References();
  const auto read
    = Read(material.Bytes(), references, loaders::LoadMaterialAsset);

  EXPECT_EQ(read->GetAssetName(), "Wood");
  EXPECT_EQ(references.Resources().size(), 2U);
}

//! A pixel shader reads back as the material's only stage.
NOLINT_TEST(AssetDescriptorsTest, MaterialReadsBackItsPixelShader)
{
  auto material = MaterialBuilder { "Wood" };
  material.PixelShader("wood.hlsl", "Main", "ALPHA,LOD=2");

  const auto read
    = Read(material.Bytes(), material.References(), loaders::LoadMaterialAsset);

  ASSERT_EQ(read->GetShaders().size(), 1U);
  const auto& shader = read->GetShaders().front();
  EXPECT_EQ(shader.GetShaderType(), oxygen::ShaderType::kPixel);
  EXPECT_EQ(shader.GetSourcePath(), "wood.hlsl");
  EXPECT_EQ(shader.GetEntryPoint(), "Main");
  EXPECT_EQ(shader.GetDefines(), "ALPHA,LOD=2");
}

//! A material has a domain the format defines, and shaders of the shaders
//! directory.
NOLINT_TEST(AssetDescriptorsTest, MaterialDefectsAreRefused)
{
  auto record = MaterialBuilder::Record();
  record.material_domain = 0xFFU;
  const auto of_no_domain = MaterialBuilder { "Wood", record };
  auto outside = MaterialBuilder { "Wood" };
  outside.PixelShader("../wood.hlsl");

  EXPECT_EQ(
    BuildRefusal([&of_no_domain] -> auto { return of_no_domain.Bytes(); }),
    Code(CookedDefect::kInvalidValue));
  EXPECT_EQ(BuildRefusal([&outside] -> auto { return outside.Bytes(); }),
    Code(CookedDefect::kInvalidPath));
}

//! A geometry given no LOD is the procedural unit cube.
NOLINT_TEST(AssetDescriptorsTest, GeometryWithoutLodsIsTheUnitCube)
{
  const auto cube = GeometryBuilder { "Crate" };

  const auto references = cube.References();
  const auto read = Read(cube.Bytes(), references, loaders::LoadGeometryAsset);

  EXPECT_EQ(read->LodCount(), 1U);
  EXPECT_TRUE(references.Resources().empty());
  EXPECT_TRUE(references.Keys().empty());
  // Its bounds are those of the mesh the product generates.
  const auto generated = data::GenerateMeshBuffers("Cube/Mesh", {});
  ASSERT_HAS_VALUE(generated);
  auto low = generated->first.front().position;
  auto high = low;
  for (const auto& vertex : generated->first) {
    low = glm::min(low, vertex.position);
    high = glm::max(high, vertex.position);
  }
  EXPECT_EQ(read->BoundingBoxMin(), low);
  EXPECT_EQ(read->BoundingBoxMax(), high);
}

//! A standard LOD binds its buffer rows and every submesh material.
NOLINT_TEST(AssetDescriptorsTest, GeometryReferencesItsBuffersAndMaterials)
{
  auto geometry = GeometryBuilder { "Chair" };
  const auto lod = geometry.StandardLod(oxygen::ResourceIndexT { 1U },
    oxygen::ResourceIndexT { 2U }, glm::vec3 { -0.5F }, glm::vec3 { 0.5F });
  const auto triangle = data::pak::geometry::MeshViewDesc {
    .first_index = 0U,
    .index_count = 3U,
    .first_vertex = 0U,
    .vertex_count = 3U,
  };
  geometry
    .Submesh(lod, data::SurfaceId::FromStableIdentity("seat"),
      Key("/Props/Wood.omat"), { triangle })
    .Submesh(
      lod, data::SurfaceId::FromStableIdentity("legs"), {}, { triangle });

  const auto references = geometry.References();
  const auto read
    = Read(geometry.Bytes(), references, loaders::LoadGeometryAsset);

  EXPECT_EQ(read->LodCount(), 1U);
  EXPECT_EQ(references.Resources().size(), 2U);
  EXPECT_EQ(references.Keys().size(), 1U);
  // The standard LOD's authored bounds are its submeshes' and the geometry's.
  EXPECT_EQ(read->BoundingBoxMin(), glm::vec3 { -0.5F });
  EXPECT_EQ(read->BoundingBoxMax(), glm::vec3 { 0.5F });
  const auto& seat
    = read->MeshAt(oxygen::data::LodIndex { 0U })->SubMeshes().front();
  EXPECT_EQ(seat.BoundingBoxMin(), glm::vec3 { -0.5F });
  EXPECT_EQ(seat.BoundingBoxMax(), glm::vec3 { 0.5F });
}

//! A geometry reads back with its LOD policy and the defaults of its surfaces:
//! those a test set, or visible and casting shadows.
NOLINT_TEST(AssetDescriptorsTest, GeometryReadsBackItsDefaults)
{
  const auto glass = data::SurfaceId::FromStableIdentity("glass");
  const auto frame = data::SurfaceId::FromStableIdentity("frame");
  auto window = GeometryBuilder { "Window" };
  const auto lod = window.ProceduralLod();
  window.Submesh(lod, glass)
    .Submesh(lod, frame)
    .SurfaceFlags(glass, data::pak::geometry::kSurfaceFlag_Visible)
    .DefaultLodPolicy({ .lod_index = 1U });

  const auto read
    = Read(window.Bytes(), window.References(), loaders::LoadGeometryAsset);

  const auto& policy = read->DefaultLodPolicy();
  ASSERT_HAS_VALUE(policy);
  EXPECT_EQ(policy->type, data::pak::geometry::LodPolicyType::kFixed);
  EXPECT_EQ(policy->lod_index, 1U);
  const auto* const glass_surface = read->FindSurface(glass);
  ASSERT_THAT(glass_surface, ::testing::NotNull());
  EXPECT_EQ(glass_surface->defaults,
    (data::SurfaceDefaults { .visible = true, .casts_shadows = false }));
  const auto* const frame_surface = read->FindSurface(frame);
  ASSERT_THAT(frame_surface, ::testing::NotNull());
  EXPECT_EQ(frame_surface->defaults,
    (data::SurfaceDefaults { .visible = true, .casts_shadows = true }));
}

//! A geometry sets only the surface flags and the LOD policy types the format
//! defines, and its surfaces have an identity.
NOLINT_TEST(AssetDescriptorsTest, GeometryDefectsAreRefused)
{
  const auto surface = data::SurfaceId::FromStableIdentity("crate");
  auto flagged = GeometryBuilder { "Crate" };
  flagged.Submesh(flagged.ProceduralLod(), surface)
    .SurfaceFlags(surface, 1U << 31U);
  auto of_no_policy = GeometryBuilder { "Crate" };
  of_no_policy.DefaultLodPolicy(
    { .type = static_cast<data::pak::geometry::LodPolicyType>(0xFFU) });
  auto nameless = GeometryBuilder { "Crate" };
  nameless.Submesh(nameless.ProceduralLod(), {});

  EXPECT_EQ(BuildRefusal([&flagged] -> auto { return flagged.Bytes(); }),
    Code(CookedDefect::kInvalidValue));
  EXPECT_EQ(
    BuildRefusal([&of_no_policy] -> auto { return of_no_policy.Bytes(); }),
    Code(CookedDefect::kInvalidValue));
  EXPECT_EQ(BuildRefusal([&nameless] -> auto { return nameless.Bytes(); }),
    Code(ContentLoadFailure::kContentInvalid));
}

} // namespace
