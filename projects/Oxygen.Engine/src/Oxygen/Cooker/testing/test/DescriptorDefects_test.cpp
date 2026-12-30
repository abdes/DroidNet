//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <optional>
#include <span>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

#include <glm/vec3.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Sha256.h>
#include <Oxygen/Content/ContentLoadError.h>
#include <Oxygen/Cooker/testing/AssetDescriptors.h>
#include <Oxygen/Cooker/testing/DescriptorDefects.h>
#include <Oxygen/Cooker/testing/Descriptors.h>
#include <Oxygen/Cooker/testing/GeometryBuilder.h>
#include <Oxygen/Cooker/testing/MaterialBuilder.h>
#include <Oxygen/Cooker/testing/PhysicsSidecarBuilder.h>
#include <Oxygen/Cooker/testing/ProductRefusal.h>
#include <Oxygen/Cooker/testing/SceneBuilder.h>
#include <Oxygen/Cooker/testing/ScriptBuilder.h>
#include <Oxygen/Core/Meta/Data/ResourceIndex.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Core/Types/ShaderType.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/ComponentType.h>
#include <Oxygen/Data/CookedFormatError.h>
#include <Oxygen/Data/InputTriggerDuration.h>
#include <Oxygen/Data/PakFormat_core.h>
#include <Oxygen/Data/PakFormat_geometry.h>
#include <Oxygen/Data/PakFormat_input.h>
#include <Oxygen/Data/PakFormat_physics.h>
#include <Oxygen/Data/PakFormat_render.h>
#include <Oxygen/Data/PakFormat_scripting.h>
#include <Oxygen/Data/PakFormat_world.h>
#include <Oxygen/Data/PhysicsSceneAsset.h>
#include <Oxygen/Data/SceneAsset.h>
#include <Oxygen/Data/Schema/Generated.SceneComponents.h>
#include <Oxygen/Data/SurfaceId.h>
#include <Oxygen/Serio/ByteReader.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::content::ContentLoadFailure;
using oxygen::cooker::testing::CollisionShapeDescriptor;
using oxygen::cooker::testing::CollisionShapeRefusal;
using oxygen::cooker::testing::CollisionShapeRuleRefusal;
using oxygen::cooker::testing::CompoundShapeDescriptor;
using oxygen::cooker::testing::ContentHashRefusal;
using oxygen::cooker::testing::DescriptorDefects;
using oxygen::cooker::testing::GeometryBuilder;
using oxygen::cooker::testing::GeometryRefusal;
using oxygen::cooker::testing::GeometryRuleRefusal;
using oxygen::cooker::testing::InputActionDescriptor;
using oxygen::cooker::testing::InputActionRefusal;
using oxygen::cooker::testing::InputContextBuilder;
using oxygen::cooker::testing::InputContextRefusal;
using oxygen::cooker::testing::MaterialBuilder;
using oxygen::cooker::testing::MaterialRefusal;
using oxygen::cooker::testing::PhysicsMaterialDescriptor;
using oxygen::cooker::testing::PhysicsMaterialRefusal;
using oxygen::cooker::testing::PhysicsSidecarBuilder;
using oxygen::cooker::testing::SceneBuilder;
using oxygen::cooker::testing::SceneRefusal;
using oxygen::cooker::testing::ScriptBuilder;
using oxygen::cooker::testing::ScriptRefusal;
using oxygen::cooker::testing::SidecarRefusal;
using oxygen::cooker::testing::SidecarTargetRefusal;
namespace data = oxygen::data;
namespace geometry = oxygen::data::pak::geometry;
namespace input = oxygen::data::pak::input;
namespace world = oxygen::data::pak::world;
namespace physics = oxygen::data::pak::physics;
namespace render = oxygen::data::pak::render;
namespace scripting = oxygen::data::pak::scripting;
using data::CookedDefect;
using data::schema::OverrideId;

//! A FourCC no component type uses: 'XXXX'.
constexpr uint32_t kUnknownComponentType = 0x58585858U;

//! An environment system type the format does not define.
constexpr uint32_t kUnknownEnvironmentType = 0xFFFFU;

//! A version no format has reached.
constexpr uint8_t kUnknownVersion = 0xFFU;

using Bytes = std::vector<std::byte>;

auto Key(const char* path) -> data::AssetKey
{
  return data::AssetKey::FromVirtualPath(path);
}

//! A named damage of a valid descriptor, and the code it is refused with.
struct DefectCase final {
  std::string_view name;
  std::function<void(Bytes&)> damage;
  CookedDefect defect;
};

//! Expects `refusal` to accept `valid`, and to refuse it with the code of
//! each of `cases` once the case damaged it.
auto ExpectRefusals(const Bytes& valid, const auto& refusal,
  const std::vector<DefectCase>& cases) -> void
{
  EXPECT_EQ(refusal(valid), std::nullopt);
  for (const auto& test : cases) {
    SCOPED_TRACE(test.name);
    auto damaged = valid;
    test.damage(damaged);
    EXPECT_EQ(refusal(damaged), test.defect);
  }
}

//! The damage that changes the record `read` reads with `edit` and writes it
//! back with `write`.
template <typename Read, typename Write, typename Edit>
auto Edited(Read read, Write write, Edit edit) -> std::function<void(Bytes&)>
{
  return [read, write, edit](Bytes& bytes) -> void {
    auto record = read(bytes);
    edit(record);
    write(bytes, record);
  };
}

//! The damages of the header and the string table a loader that reads its
//! records in sequence refuses alike, whatever asset it reads: `other` is the
//! type of another asset, and `header_size` the size of what it reads first.
auto LoaderCases(const data::AssetType other, const size_t header_size)
  -> std::vector<DefectCase>
{
  return {
    {
      .name = "truncated",
      .damage = [header_size](Bytes& bytes) -> void {
        DescriptorDefects::Truncate(bytes, header_size - 1U);
      },
      .defect = CookedDefect::kTruncated,
    },
    {
      .name = "asset_type",
      .damage = [other](Bytes& bytes) -> void {
        DescriptorDefects::SetAssetType(bytes, other);
      },
      .defect = CookedDefect::kWrongMagic,
    },
    {
      .name = "version",
      .damage = [](Bytes& bytes) -> void {
        DescriptorDefects::SetVersion(bytes, kUnknownVersion);
      },
      .defect = CookedDefect::kUnsupportedVersion,
    },
    {
      .name = "unterminated_strings",
      .damage = DescriptorDefects::UnterminateStrings,
      .defect = CookedDefect::kInvalidString,
    },
    {
      .name = "no_strings",
      .damage = DescriptorDefects::DropStrings,
      .defect = CookedDefect::kOutOfBounds,
    },
    {
      .name = "name_past_the_strings",
      .damage = DescriptorDefects::PointNamePastTheStrings,
      .defect = CookedDefect::kOutOfBounds,
    },
  };
}

//! `cases` and the damage that separates the string table from the records,
//! which every loader but the input context's refuses.
auto WithSeparateStrings(std::vector<DefectCase> cases)
  -> std::vector<DefectCase>
{
  cases.push_back({
    .name = "separate_strings",
    .damage = DescriptorDefects::SeparateStrings,
    .defect = CookedDefect::kSizeMismatch,
  });
  return cases;
}

//=== Any descriptor ===------------------------------------------------------//

//! The hash defects break only the content hash, which every reader checks
//! before it reads an asset.
NOLINT_TEST(DescriptorDefectsTest, ContentHashDefects)
{
  ExpectRefusals(PhysicsMaterialDescriptor("Wood").bytes, ContentHashRefusal,
    {
      {
        .name = "cleared",
        .damage = DescriptorDefects::ClearContentHash,
        .defect = CookedDefect::kMissingDigest,
      },
      {
        .name = "corrupted",
        .damage = DescriptorDefects::CorruptContentHash,
        .defect = CookedDefect::kDigestMismatch,
      },
    });
}

//! Any other defect records the hash of the damaged bytes, so it breaks only
//! the rule it names.
NOLINT_TEST(DescriptorDefectsTest, OtherDefectsKeepTheContentHash)
{
  const auto valid = PhysicsMaterialDescriptor("Wood").bytes;
  auto cut = valid;
  DescriptorDefects::Truncate(cut, sizeof(data::pak::core::AssetHeader));
  auto separated = valid;
  DescriptorDefects::SeparateStrings(separated);
  auto unterminated = valid;
  DescriptorDefects::UnterminateStrings(unterminated);
  auto renamed = valid;
  DescriptorDefects::ReplaceString(renamed, "Wood", "Iron");

  for (const auto& bytes : { cut, separated, unterminated, renamed }) {
    EXPECT_EQ(ContentHashRefusal(bytes), std::nullopt);
  }
}

//! A replaced string is a whole string of the table, of the same length.
NOLINT_TEST(DescriptorDefectsTest, ReplaceStringTakesAWholeStringOfItsLength)
{
  auto material = PhysicsMaterialDescriptor("Wood").bytes;

  DescriptorDefects::ReplaceString(material, "Wood", "Iron");

  const auto header
    = oxygen::serio::CopyAt<data::pak::core::AssetHeader>(material);
  ASSERT_HAS_VALUE(header);
  EXPECT_EQ(oxygen::cooker::testing::ReadDescriptorString(
              material, header->name_offset),
    "Iron");
  EXPECT_THROW(DescriptorDefects::ReplaceString(material, "Iron", "Steel"),
    std::invalid_argument);
  EXPECT_THROW(DescriptorDefects::ReplaceString(material, "ron", "eel"),
    std::invalid_argument);
}

//! A defect a descriptor cannot take is refused rather than left without
//! effect.
NOLINT_TEST(DescriptorDefectsTest, DefectsThatChangeNothingAreRefused)
{
  auto material = PhysicsMaterialDescriptor("Wood").bytes;
  auto scene = SceneBuilder { "Main" };
  scene.Node("root");
  auto scene_bytes = scene.Bytes();
  const auto size = material.size();

  EXPECT_THROW(
    DescriptorDefects::Truncate(material, size), std::invalid_argument);
  EXPECT_THROW(
    DescriptorDefects::SeparateStrings(scene_bytes), std::invalid_argument);
  DescriptorDefects::DropStrings(material);
  EXPECT_THROW(
    DescriptorDefects::UnterminateStrings(material), std::invalid_argument);
}

//=== Scenes ===--------------------------------------------------------------//

//! A scene with a node, a renderable with an override, a script slot and a
//! fog record: every table a defect can break.
auto Scene() -> SceneBuilder
{
  auto main = SceneBuilder { "Main" };
  const auto root = main.Node("root");
  const auto crate = main.Node("crate", root);
  main.Renderable(crate, Key("/Game/Crate.ogeo"));
  main.Override(crate, OverrideId::kGeometrySurfaceVisibility,
    { .as_bool = 1U }, data::SurfaceId::FromStableIdentity("rim"),
    oxygen::base::Sha256Digest { 1U });
  static_cast<void>(main.ScriptSlot(root, Key("/Game/Spin.oscript")));
  main.Environment(world::FogEnvironmentRecord {});
  return main;
}

//! The damage that changes node 1 with `edit`.
auto EditedNode(const auto& edit) -> std::function<void(Bytes&)>
{
  return Edited(
    [](const Bytes& bytes) -> world::NodeRecord {
      return DescriptorDefects::NodeAt(bytes, 1U);
    },
    [](Bytes& bytes, const world::NodeRecord& node) -> void {
      DescriptorDefects::SetNode(bytes, 1U, node);
    },
    edit);
}

//! The damage that changes the scene's override with `edit`.
auto EditedOverride(const auto& edit) -> std::function<void(Bytes&)>
{
  return Edited(
    [](const Bytes& bytes) -> world::OverrideRecord {
      return DescriptorDefects::ComponentAt<world::OverrideRecord>(
        bytes, data::ComponentType::kOverride, 0U);
    },
    [](Bytes& bytes, const world::OverrideRecord& change) -> void {
      DescriptorDefects::SetComponent(
        bytes, data::ComponentType::kOverride, 0U, change);
    },
    edit);
}

//! The damage that changes the scene's script slot with `edit`.
auto EditedSlot(const auto& edit) -> std::function<void(Bytes&)>
{
  return Edited(
    [](const Bytes& bytes) -> scripting::ScriptSlotRecord {
      return DescriptorDefects::ScriptSlotAt(bytes, 0U);
    },
    [](Bytes& bytes, const scripting::ScriptSlotRecord& slot) -> void {
      DescriptorDefects::SetScriptSlot(bytes, 0U, slot);
    },
    edit);
}

//! Each defect of a scene's header, strings, nodes and scripts breaks one
//! rule, which the scene reader and the scene loader refuse with its code.
NOLINT_TEST(DescriptorDefectsTest, SceneStructureDefects)
{
  const auto scene = Scene().Bytes();
  const auto root_id = DescriptorDefects::NodeAt(scene, 0U).node_id;

  ExpectRefusals(scene, SceneRefusal,
    {
      {
        .name = "smaller_than_its_header",
        .damage = [](Bytes& bytes) -> void {
          DescriptorDefects::Truncate(
            bytes, sizeof(world::SceneAssetDesc) - 1U);
        },
        .defect = CookedDefect::kTooSmall,
      },
      {
        .name = "asset_type",
        .damage = [](Bytes& bytes) -> void {
          DescriptorDefects::SetAssetType(bytes, data::AssetType::kMaterial);
        },
        .defect = CookedDefect::kWrongMagic,
      },
      {
        .name = "version",
        .damage = [](Bytes& bytes) -> void {
          DescriptorDefects::SetVersion(bytes, kUnknownVersion);
        },
        .defect = CookedDefect::kUnsupportedVersion,
      },
      {
        .name = "scene_flags",
        .damage = [](Bytes& bytes) -> void {
          DescriptorDefects::SetSceneFlags(bytes, 1U << 31U);
        },
        .defect = CookedDefect::kInvalidValue,
      },
      {
        .name = "unterminated_strings",
        .damage = DescriptorDefects::UnterminateStrings,
        .defect = CookedDefect::kInvalidString,
      },
      {
        .name = "no_strings",
        .damage = DescriptorDefects::DropStrings,
        .defect = CookedDefect::kInvalidString,
      },
      {
        .name = "name_past_the_strings",
        .damage = DescriptorDefects::PointNamePastTheStrings,
        .defect = CookedDefect::kInvalidString,
      },
      {
        .name = "node_table_past_the_end",
        .damage = DescriptorDefects::PointNodeTablePastTheEnd,
        .defect = CookedDefect::kOutOfBounds,
      },
      {
        .name = "starting_camera",
        .damage = [](Bytes& bytes) -> void {
          DescriptorDefects::SetStartingCamera(bytes, { .node_index = 0U });
        },
        .defect = CookedDefect::kInvalidReference,
      },
      {
        .name = "node_parent",
        .damage = EditedNode(
          [](world::NodeRecord& node) -> void { node.parent_index = 7U; }),
        .defect = CookedDefect::kInvalidReference,
      },
      {
        .name = "node_id_twice",
        .damage = EditedNode([root_id](world::NodeRecord& node) -> void {
          node.node_id = root_id;
        }),
        .defect = CookedDefect::kDuplicate,
      },
      {
        .name = "slot_without_a_script",
        .damage = EditedSlot([](scripting::ScriptSlotRecord& slot) -> void {
          slot.script_asset_key = {};
        }),
        .defect = CookedDefect::kMissingPart,
      },
      {
        .name = "empty_parameters_with_an_offset",
        .damage = EditedSlot([](scripting::ScriptSlotRecord& slot) -> void {
          slot.params_array_offset = 1U;
        }),
        .defect = CookedDefect::kNotCanonical,
      },
      {
        .name = "parameters_over_the_tables",
        .damage = EditedSlot([](scripting::ScriptSlotRecord& slot) -> void {
          slot.params_array_offset = 1U;
          slot.params_count = 1U;
        }),
        .defect = CookedDefect::kOverlap,
      },
    });
}

//! Each defect of a scene's component tables and environment breaks one rule.
NOLINT_TEST(DescriptorDefectsTest, SceneTableDefects)
{
  ExpectRefusals(Scene().Bytes(), SceneRefusal,
    {
      {
        .name = "component_table_type",
        .damage = [](Bytes& bytes) -> void {
          DescriptorDefects::SetComponentTableType(
            bytes, data::ComponentType::kScripting, kUnknownComponentType);
        },
        .defect = CookedDefect::kInvalidValue,
      },
      {
        .name = "component_entry_size",
        .damage = [](Bytes& bytes) -> void {
          DescriptorDefects::SetComponentEntrySize(bytes,
            data::ComponentType::kScripting,
            sizeof(scripting::ScriptingComponentRecord) + 1U);
        },
        .defect = CookedDefect::kWrongRowSize,
      },
      {
        .name = "override_value",
        .damage = EditedOverride([](world::OverrideRecord& change) -> void {
          change.value.as_bool = 2U;
        }),
        .defect = CookedDefect::kInvalidValue,
      },
      {
        .name = "override_value_reserve",
        .damage = EditedOverride([](world::OverrideRecord& change) -> void {
          // Bytes a bool does not use.
          change.value.as_vec3[2] = 1.0F;
        }),
        .defect = CookedDefect::kReservedNotZero,
      },
      {
        .name = "override_part_of_a_component_property",
        .damage = EditedOverride([](world::OverrideRecord& change) -> void {
          change.override_id = OverrideId::kGeometryLodPolicy;
        }),
        .defect = CookedDefect::kInconsistent,
      },
      {
        .name = "environment_record_size",
        .damage = [](Bytes& bytes) -> void {
          DescriptorDefects::SetEnvironmentRecordSize(bytes,
            world::EnvironmentComponentType::kFog,
            sizeof(world::FogEnvironmentRecord) - 4U);
        },
        .defect = CookedDefect::kSizeMismatch,
      },
      {
        .name = "environment_record_type",
        .damage = [](Bytes& bytes) -> void {
          DescriptorDefects::SetEnvironmentRecordType(bytes,
            world::EnvironmentComponentType::kFog, kUnknownEnvironmentType);
        },
        .defect = CookedDefect::kInvalidValue,
      },
      {
        .name = "environment_record_count",
        .damage = [](Bytes& bytes) -> void {
          DescriptorDefects::SetEnvironmentRecordCount(bytes, 2U);
        },
        .defect = CookedDefect::kOutOfBounds,
      },
      {
        .name = "no_environment",
        .damage = DescriptorDefects::DropEnvironmentBlock,
        .defect = CookedDefect::kMissingPart,
      },
    });
}

//! A record defect writes the record it reads back.
NOLINT_TEST(DescriptorDefectsTest, RecordsReadBackWhereTheyAreWritten)
{
  auto bytes = Scene().Bytes();
  auto node = DescriptorDefects::NodeAt(bytes, 1U);
  node.translation[0] = 4.0F;

  DescriptorDefects::SetNode(bytes, 1U, node);

  EXPECT_EQ(DescriptorDefects::NodeAt(bytes, 1U).translation[0], 4.0F);
  EXPECT_THROW(
    static_cast<void>(DescriptorDefects::ComponentAt<world::RenderableRecord>(
      bytes, data::ComponentType::kPointLight, 0U)),
    std::invalid_argument);
}

//! An environment record edit changes the whole record it names and records
//! the new content hash, so the scene breaks only the edited rule.
NOLINT_TEST(DescriptorDefectsTest, EnvironmentEditsKeepTheContentHash)
{
  auto bytes = Scene().Bytes();
  auto edited_size = size_t { 0U };

  DescriptorDefects::EditEnvironmentRecord(bytes,
    world::EnvironmentComponentType::kFog,
    [&edited_size](const std::span<std::byte> record) -> void {
      edited_size = record.size();
      constexpr auto kType
        = offsetof(world::SceneEnvironmentSystemRecordHeader, system_type);
      std::memcpy(record.subspan(kType).data(), &kUnknownEnvironmentType,
        sizeof(kUnknownEnvironmentType));
    });

  EXPECT_EQ(edited_size, sizeof(world::FogEnvironmentRecord));
  EXPECT_EQ(ContentHashRefusal(bytes), std::nullopt);
  EXPECT_EQ(SceneRefusal(bytes), CookedDefect::kInvalidValue);
  EXPECT_THROW(DescriptorDefects::EditEnvironmentRecord(bytes,
                 world::EnvironmentComponentType::kSkySphere,
                 [](const std::span<std::byte> /*record*/) -> void { }),
    std::invalid_argument);
}

//! A scene cut before the bytes a defect names is refused, not overrun.
NOLINT_TEST(DescriptorDefectsTest, SceneEditsStayWithinATruncatedScene)
{
  const auto valid = Scene().Bytes();
  const auto desc = oxygen::serio::CopyAt<world::SceneAssetDesc>(valid);
  ASSERT_HAS_VALUE(desc);
  const auto change = DescriptorDefects::ComponentAt<world::OverrideRecord>(
    valid, data::ComponentType::kOverride, 0U);
  const auto node = DescriptorDefects::NodeAt(valid, 0U);
  auto without_tables = valid;
  without_tables.resize(desc->component_table_directory_offset
    + (size_t { desc->component_table_count }
      * sizeof(world::SceneComponentTableDesc)));
  auto without_strings = valid;
  without_strings.resize(desc->header.strings.offset);
  auto without_nodes = valid;
  without_nodes.resize(sizeof(world::SceneAssetDesc));

  EXPECT_THROW(
    static_cast<void>(DescriptorDefects::ComponentAt<world::OverrideRecord>(
      without_tables, data::ComponentType::kOverride, 0U)),
    std::invalid_argument);
  EXPECT_THROW(DescriptorDefects::SetComponent(
                 without_tables, data::ComponentType::kOverride, 0U, change),
    std::invalid_argument);
  EXPECT_THROW(
    DescriptorDefects::ReplaceString(without_strings, "crate", "crane"),
    std::invalid_argument);
  EXPECT_THROW(
    DescriptorDefects::SetNode(without_nodes, 0U, node), std::invalid_argument);
}

//=== Physics sidecars ===----------------------------------------------------//

//! A scene of two nodes and the sidecar that binds a body to each, cloth to
//! the first, and a vehicle with one wheel.
struct Paired final {
  Bytes scene;
  Bytes sidecar;
};

auto PairedSidecar() -> Paired
{
  auto main = SceneBuilder { "Main" };
  const auto first = main.Node("first");
  const auto second = main.Node("second");
  auto bindings = PhysicsSidecarBuilder {};
  bindings.RigidBody(first, Key("/Game/Crate.oshape"), Key("/Game/Wood.opmat"))
    .RigidBody(second, Key("/Game/Crate.oshape"), Key("/Game/Wood.opmat"))
    .SoftBody(first, Key("/Game/Cloth.opres"), {}, { .pinned = { 0U } })
    .Vehicle(first, Key("/Game/Car.opres"))
    .Wheel(first, { .node = second });
  auto scene = main.Bytes();
  auto sidecar = bindings.Bytes(Key("/Game/Main.oscene"), scene, "Physics");
  return { .scene = std::move(scene), .sidecar = std::move(sidecar) };
}

//! The damage that changes the binding `index` of type `Record` with `edit`.
template <typename Record>
auto EditedBinding(const uint32_t index, const auto& edit)
  -> std::function<void(Bytes&)>
{
  return Edited(
    [index](const Bytes& bytes) -> Record {
      return DescriptorDefects::BindingAt<Record>(bytes, index);
    },
    [index](Bytes& bytes, const Record& record) -> void {
      DescriptorDefects::SetBinding(bytes, index, record);
    },
    edit);
}

//! Each sidecar defect breaks one rule, which the sidecar reader and the
//! sidecar loader refuse with its code.
NOLINT_TEST(DescriptorDefectsTest, SidecarDefects)
{
  using Body = physics::RigidBodyBindingRecord;
  using Cloth = physics::SoftBodyBindingRecord;
  using Vehicle = physics::VehicleBindingRecord;
  constexpr auto kManyVertices = uint32_t { 0x1000'0000U };

  ExpectRefusals(PairedSidecar().sidecar, SidecarRefusal,
    {
      {
        .name = "smaller_than_its_header",
        .damage = [](Bytes& bytes) -> void {
          DescriptorDefects::Truncate(
            bytes, sizeof(physics::PhysicsSceneAssetDesc) - 1U);
        },
        .defect = CookedDefect::kTooSmall,
      },
      {
        .name = "asset_type",
        .damage = [](Bytes& bytes) -> void {
          DescriptorDefects::SetAssetType(bytes, data::AssetType::kScene);
        },
        .defect = CookedDefect::kWrongMagic,
      },
      {
        .name = "version",
        .damage = [](Bytes& bytes) -> void {
          DescriptorDefects::SetVersion(bytes, kUnknownVersion);
        },
        .defect = CookedDefect::kUnsupportedVersion,
      },
      {
        .name = "unterminated_strings",
        .damage = DescriptorDefects::UnterminateStrings,
        .defect = CookedDefect::kInvalidString,
      },
      {
        .name = "backend",
        .damage = [](Bytes& bytes) -> void {
          DescriptorDefects::SetSidecarBackend(
            bytes, physics::PhysicsBackend::kNone);
        },
        .defect = CookedDefect::kInvalidValue,
      },
      {
        .name = "no_target_scene",
        .damage = [](Bytes& bytes) -> void {
          DescriptorDefects::SetSidecarScene(bytes, {});
        },
        .defect = CookedDefect::kMissingPart,
      },
      {
        .name = "binding_table_type",
        .damage = [](Bytes& bytes) -> void {
          DescriptorDefects::SetBindingTableType(
            bytes, physics::PhysicsBindingType::kSoftBody, 0xFFFFU);
        },
        .defect = CookedDefect::kInvalidValue,
      },
      {
        .name = "binding_entry_size",
        .damage = [](Bytes& bytes) -> void {
          DescriptorDefects::SetBindingEntrySize(
            bytes, physics::PhysicsBindingType::kRigidBody, sizeof(Body) + 1U);
        },
        .defect = CookedDefect::kWrongRowSize,
      },
      {
        .name = "unknown_node",
        .damage = EditedBinding<Body>(
          1U, [](Body& body) -> void { body.node_index = 2U; }),
        .defect = CookedDefect::kInvalidReference,
      },
      {
        .name = "node_twice",
        .damage = EditedBinding<Body>(
          1U, [](Body& body) -> void { body.node_index = 0U; }),
        .defect = CookedDefect::kDuplicate,
      },
      {
        .name = "backend_reserve",
        .damage = EditedBinding<Body>(0U,
          [](Body& body) -> void {
            body.backend_scalars.jolt._reserved[0] = 1U;
          }),
        .defect = CookedDefect::kReservedNotZero,
      },
      {
        .name = "vertex_list_off_its_record",
        .damage = EditedBinding<Cloth>(0U,
          [](Cloth& body) -> void { body.pinned_vertex_byte_offset += 4U; }),
        .defect = CookedDefect::kNotCanonical,
      },
      {
        .name = "vertex_list_past_the_end",
        .damage = EditedBinding<Cloth>(0U,
          [](
            Cloth& body) -> void { body.pinned_vertex_count = kManyVertices; }),
        .defect = CookedDefect::kOutOfBounds,
      },
      {
        .name = "wheel_of_no_vehicle",
        .damage = EditedBinding<Vehicle>(
          0U, [](Vehicle& vehicle) -> void { vehicle.wheel_slice_count = 0U; }),
        .defect = CookedDefect::kInconsistent,
      },
    });
}

//! The pairing defects leave a sidecar its reader accepts, which no longer
//! targets its scene.
NOLINT_TEST(DescriptorDefectsTest, SidecarTargetDefects)
{
  const auto paired = PairedSidecar();
  const auto scene = data::SceneAsset(Key("/Game/Main.oscene"), paired.scene);

  ExpectRefusals(paired.sidecar,
    [&scene](const Bytes& bytes) -> std::optional<CookedDefect> {
      return SidecarTargetRefusal(scene, bytes);
    },
    {
      {
        .name = "other_scene",
        .damage = [](Bytes& bytes) -> void {
          DescriptorDefects::SetSidecarScene(bytes, Key("/Game/Other.oscene"));
        },
        .defect = CookedDefect::kInvalidReference,
      },
      {
        .name = "node_count",
        .damage = [](Bytes& bytes) -> void {
          DescriptorDefects::SetSidecarNodeCount(bytes, 3U);
        },
        .defect = CookedDefect::kInconsistent,
      },
      {
        .name = "node_layout",
        .damage = DescriptorDefects::CorruptSidecarSceneLayout,
        .defect = CookedDefect::kDigestMismatch,
      },
    });
}

//! A sidecar cut before the binding a defect names is refused, not overrun.
NOLINT_TEST(DescriptorDefectsTest, BindingEditsStayWithinATruncatedSidecar)
{
  auto main = SceneBuilder { "Main" };
  const auto root = main.Node("root");
  auto bindings = PhysicsSidecarBuilder {};
  bindings.RigidBody(root, Key("/Game/Crate.oshape"), Key("/Game/Wood.opmat"));
  auto bytes
    = bindings.Bytes(Key("/Game/Main.oscene"), main.Bytes(), "PhysicsScene");
  const auto body
    = DescriptorDefects::BindingAt<physics::RigidBodyBindingRecord>(bytes, 0U);
  const auto desc
    = oxygen::serio::CopyAt<physics::PhysicsSceneAssetDesc>(bytes);
  ASSERT_HAS_VALUE(desc);
  bytes.resize(desc->component_table_directory_offset
    + (size_t { desc->component_table_count }
      * sizeof(physics::PhysicsComponentTableDesc)));

  EXPECT_THROW(
    static_cast<void>(
      DescriptorDefects::BindingAt<physics::RigidBodyBindingRecord>(bytes, 0U)),
    std::invalid_argument);
  EXPECT_THROW(
    DescriptorDefects::SetBinding(bytes, 0U, body), std::invalid_argument);
}

//! A binding edit replaces the record it names, past the vertex lists of the
//! soft bodies before it, and a table type edit retypes its table.
NOLINT_TEST(DescriptorDefectsTest, BindingEditsChangeTheRecordTheyName)
{
  auto main = SceneBuilder { "Main" };
  const auto cloth = main.Node("Cloth");
  const auto flag = main.Node("Flag");
  const auto scene = main.Bytes();
  auto bindings = PhysicsSidecarBuilder {};
  bindings
    .SoftBody(cloth, Key("/Game/Cloth.opres"), {}, { .pinned = { 0U, 1U } })
    .SoftBody(flag, Key("/Game/Flag.opres"), {}, { .kinematic = { 2U } });
  const auto valid
    = bindings.Bytes(Key("/Game/Main.oscene"), scene, "PhysicsScene");
  auto stiffened = valid;
  auto body
    = DescriptorDefects::BindingAt<physics::SoftBodyBindingRecord>(valid, 1U);
  body.solver_iteration_count = 7U;
  DescriptorDefects::SetBinding(stiffened, 1U, body);
  auto retyped = valid;
  DescriptorDefects::SetBindingTableType(
    retyped, physics::PhysicsBindingType::kSoftBody, 0xFFFFU);

  EXPECT_EQ(body.topology_asset_key, Key("/Game/Flag.opres"));
  const auto asset
    = data::PhysicsSceneAsset(Key("/Game/Main.opscene"), stiffened);
  const auto bodies = asset.GetBindings<physics::SoftBodyBindingRecord>();
  ASSERT_EQ(bodies.size(), 2U);
  EXPECT_EQ(bodies[1].solver_iteration_count, 7U);
  EXPECT_EQ(SidecarRefusal(retyped), CookedDefect::kInvalidValue);
}

//=== Geometries ===----------------------------------------------------------//

//! A geometry of two standard LODs; the first draws two surfaces, the second
//! one of them.
auto Chair() -> GeometryBuilder
{
  constexpr auto kTriangle = geometry::MeshViewDesc {
    .first_index = 0U,
    .index_count = 3U,
    .first_vertex = 0U,
    .vertex_count = 3U,
  };
  const auto seat = data::SurfaceId::FromStableIdentity("seat");
  auto chair = GeometryBuilder { "Chair" };
  for (const auto* const mesh : { "Near", "Far" }) {
    const auto lod = chair.StandardLod(oxygen::ResourceIndexT { 1U },
      oxygen::ResourceIndexT { 2U }, glm::vec3 { 0.0F }, glm::vec3 { 1.0F },
      mesh);
    chair.Submesh(lod, seat, {}, { kTriangle });
    if (lod == 0U) {
      chair.Submesh(
        lod, data::SurfaceId::FromStableIdentity("legs"), {}, { kTriangle });
    }
  }
  return chair;
}

//! The damage that changes the mesh of the last LOD with `edit`.
auto EditedMesh(const auto& edit) -> std::function<void(Bytes&)>
{
  return Edited(
    [](const Bytes& bytes) -> geometry::MeshDesc {
      return DescriptorDefects::MeshAt(bytes, 1U);
    },
    [](Bytes& bytes, const geometry::MeshDesc& mesh) -> void {
      DescriptorDefects::SetMesh(bytes, 1U, mesh);
    },
    edit);
}

NOLINT_TEST(DescriptorDefectsTest, GeometryDefects)
{
  auto cases = WithSeparateStrings(LoaderCases(
    data::AssetType::kMaterial, sizeof(data::pak::core::AssetHeader)));
  cases.insert(cases.end(),
    {
      {
        .name = "mesh_type",
        .damage = EditedMesh(
          [](geometry::MeshDesc& mesh) -> void { mesh.mesh_type = 0xFFU; }),
        .defect = CookedDefect::kInvalidValue,
      },
      {
        .name = "mesh_reserve",
        .damage = EditedMesh([](geometry::MeshDesc& mesh) -> void {
          mesh.info.standard._reserved[0] = 1U;
        }),
        .defect = CookedDefect::kReservedNotZero,
      },
      {
        .name = "mesh_without_vertices",
        .damage = EditedMesh([](geometry::MeshDesc& mesh) -> void {
          mesh.info.standard.vertex_buffer = data::kNoResourceReference;
        }),
        .defect = CookedDefect::kMissingPart,
      },
      {
        .name = "view_past_the_element_range",
        .damage = Edited(
          [](const Bytes& bytes) -> geometry::MeshViewDesc {
            return DescriptorDefects::MeshViewAt(bytes, 2U);
          },
          [](Bytes& bytes, const geometry::MeshViewDesc& view) -> void {
            DescriptorDefects::SetMeshView(bytes, 2U, view);
          },
          [](geometry::MeshViewDesc& view) -> void {
            view.first_index = 0xFFFF'FFFFU;
          }),
        .defect = CookedDefect::kOutOfBounds,
      },
      {
        .name = "surface_without_defaults",
        .damage = DescriptorDefects::DropSurfaceDefaults,
        .defect = CookedDefect::kInconsistent,
      },
      {
        .name = "surface_defaults_twice",
        .damage = [](Bytes& bytes) -> void {
          DescriptorDefects::SetSurfaceDefaults(
            bytes, 1U, DescriptorDefects::SurfaceDefaultsAt(bytes, 0U));
        },
        .defect = CookedDefect::kDuplicate,
      },
      {
        .name = "lod_policy",
        .damage = [](Bytes& bytes) -> void {
          DescriptorDefects::SetDefaultLodPolicy(
            bytes, { .type = static_cast<geometry::LodPolicyType>(0xFFU) });
        },
        .defect = CookedDefect::kInvalidValue,
      },
    });
  const auto chair = Chair();
  const auto references = chair.References();

  ExpectRefusals(
    chair.Bytes(),
    [&references](const Bytes& bytes) -> std::optional<CookedDefect> {
      return GeometryRefusal(bytes, oxygen::observer_ptr { &references });
    },
    cases);
}

//! A geometry has the meshes of its LODs, and no other.
NOLINT_TEST(DescriptorDefectsTest, MeshEditsNameALodOfTheGeometry)
{
  auto chair = Chair().Bytes();
  const auto mesh = DescriptorDefects::MeshAt(chair, 1U);

  EXPECT_EQ(DescriptorDefects::MeshAt(chair, 0U).submesh_count, 2U);
  EXPECT_EQ(mesh.submesh_count, 1U);
  EXPECT_THROW(
    DescriptorDefects::SetMesh(chair, 2U, mesh), std::invalid_argument);
}

//! A cleared surface breaks a rule of the engine, and only a surface the
//! geometry names can be cleared.
NOLINT_TEST(DescriptorDefectsTest, ClearedSurfaceIsRefused)
{
  const auto surface = data::SurfaceId::FromStableIdentity("crate");
  auto crate = GeometryBuilder { "Crate" };
  crate.Submesh(crate.ProceduralLod(), surface);
  auto bytes = crate.Bytes();

  DescriptorDefects::ClearSurface(bytes, surface);

  EXPECT_EQ(GeometryRuleRefusal(bytes), ContentLoadFailure::kContentInvalid);
  EXPECT_THROW(
    DescriptorDefects::ClearSurface(bytes, surface), std::invalid_argument);
}

//=== Materials ===-----------------------------------------------------------//

//! The damage that changes the material's record with `edit`.
auto EditedMaterial(const auto& edit) -> std::function<void(Bytes&)>
{
  return Edited(
    DescriptorDefects::MaterialAt, DescriptorDefects::SetMaterial, edit);
}

NOLINT_TEST(DescriptorDefectsTest, MaterialDefects)
{
  constexpr auto kUnknownStage = uint8_t { 20U };
  auto cases = WithSeparateStrings(LoaderCases(
    data::AssetType::kGeometry, sizeof(data::pak::core::AssetHeader)));
  cases.insert(cases.end(),
    {
      {
        .name = "flags",
        .damage = EditedMaterial([](render::MaterialAssetDesc& desc) -> void {
          desc.flags |= 1U << 31U;
        }),
        .defect = CookedDefect::kInvalidValue,
      },
      {
        .name = "undeclared_stage",
        .damage = EditedMaterial([](render::MaterialAssetDesc& desc) -> void {
          desc.shader_stages = 1U
            << static_cast<uint32_t>(oxygen::ShaderType::kVertex);
        }),
        .defect = CookedDefect::kInconsistent,
      },
      {
        .name = "unknown_stage",
        .damage = [](Bytes& bytes) -> void {
          auto desc = DescriptorDefects::MaterialAt(bytes);
          desc.shader_stages = 1U << kUnknownStage;
          DescriptorDefects::SetMaterial(bytes, desc);
          auto shader = DescriptorDefects::ShaderReferenceAt(bytes, 0U);
          shader.shader_type = kUnknownStage;
          DescriptorDefects::SetShaderReference(bytes, 0U, shader);
        },
        .defect = CookedDefect::kInvalidValue,
      },
      {
        .name = "shader_path",
        .damage = [](Bytes& bytes) -> void {
          DescriptorDefects::ReplaceString(
            bytes, "fixture.hlsl", "../fixture.h");
        },
        .defect = CookedDefect::kInvalidPath,
      },
      {
        .name = "defines_out_of_order",
        .damage = [](Bytes& bytes) -> void {
          DescriptorDefects::ReplaceString(bytes, "ALPHA,LOD=2", "LOD=2,ALPHA");
        },
        .defect = CookedDefect::kNotCanonical,
      },
    });

  ExpectRefusals(MaterialBuilder { "Wood" }
                   .PixelShader("fixture.hlsl", "PS", "ALPHA,LOD=2")
                   .Bytes(),
    MaterialRefusal, cases);
}

//=== Scripts ===-------------------------------------------------------------//

//! The damage that changes the script's record with `edit`.
auto EditedScript(const auto& edit) -> std::function<void(Bytes&)>
{
  return Edited(
    DescriptorDefects::ScriptAt, DescriptorDefects::SetScript, edit);
}

NOLINT_TEST(DescriptorDefectsTest, ScriptDefects)
{
  auto cases = WithSeparateStrings(LoaderCases(
    data::AssetType::kMaterial, sizeof(scripting::ScriptAssetDesc)));
  cases.insert(cases.end(),
    {
      {
        .name = "declaration_size",
        .damage = EditedScript([](scripting::ScriptAssetDesc& desc) -> void {
          desc.declarations.entry_size += 1U;
        }),
        .defect = CookedDefect::kWrongRowSize,
      },
      {
        .name = "declarations_inside_the_record",
        .damage = EditedScript([](scripting::ScriptAssetDesc& desc) -> void {
          desc.declarations.offset = 1U;
        }),
        .defect = CookedDefect::kOutOfBounds,
      },
      {
        .name = "no_declarations_at_an_offset",
        .damage = EditedScript([](scripting::ScriptAssetDesc& desc) -> void {
          desc.declarations.count = 0U;
        }),
        .defect = CookedDefect::kInconsistent,
      },
      {
        .name = "declaration_type",
        .damage = Edited(
          [](const Bytes& bytes) -> scripting::ScriptParamRecord {
            return DescriptorDefects::ScriptParamAt(bytes, 0U);
          },
          [](Bytes& bytes, const scripting::ScriptParamRecord& param) -> void {
            DescriptorDefects::SetScriptParam(bytes, 0U, param);
          },
          [](scripting::ScriptParamRecord& param) -> void {
            param.type = static_cast<scripting::ScriptParamType>(0xFFU);
          }),
        .defect = CookedDefect::kInvalidValue,
      },
    });
  auto script = ScriptBuilder { "Spin" };
  script.Parameters({ { "speed", 2.0F } });
  const auto bytes = script.Bytes();

  ExpectRefusals(bytes, ScriptRefusal, cases);
  EXPECT_THROW(static_cast<void>(DescriptorDefects::ScriptParamAt(bytes, 1U)),
    std::invalid_argument);
}

//=== Physics assets ===------------------------------------------------------//

NOLINT_TEST(DescriptorDefectsTest, PhysicsMaterialDefects)
{
  ExpectRefusals(PhysicsMaterialDescriptor("Wood").bytes,
    PhysicsMaterialRefusal,
    WithSeparateStrings(LoaderCases(
      data::AssetType::kMaterial, sizeof(physics::PhysicsMaterialAssetDesc))));
}

//! The loader reads any physics material values, so an edited record is one
//! it accepts, with the edited values.
NOLINT_TEST(DescriptorDefectsTest, PhysicsMaterialRecordReadsBack)
{
  auto wood = PhysicsMaterialDescriptor("Wood").bytes;
  auto desc = DescriptorDefects::PhysicsMaterialAt(wood);
  desc.restitution = 0.25F;

  DescriptorDefects::SetPhysicsMaterial(wood, desc);

  EXPECT_EQ(DescriptorDefects::PhysicsMaterialAt(wood).restitution, 0.25F);
  EXPECT_EQ(PhysicsMaterialRefusal(wood), std::nullopt);
}

auto ShapeRecord() -> physics::CollisionShapeAssetDesc
{
  auto record = physics::CollisionShapeAssetDesc {};
  record.shape_type = physics::ShapeType::kSphere;
  record.material_asset_key = Key("/Game/Wood.opmat");
  record.shape_params.sphere.radius = 0.5F;
  return record;
}

//! The damage that changes the shape's record with `edit`.
auto EditedShape(const auto& edit) -> std::function<void(Bytes&)>
{
  return Edited(DescriptorDefects::CollisionShapeAt,
    DescriptorDefects::SetCollisionShape, edit);
}

NOLINT_TEST(DescriptorDefectsTest, CollisionShapeDefects)
{
  using Shape = physics::CollisionShapeAssetDesc;
  auto cases = WithSeparateStrings(
    LoaderCases(data::AssetType::kPhysicsMaterial, sizeof(Shape)));
  cases.insert(cases.end(),
    {
      {
        .name = "kind",
        .damage = EditedShape([](Shape& shape) -> void {
          shape.shape_type = physics::ShapeType::kInvalid;
        }),
        .defect = CookedDefect::kInvalidValue,
      },
      {
        .name = "reserve",
        .damage = EditedShape([](Shape& shape) -> void {
          shape.shape_params.sphere._reserved[0] = 1.0F;
        }),
        .defect = CookedDefect::kReservedNotZero,
      },
      {
        .name = "payload_of_an_analytic_shape",
        .damage = EditedShape([](Shape& shape) -> void {
          shape.cooked_shape_ref.payload_asset_key = Key("/Game/Ball.ophys");
        }),
        .defect = CookedDefect::kInconsistent,
      },
    });
  const auto ball = CollisionShapeDescriptor("Ball", ShapeRecord()).bytes;

  ExpectRefusals(ball, CollisionShapeRefusal, cases);
  auto without_material = ball;
  EditedShape([](Shape& shape) -> void { shape.material_asset_key = {}; })(
    without_material);
  EXPECT_EQ(CollisionShapeRuleRefusal(without_material),
    ContentLoadFailure::kContentInvalid);
}

NOLINT_TEST(DescriptorDefectsTest, CompoundShapeDefects)
{
  using Child = physics::CompoundShapeChildDesc;
  const auto edited_child
    = [](const auto& edit) -> std::function<void(Bytes&)> {
    return Edited(
      [](const Bytes& bytes) -> Child {
        return DescriptorDefects::CompoundChildAt(bytes, 1U);
      },
      [](Bytes& bytes, const Child& child) -> void {
        DescriptorDefects::SetCompoundChild(bytes, 1U, child);
      },
      edit);
  };
  auto ball = Child {};
  ball.shape_type = static_cast<uint32_t>(physics::ShapeType::kSphere);
  ball.radius = 0.5F;
  const auto pile
    = CompoundShapeDescriptor("Pile", ShapeRecord(), std::array { ball, ball })
        .bytes;

  ExpectRefusals(pile, CollisionShapeRefusal,
    {
      {
        .name = "children_over_the_record",
        .damage
        = EditedShape([](physics::CollisionShapeAssetDesc& shape) -> void {
            shape.shape_params.compound.child_byte_offset -= 1U;
          }),
        .defect = CookedDefect::kOverlap,
      },
      {
        .name = "no_children",
        .damage
        = EditedShape([](physics::CollisionShapeAssetDesc& shape) -> void {
            shape.shape_params.compound.child_count = 0U;
          }),
        .defect = CookedDefect::kInconsistent,
      },
      {
        .name = "child_reserve",
        .damage
        = edited_child([](Child& child) -> void { child._reserved[0] = 1U; }),
        .defect = CookedDefect::kReservedNotZero,
      },
      {
        .name = "child_kind",
        .damage = edited_child([](Child& child) -> void {
          child.shape_type
            = static_cast<uint32_t>(physics::ShapeType::kCompound);
        }),
        .defect = CookedDefect::kInvalidValue,
      },
      {
        .name = "child_payload",
        .damage = edited_child([](Child& child) -> void {
          child.payload_asset_key = Key("/Game/Stray.ophys");
        }),
        .defect = CookedDefect::kInconsistent,
      },
    });
  auto sphere = CollisionShapeDescriptor("Ball", ShapeRecord()).bytes;
  EXPECT_THROW(static_cast<void>(DescriptorDefects::CompoundChildAt(pile, 2U)),
    std::invalid_argument);
  EXPECT_THROW(DescriptorDefects::SetCompoundChild(sphere, 0U, ball),
    std::invalid_argument);
}

//=== Input ===---------------------------------------------------------------//

NOLINT_TEST(DescriptorDefectsTest, InputActionDefects)
{
  auto cases
    = WithSeparateStrings(LoaderCases(data::AssetType::kInputMappingContext,
      sizeof(input::InputActionAssetDesc)));
  cases.push_back({
    .name = "value_type",
    .damage = Edited(DescriptorDefects::InputActionAt,
      DescriptorDefects::SetInputAction,
      [](input::InputActionAssetDesc& desc) -> void {
        desc.value_type = static_cast<input::InputActionValueType>(0xFFU);
      }),
    .defect = CookedDefect::kInvalidValue,
  });

  ExpectRefusals(
    InputActionDescriptor("Jump").bytes, InputActionRefusal, cases);
}

NOLINT_TEST(DescriptorDefectsTest, InputContextDefects)
{
  using Context = input::InputMappingContextAssetDesc;
  const auto edited_context
    = [](const auto& edit) -> std::function<void(Bytes&)> {
    return Edited(DescriptorDefects::InputContextAt,
      DescriptorDefects::SetInputContext, edit);
  };
  auto cases = LoaderCases(data::AssetType::kInputAction, sizeof(Context));
  cases.insert(cases.end(),
    {
      {
        .name = "reserved_flags",
        .damage = edited_context([](Context& desc) -> void {
          desc.flags = static_cast<input::InputMappingContextFlags>(1U);
        }),
        .defect = CookedDefect::kReservedNotZero,
      },
      {
        .name = "mapping_size",
        .damage = edited_context(
          [](Context& desc) -> void { desc.mappings.entry_size += 1U; }),
        .defect = CookedDefect::kWrongRowSize,
      },
      {
        .name = "trigger_range",
        .damage = Edited(
          [](const Bytes& bytes) -> input::InputActionMappingRecord {
            return DescriptorDefects::InputMappingAt(bytes, 0U);
          },
          [](Bytes& bytes, const input::InputActionMappingRecord& mapping)
            -> void { DescriptorDefects::SetInputMapping(bytes, 0U, mapping); },
          [](input::InputActionMappingRecord& mapping) -> void {
            mapping.trigger_count += 1U;
          }),
        .defect = CookedDefect::kInvalidReference,
      },
      {
        .name = "trigger_type",
        .damage = Edited(
          [](const Bytes& bytes) -> input::InputTriggerRecord {
            return DescriptorDefects::InputTriggerAt(bytes, 0U);
          },
          [](Bytes& bytes, const input::InputTriggerRecord& trigger) -> void {
            DescriptorDefects::SetInputTrigger(bytes, 0U, trigger);
          },
          [](input::InputTriggerRecord& trigger) -> void {
            trigger.type = static_cast<input::InputTriggerType>(0xFFU);
          }),
        .defect = CookedDefect::kInvalidValue,
      },
      {
        .name = "step_time",
        .damage = Edited(
          [](const Bytes& bytes) -> input::InputTriggerAuxRecord {
            return DescriptorDefects::InputTriggerAuxAt(bytes, 0U);
          },
          [](Bytes& bytes, const input::InputTriggerAuxRecord& step) -> void {
            DescriptorDefects::SetInputTriggerAux(bytes, 0U, step);
          },
          [](input::InputTriggerAuxRecord& step) -> void {
            step.time_to_complete_ns = data::kMaxInputTriggerDurationNs + 1U;
          }),
        .defect = CookedDefect::kInvalidValue,
      },
    });
  auto step = input::InputTriggerAuxRecord {};
  step.action_asset_key = Key("/Game/Input/Crouch.oiact");
  auto context = InputContextBuilder { "Gameplay" };
  context.Combo(Key("/Game/Input/Jump.oiact"), "Space", { step });

  ExpectRefusals(context.Bytes(), InputContextRefusal, cases);
}

} // namespace
