//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>

#include <Oxygen/Content/ContentLoadError.h>
#include <Oxygen/Content/Loaders/InputActionLoader.h>
#include <Oxygen/Content/Loaders/InputMappingContextLoader.h>
#include <Oxygen/Content/Loaders/PhysicsAssetLoader.h>
#include <Oxygen/Cooker/testing/AssetDescriptors.h>
#include <Oxygen/Cooker/testing/ProductLoad.h>
#include <Oxygen/Cooker/testing/ProductRefusal.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/CookedFormatError.h>
#include <Oxygen/Data/PakFormat_input.h>
#include <Oxygen/Data/PakFormat_physics.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::content::ContentLoadFailure;
using oxygen::cooker::testing::BuildRefusal;
using oxygen::cooker::testing::CollisionShapeDescriptor;
using oxygen::cooker::testing::CompoundShapeDescriptor;
using oxygen::cooker::testing::DescriptorRefused;
using oxygen::cooker::testing::InputActionDescriptor;
using oxygen::cooker::testing::InputContextBuilder;
using oxygen::cooker::testing::LoadDescriptor;
using oxygen::cooker::testing::PhysicsMaterialDescriptor;
using oxygen::data::CookedDefect;
namespace data = oxygen::data;
namespace input = oxygen::data::pak::input;
namespace loaders = oxygen::content::loaders;
namespace physics = oxygen::data::pak::physics;

using Code = DescriptorRefused::Code;

auto Key(const char* path) -> data::AssetKey
{
  return data::AssetKey::FromVirtualPath(path);
}

//! A physics material reads back with its values and references nothing.
NOLINT_TEST(AssetDescriptorsTest, PhysicsMaterialReadsBackItsValues)
{
  const auto material
    = PhysicsMaterialDescriptor("Ice", { .static_friction = 0.05F });

  const auto read = LoadDescriptor(material.bytes, material.references,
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
  const auto read = LoadDescriptor(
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
  const auto read = LoadDescriptor(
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

  const auto read = LoadDescriptor(
    action.bytes, action.references, loaders::LoadInputActionAsset);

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
  const auto read = LoadDescriptor(
    context.Bytes(), references, loaders::LoadInputMappingContextAsset);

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
  const auto read = LoadDescriptor(
    context.Bytes(), references, loaders::LoadInputMappingContextAsset);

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

} // namespace
