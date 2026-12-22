//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <Oxygen/Content/Loaders/InputActionLoader.h>
#include <Oxygen/Content/Loaders/InputMappingContextLoader.h>
#include <Oxygen/Content/Loaders/PhysicsAssetLoader.h>
#include <Oxygen/Cooker/Import/Internal/AssetReferenceBuilder.h>
#include <Oxygen/Cooker/testing/AssetDescriptors.h>
#include <Oxygen/Cooker/testing/Descriptors.h>
#include <Oxygen/Cooker/testing/ProductLoad.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/CollisionShapeEncoder.h>
#include <Oxygen/Data/DescriptorHash.h>
#include <Oxygen/Data/InputActionEncoder.h>
#include <Oxygen/Data/InputMappingContextEncoder.h>
#include <Oxygen/Data/PakFormat_input.h>
#include <Oxygen/Data/PakFormat_physics.h>
#include <Oxygen/Data/PhysicsMaterialEncoder.h>

namespace oxygen::cooker::testing {

namespace {

  namespace input = data::pak::input;
  namespace physics = data::pak::physics;

  //! `bytes` with the hash a cook stamps when it stores them.
  auto Stamped(std::vector<std::byte> bytes) -> std::vector<std::byte>
  {
    data::StampDescriptorHash(bytes);
    return bytes;
  }

  //! The descriptor of the shape `record` named `name` with `children`, and
  //! its references: its material, its cooked payload, and that of each child.
  auto ShapeDescriptor(const std::string_view name,
    const physics::CollisionShapeAssetDesc& record,
    const std::span<const physics::CompoundShapeChildDesc> children)
    -> DescriptorFixture
  {
    auto content = data::CollisionShapeContent {
      .record = record,
      .strings = {},
      .children = { children.begin(), children.end() },
    };
    content.record.header.name_offset = content.strings.Add(name);
    auto references = content::import::AssetReferenceBuilder {};
    references.AddAsset(
      record.material_asset_key, data::AssetType::kPhysicsMaterial);
    references.AddPhysicsResource(record.cooked_shape_ref.payload_asset_key);
    for (const auto& child : children) {
      references.AddPhysicsResource(child.payload_asset_key);
    }
    auto fixture = DescriptorFixture {
      .bytes = Stamped(data::EncodeCollisionShape(content)),
      .references = std::move(references).Build(),
    };
    detail::CheckWithLoader("collision shape '" + std::string(name) + "'",
      fixture.bytes, fixture.references,
      content::loaders::LoadCollisionShapeDescriptor);
    return fixture;
  }

} // namespace

auto PhysicsMaterialDescriptor(const std::string_view name,
  const physics::PhysicsMaterialAssetDesc record) -> DescriptorFixture
{
  auto content = data::PhysicsMaterialContent {
    .record = record,
    .strings = {},
  };
  content.record.header.name_offset = content.strings.Add(name);
  auto fixture = DescriptorFixture {
    .bytes = Stamped(data::EncodePhysicsMaterial(content)),
    .references = {},
  };
  detail::CheckWithLoader("physics material '" + std::string(name) + "'",
    fixture.bytes, fixture.references,
    content::loaders::LoadPhysicsMaterialDescriptor);
  return fixture;
}

auto CollisionShapeDescriptor(const std::string_view name,
  const physics::CollisionShapeAssetDesc record) -> DescriptorFixture
{
  if (record.shape_type == physics::ShapeType::kCompound) {
    throw std::invalid_argument("the collision shape '" + std::string(name)
      + "' is a compound, which CompoundShapeDescriptor builds");
  }
  return ShapeDescriptor(name, record, {});
}

auto CompoundShapeDescriptor(const std::string_view name,
  physics::CollisionShapeAssetDesc record,
  const std::span<const physics::CompoundShapeChildDesc> children)
  -> DescriptorFixture
{
  record.shape_type = physics::ShapeType::kCompound;
  return ShapeDescriptor(name, record, children);
}

auto InputActionDescriptor(const std::string_view name,
  const input::InputActionAssetDesc record) -> DescriptorFixture
{
  auto content = data::InputActionContent { .record = record, .strings = {} };
  content.record.header.name_offset = content.strings.Add(name);
  auto fixture = DescriptorFixture {
    .bytes = Stamped(data::EncodeInputAction(content)),
    .references = {},
  };
  detail::CheckWithLoader("input action '" + std::string(name) + "'",
    fixture.bytes, fixture.references, content::loaders::LoadInputActionAsset);
  return fixture;
}

InputContextBuilder::InputContextBuilder(
  const std::string_view name, const input::InputMappingContextAssetDesc record)
  : name_(name)
  , record_(record)
{
}

auto InputContextBuilder::Mapping(const data::AssetKey& action,
  const std::string_view slot, std::vector<input::InputTriggerRecord> triggers,
  input::InputActionMappingRecord record) -> InputContextBuilder&
{
  record.action_asset_key = action;
  record.trigger_start_index = static_cast<uint32_t>(triggers_.size());
  record.trigger_count = static_cast<uint32_t>(triggers.size());
  triggers_.insert(triggers_.end(), triggers.begin(), triggers.end());
  mappings_.push_back({ .record = record, .slot = std::string(slot) });
  return *this;
}

auto InputContextBuilder::Combo(const data::AssetKey& action,
  const std::string_view slot, std::vector<input::InputTriggerAuxRecord> steps,
  input::InputTriggerRecord trigger) -> InputContextBuilder&
{
  trigger.type = input::InputTriggerType::kCombo;
  trigger.aux_start_index = static_cast<uint32_t>(steps_.size());
  trigger.aux_count = static_cast<uint32_t>(steps.size());
  steps_.insert(steps_.end(), steps.begin(), steps.end());
  return Mapping(action, slot, { trigger });
}

auto InputContextBuilder::Bytes() const -> std::vector<std::byte>
{
  auto content = data::InputMappingContextContent {
    .record = record_,
    .strings = {},
    .mappings = {},
    .triggers = triggers_,
    .trigger_aux = steps_,
  };
  content.record.header.name_offset = content.strings.Add(name_);
  for (const auto& mapped : mappings_) {
    auto& mapping = content.mappings.emplace_back(mapped.record);
    mapping.slot_name_offset = content.strings.Add(mapped.slot);
  }
  auto bytes = Stamped(data::EncodeInputMappingContext(content));
  detail::CheckWithLoader("input mapping context '" + name_ + "'", bytes,
    References(), content::loaders::LoadInputMappingContextAsset);
  return bytes;
}

auto InputContextBuilder::References() const -> data::AssetReferences
{
  auto references = content::import::AssetReferenceBuilder {};
  for (const auto& mapped : mappings_) {
    references.AddAsset(
      mapped.record.action_asset_key, data::AssetType::kInputAction);
  }
  for (const auto& trigger : triggers_) {
    references.AddAsset(
      trigger.linked_action_asset_key, data::AssetType::kInputAction);
  }
  for (const auto& step : steps_) {
    references.AddAsset(step.action_asset_key, data::AssetType::kInputAction);
  }
  return std::move(references).Build();
}

} // namespace oxygen::cooker::testing
