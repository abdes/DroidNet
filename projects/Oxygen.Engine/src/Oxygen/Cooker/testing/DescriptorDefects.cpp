//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <Oxygen/Cooker/testing/DescriptorDefects.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/ComponentType.h>
#include <Oxygen/Data/DescriptorHash.h>
#include <Oxygen/Data/PakFormat_core.h>
#include <Oxygen/Data/PakFormat_geometry.h>
#include <Oxygen/Data/PakFormat_input.h>
#include <Oxygen/Data/PakFormat_physics.h>
#include <Oxygen/Data/PakFormat_render.h>
#include <Oxygen/Data/PakFormat_scripting.h>
#include <Oxygen/Data/PakFormat_world.h>
#include <Oxygen/Data/StableId.h>
#include <Oxygen/Data/SurfaceId.h>
#include <Oxygen/Serio/ByteReader.h>

namespace oxygen::cooker::testing {

namespace {

  namespace core = data::pak::core;
  namespace mesh = data::pak::geometry;
  namespace world = data::pak::world;
  namespace script = data::pak::scripting;
  namespace physics = data::pak::physics;
  namespace input = data::pak::input;
  namespace render = data::pak::render;

  //! Checks that the `size` bytes at `offset` lie within `bytes`.
  auto RequireInBounds(const std::span<const std::byte> bytes,
    const size_t offset, const size_t size) -> void
  {
    const auto in_bounds
      = offset <= bytes.size() && size <= bytes.size() - offset;
    if (!in_bounds) {
      throw std::invalid_argument("the descriptor is too small for its record");
    }
  }

  //! The record `T` at `offset` of `bytes`.
  template <class T>
  auto ReadRecord(const std::span<const std::byte> bytes, const size_t offset)
    -> T
  {
    const auto read = serio::CopyAt<T>(bytes, serio::ByteOffset { offset });
    if (!read) {
      throw std::invalid_argument("the descriptor is too small for its record");
    }
    return *read;
  }

  //! Writes `record` at `offset` of the descriptor `bytes`, and records
  //! its new content hash, so the edit breaks no other rule.
  template <class T>
  auto WriteRecord(
    std::vector<std::byte>& bytes, const size_t offset, const T& record) -> void
  {
    RequireInBounds(bytes, offset, sizeof(T));
    std::ranges::copy(std::bit_cast<std::array<std::byte, sizeof(T)>>(record),
      std::span { bytes }.subspan(offset).begin());
    data::StampDescriptorHash(bytes);
  }

  //! Reads the record `T` at `offset` of `bytes`, lets `edit` change it and
  //! writes it back.
  template <class T, class Edit>
  auto EditRecord(std::vector<std::byte>& bytes, const size_t offset,
    const Edit& edit) -> void
  {
    auto record = ReadRecord<T>(bytes, offset);
    edit(record);
    WriteRecord(bytes, offset, record);
  }

  //! The bytes of the descriptor `bytes` that hold its content hash.
  auto HashField(std::vector<std::byte>& bytes) -> std::span<std::byte>
  {
    constexpr auto kOffset = offsetof(core::AssetHeader, content_hash);
    constexpr auto kSize = sizeof(core::AssetHeader::content_hash);
    if (bytes.size() < sizeof(core::AssetHeader)) {
      throw std::invalid_argument("the descriptor is smaller than its header");
    }
    return std::span { bytes }.subspan(kOffset, kSize);
  }

  //! The offset of the element `index` of `table`, of `size` bytes.
  template <class Table>
  auto ElementOffset(const Table& table, const uint32_t index,
    const size_t size, const char* what) -> size_t
  {
    if (index >= table.count || table.entry_size != size) {
      throw std::invalid_argument(
        std::string("the descriptor has no such ") + what);
    }
    return static_cast<size_t>(table.offset)
      + (static_cast<size_t>(index) * table.entry_size);
  }

  //! Where the declaration `index` of `script` lies: its value comes first.
  auto ScriptParamOffset(
    const std::span<const std::byte> script, const uint32_t index) -> size_t
  {
    const auto desc = ReadRecord<script::ScriptAssetDesc>(script, 0U);
    const auto at = ElementOffset(desc.declarations, index,
      sizeof(script::ScriptDeclarationRecord), "declaration");
    RequireInBounds(script, at, sizeof(script::ScriptParamRecord));
    return at;
  }

  //! Where the child `index` of the compound shape `shape` lies.
  auto CompoundChildOffset(
    const std::span<const std::byte> shape, const uint32_t index) -> size_t
  {
    const auto desc = ReadRecord<physics::CollisionShapeAssetDesc>(shape, 0U);
    const auto& compound = desc.shape_params.compound;
    const auto has_child = desc.shape_type == physics::ShapeType::kCompound
      && index < compound.child_count;
    if (!has_child) {
      throw std::invalid_argument("the shape has no such compound child");
    }
    return size_t { compound.child_byte_offset }
    + (size_t { index } * sizeof(physics::CompoundShapeChildDesc));
  }

  //! Where the mesh record of LOD `lod` of `geometry` lies. Each LOD's mesh
  //! is followed by its procedural parameters, if any, then by its submeshes,
  //! each followed by its views.
  auto MeshOffset(const std::span<const std::byte> geometry, const uint32_t lod)
    -> size_t
  {
    const auto desc = ReadRecord<mesh::GeometryAssetDesc>(geometry, 0U);
    if (lod >= desc.lod_count) {
      throw std::invalid_argument("the geometry has no such LOD");
    }
    auto at = sizeof(desc);
    for (auto before = uint32_t { 0U }; before < lod; ++before) {
      const auto lod_mesh = ReadRecord<mesh::MeshDesc>(geometry, at);
      at += sizeof(lod_mesh);
      if (lod_mesh.IsProcedural()) {
        at += lod_mesh.info.procedural.params_size;
      }
      for (auto i = uint32_t { 0U }; i < lod_mesh.submesh_count; ++i) {
        const auto submesh = ReadRecord<mesh::SubMeshDesc>(geometry, at);
        at += sizeof(submesh)
          + (size_t { submesh.mesh_view_count } * sizeof(mesh::MeshViewDesc));
      }
    }
    return at;
  }

  //! Where the scene's environment block starts: after the last of its
  //! tables, slots and parameters.
  auto EnvironmentOffset(const std::span<const std::byte> scene) -> size_t
  {
    const auto desc = ReadRecord<world::SceneAssetDesc>(scene, 0U);
    const auto end_of = [](const world::SceneDataTable& table) -> size_t {
      return static_cast<size_t>(table.offset)
        + (static_cast<size_t>(table.count) * table.entry_size);
    };
    auto end = std::max<size_t>(sizeof(desc), end_of(desc.nodes));
    end = std::max<size_t>(
      end, size_t { desc.header.strings.offset } + desc.header.strings.size);
    end = std::max<size_t>(end,
      static_cast<size_t>(desc.component_table_directory_offset)
        + (size_t { desc.component_table_count }
          * sizeof(world::SceneComponentTableDesc)));
    for (auto i = uint32_t { 0U }; i < desc.component_table_count; ++i) {
      const auto entry = ReadRecord<world::SceneComponentTableDesc>(scene,
        static_cast<size_t>(desc.component_table_directory_offset)
          + (size_t { i } * sizeof(world::SceneComponentTableDesc)));
      end = std::max(end, end_of(entry.table));
    }
    end = std::max(end, end_of(desc.script_slots));
    for (auto i = uint32_t { 0U }; i < desc.script_slots.count; ++i) {
      const auto slot = ReadRecord<script::ScriptSlotRecord>(scene,
        ElementOffset(
          desc.script_slots, i, sizeof(script::ScriptSlotRecord), "slot"));
      end = std::max<size_t>(end,
        static_cast<size_t>(slot.params_array_offset)
          + (size_t { slot.params_count } * sizeof(script::ScriptParamRecord)));
    }
    return end;
  }

} // namespace

auto DescriptorDefects::SetAssetType(
  std::vector<std::byte>& descriptor, const data::AssetType type) -> void
{
  EditRecord<core::AssetHeader>(descriptor, 0U, [type](auto& header) -> void {
    header.asset_type = static_cast<uint8_t>(type);
  });
}

auto DescriptorDefects::ClearContentHash(std::vector<std::byte>& descriptor)
  -> void
{
  std::ranges::fill(HashField(descriptor), std::byte { 0 });
}

auto DescriptorDefects::CorruptContentHash(std::vector<std::byte>& descriptor)
  -> void
{
  HashField(descriptor).front() ^= std::byte { 0xFF };
}

auto DescriptorDefects::SetVersion(
  std::vector<std::byte>& descriptor, const uint8_t version) -> void
{
  EditRecord<core::AssetHeader>(descriptor, 0U,
    [version](auto& header) -> void { header.version = version; });
}

auto DescriptorDefects::Truncate(
  std::vector<std::byte>& descriptor, const size_t size) -> void
{
  if (size >= descriptor.size()) {
    throw std::invalid_argument("the descriptor is not longer than its cut");
  }
  descriptor.resize(size);
  if (size >= sizeof(core::AssetHeader)) {
    data::StampDescriptorHash(descriptor);
  }
}

auto DescriptorDefects::UnterminateStrings(std::vector<std::byte>& descriptor)
  -> void
{
  const auto table = ReadRecord<core::AssetHeader>(descriptor, 0U).strings;
  RequireInBounds(descriptor, table.offset, table.size);
  if (table.size == 0U) {
    throw std::invalid_argument("the descriptor has no string table");
  }
  std::span { descriptor }.subspan(table.offset, table.size).back()
    = std::byte { 'x' };
  data::StampDescriptorHash(descriptor);
}

auto DescriptorDefects::DropStrings(std::vector<std::byte>& descriptor) -> void
{
  EditRecord<core::AssetHeader>(
    descriptor, 0U, [](auto& header) -> void { header.strings = {}; });
}

auto DescriptorDefects::SeparateStrings(std::vector<std::byte>& descriptor)
  -> void
{
  auto header = ReadRecord<core::AssetHeader>(descriptor, 0U);
  const auto ends_the_descriptor
    = size_t { header.strings.offset } + header.strings.size
    == descriptor.size();
  if (!ends_the_descriptor) {
    throw std::invalid_argument("the string table does not end the descriptor");
  }
  descriptor.insert(std::next(descriptor.begin(),
                      static_cast<std::ptrdiff_t>(header.strings.offset)),
    std::byte { 0 });
  ++header.strings.offset;
  WriteRecord(descriptor, 0U, header);
}

auto DescriptorDefects::PointNamePastTheStrings(
  std::vector<std::byte>& descriptor) -> void
{
  EditRecord<core::AssetHeader>(descriptor, 0U,
    [](auto& header) -> void { header.name_offset = header.strings.size; });
}

auto DescriptorDefects::ReplaceString(std::vector<std::byte>& descriptor,
  const std::string_view from, const std::string_view to) -> void
{
  if (from.size() != to.size()) {
    throw std::invalid_argument("a replaced string keeps its length");
  }
  // Each string of the table ends with a NUL; `from` and its NUL name a whole
  // string where they start the table or follow another string's NUL.
  const auto header = ReadRecord<core::AssetHeader>(descriptor, 0U);
  RequireInBounds(descriptor, header.strings.offset, header.strings.size);
  const auto table = std::span { descriptor }.subspan(
    header.strings.offset, header.strings.size);
  auto wanted = std::vector<std::byte> {};
  std::ranges::transform(from, std::back_inserter(wanted),
    [](const char c) -> std::byte { return static_cast<std::byte>(c); });
  wanted.push_back(std::byte { 0 });
  for (auto rest = table; !rest.empty();) {
    const auto found = std::ranges::search(rest, wanted);
    if (found.empty()) {
      break;
    }
    const auto at = static_cast<size_t>(found.begin() - table.begin());
    if (at == 0U || table[at - 1U] == std::byte { 0 }) {
      std::ranges::transform(to, found.begin(),
        [](const char c) -> std::byte { return static_cast<std::byte>(c); });
      data::StampDescriptorHash(descriptor);
      return;
    }
    rest = table.subspan(at + 1U);
  }
  throw std::invalid_argument(
    "the descriptor holds no string '" + std::string(from) + "'");
}

auto DescriptorDefects::InputActionAt(const std::span<const std::byte> action)
  -> input::InputActionAssetDesc
{
  return ReadRecord<input::InputActionAssetDesc>(action, 0U);
}

auto DescriptorDefects::SetInputAction(std::vector<std::byte>& action,
  const input::InputActionAssetDesc& desc) -> void
{
  WriteRecord(action, 0U, desc);
}

auto DescriptorDefects::InputContextAt(const std::span<const std::byte> context)
  -> input::InputMappingContextAssetDesc
{
  return ReadRecord<input::InputMappingContextAssetDesc>(context, 0U);
}

auto DescriptorDefects::SetInputContext(std::vector<std::byte>& context,
  const input::InputMappingContextAssetDesc& desc) -> void
{
  WriteRecord(context, 0U, desc);
}

auto DescriptorDefects::InputMappingAt(const std::span<const std::byte> context,
  const uint32_t index) -> input::InputActionMappingRecord
{
  const auto desc = InputContextAt(context);
  return ReadRecord<input::InputActionMappingRecord>(context,
    ElementOffset(desc.mappings, index, sizeof(input::InputActionMappingRecord),
      "mapping"));
}

auto DescriptorDefects::SetInputMapping(std::vector<std::byte>& context,
  const uint32_t index, const input::InputActionMappingRecord& mapping) -> void
{
  const auto desc = InputContextAt(context);
  WriteRecord(context,
    ElementOffset(
      desc.mappings, index, sizeof(input::InputActionMappingRecord), "mapping"),
    mapping);
}

auto DescriptorDefects::InputTriggerAt(const std::span<const std::byte> context,
  const uint32_t index) -> input::InputTriggerRecord
{
  const auto desc = InputContextAt(context);
  return ReadRecord<input::InputTriggerRecord>(context,
    ElementOffset(
      desc.triggers, index, sizeof(input::InputTriggerRecord), "trigger"));
}

auto DescriptorDefects::SetInputTrigger(std::vector<std::byte>& context,
  const uint32_t index, const input::InputTriggerRecord& trigger) -> void
{
  const auto desc = InputContextAt(context);
  WriteRecord(context,
    ElementOffset(
      desc.triggers, index, sizeof(input::InputTriggerRecord), "trigger"),
    trigger);
}

auto DescriptorDefects::InputTriggerAuxAt(
  const std::span<const std::byte> context, const uint32_t index)
  -> input::InputTriggerAuxRecord
{
  const auto desc = InputContextAt(context);
  return ReadRecord<input::InputTriggerAuxRecord>(context,
    ElementOffset(desc.trigger_aux, index, sizeof(input::InputTriggerAuxRecord),
      "trigger aux"));
}

auto DescriptorDefects::SetInputTriggerAux(std::vector<std::byte>& context,
  const uint32_t index, const input::InputTriggerAuxRecord& aux) -> void
{
  const auto desc = InputContextAt(context);
  WriteRecord(context,
    ElementOffset(desc.trigger_aux, index, sizeof(input::InputTriggerAuxRecord),
      "trigger aux"),
    aux);
}

auto DescriptorDefects::ScriptAt(const std::span<const std::byte> script)
  -> script::ScriptAssetDesc
{
  return ReadRecord<script::ScriptAssetDesc>(script, 0U);
}

auto DescriptorDefects::SetScript(
  std::vector<std::byte>& script, const script::ScriptAssetDesc& desc) -> void
{
  WriteRecord(script, 0U, desc);
}

auto DescriptorDefects::ScriptParamAt(const std::span<const std::byte> script,
  const uint32_t index) -> script::ScriptParamRecord
{
  // Its values are a union, which no record reader checks here.
  auto param = script::ScriptParamRecord {};
  std::memcpy(&param, script.subspan(ScriptParamOffset(script, index)).data(),
    sizeof(param));
  return param;
}

auto DescriptorDefects::SetScriptParam(std::vector<std::byte>& script,
  const uint32_t index, const script::ScriptParamRecord& param) -> void
{
  WriteRecord(script, ScriptParamOffset(script, index), param);
}

auto DescriptorDefects::PhysicsMaterialAt(
  const std::span<const std::byte> material)
  -> physics::PhysicsMaterialAssetDesc
{
  return ReadRecord<physics::PhysicsMaterialAssetDesc>(material, 0U);
}

auto DescriptorDefects::SetPhysicsMaterial(std::vector<std::byte>& material,
  const physics::PhysicsMaterialAssetDesc& desc) -> void
{
  WriteRecord(material, 0U, desc);
}

auto DescriptorDefects::CollisionShapeAt(const std::span<const std::byte> shape)
  -> physics::CollisionShapeAssetDesc
{
  return ReadRecord<physics::CollisionShapeAssetDesc>(shape, 0U);
}

auto DescriptorDefects::SetCollisionShape(std::vector<std::byte>& shape,
  const physics::CollisionShapeAssetDesc& desc) -> void
{
  WriteRecord(shape, 0U, desc);
}

auto DescriptorDefects::CompoundChildAt(const std::span<const std::byte> shape,
  const uint32_t index) -> physics::CompoundShapeChildDesc
{
  return ReadRecord<physics::CompoundShapeChildDesc>(
    shape, CompoundChildOffset(shape, index));
}

auto DescriptorDefects::SetCompoundChild(std::vector<std::byte>& shape,
  const uint32_t index, const physics::CompoundShapeChildDesc& child) -> void
{
  WriteRecord(shape, CompoundChildOffset(shape, index), child);
}

auto DescriptorDefects::MaterialAt(const std::span<const std::byte> material)
  -> render::MaterialAssetDesc
{
  return ReadRecord<render::MaterialAssetDesc>(material, 0U);
}

auto DescriptorDefects::SetMaterial(std::vector<std::byte>& material,
  const render::MaterialAssetDesc& desc) -> void
{
  WriteRecord(material, 0U, desc);
}

auto DescriptorDefects::ShaderReferenceAt(
  const std::span<const std::byte> material, const uint32_t index)
  -> render::ShaderReferenceDesc
{
  return ReadRecord<render::ShaderReferenceDesc>(material,
    sizeof(render::MaterialAssetDesc)
      + (size_t { index } * sizeof(render::ShaderReferenceDesc)));
}

auto DescriptorDefects::SetShaderReference(std::vector<std::byte>& material,
  const uint32_t index, const render::ShaderReferenceDesc& shader) -> void
{
  WriteRecord(material,
    sizeof(render::MaterialAssetDesc)
      + (size_t { index } * sizeof(render::ShaderReferenceDesc)),
    shader);
}

auto DescriptorDefects::ClearSurface(
  std::vector<std::byte>& geometry, const data::SurfaceId& surface) -> void
{
  // A surface identity is a 16-byte value every record that names the
  // surface holds as is, so it is cleared wherever it occurs, whatever the
  // layout around it.
  const auto identity = surface.Bytes();
  const auto pattern = std::as_bytes(std::span(identity));
  auto cleared = false;
  auto at = geometry.begin();
  while ((at = std::search(at, geometry.end(), pattern.begin(), pattern.end()))
    != geometry.end()) {
    at = std::fill_n(at, pattern.size(), std::byte { 0 });
    cleared = true;
  }
  if (!cleared) {
    throw std::invalid_argument(
      "the geometry names no surface " + data::to_string(surface));
  }
  data::StampDescriptorHash(geometry);
}

auto DescriptorDefects::MeshAt(const std::span<const std::byte> geometry,
  const uint32_t lod) -> mesh::MeshDesc
{
  return ReadRecord<mesh::MeshDesc>(geometry, MeshOffset(geometry, lod));
}

auto DescriptorDefects::SetMesh(std::vector<std::byte>& geometry,
  const uint32_t lod, const mesh::MeshDesc& mesh) -> void
{
  WriteRecord(geometry, MeshOffset(geometry, lod), mesh);
}

auto DescriptorDefects::MeshViewAt(const std::span<const std::byte> geometry,
  const uint32_t index) -> mesh::MeshViewDesc
{
  return ReadRecord<mesh::MeshViewDesc>(
    geometry, LodRecordOffset(geometry, index));
}

auto DescriptorDefects::SetMeshView(std::vector<std::byte>& geometry,
  const uint32_t index, const mesh::MeshViewDesc& view) -> void
{
  WriteRecord(geometry, LodRecordOffset(geometry, index), view);
}

auto DescriptorDefects::SurfaceDefaultsAt(
  const std::span<const std::byte> geometry, const uint32_t index)
  -> mesh::SurfaceDesc
{
  return ReadRecord<mesh::SurfaceDesc>(
    geometry, SurfaceDefaultsOffset(geometry, index));
}

auto DescriptorDefects::SetSurfaceDefaults(std::vector<std::byte>& geometry,
  const uint32_t index, const mesh::SurfaceDesc& surface) -> void
{
  WriteRecord(geometry, SurfaceDefaultsOffset(geometry, index), surface);
}

auto DescriptorDefects::DropSurfaceDefaults(std::vector<std::byte>& geometry)
  -> void
{
  // The entry is removed, so the records still end where the string table
  // starts.
  auto desc = ReadRecord<mesh::GeometryAssetDesc>(geometry, 0U);
  if (desc.surface_count == 0U) {
    throw std::invalid_argument("the geometry declares no surface defaults");
  }
  const auto last = SurfaceDefaultsOffset(geometry, desc.surface_count - 1U);
  RequireInBounds(geometry, last, sizeof(mesh::SurfaceDesc));
  const auto entry
    = std::next(geometry.begin(), static_cast<std::ptrdiff_t>(last));
  geometry.erase(entry,
    std::next(entry, static_cast<std::ptrdiff_t>(sizeof(mesh::SurfaceDesc))));
  --desc.surface_count;
  desc.header.strings.offset -= sizeof(mesh::SurfaceDesc);
  WriteRecord(geometry, 0U, desc);
}

auto DescriptorDefects::SetDefaultLodPolicy(
  std::vector<std::byte>& geometry, const mesh::LodPolicyRecord& policy) -> void
{
  EditRecord<mesh::GeometryAssetDesc>(geometry, 0U,
    [&policy](auto& desc) -> void { desc.default_lod_policy = policy; });
}

auto DescriptorDefects::PointNodeTablePastTheEnd(std::vector<std::byte>& scene)
  -> void
{
  const auto size = scene.size();
  EditRecord<world::SceneAssetDesc>(scene, 0U, [size](auto& desc) -> void {
    desc.nodes.count
      = static_cast<uint32_t>(size / sizeof(world::NodeRecord)) + 1U;
  });
}

auto DescriptorDefects::SetSceneFlags(
  std::vector<std::byte>& scene, const uint32_t flags) -> void
{
  EditRecord<world::SceneAssetDesc>(scene, 0U, [flags](auto& desc) -> void {
    desc.flags = static_cast<world::SceneAssetFlags>(flags);
  });
}

auto DescriptorDefects::SetStartingCamera(
  std::vector<std::byte>& scene, const world::NodeRef camera) -> void
{
  EditRecord<world::SceneAssetDesc>(
    scene, 0U, [camera](auto& desc) -> void { desc.starting_camera = camera; });
}

auto DescriptorDefects::NodeAt(const std::span<const std::byte> scene,
  const uint32_t index) -> world::NodeRecord
{
  const auto desc = ReadRecord<world::SceneAssetDesc>(scene, 0U);
  return ReadRecord<world::NodeRecord>(
    scene, ElementOffset(desc.nodes, index, sizeof(world::NodeRecord), "node"));
}

auto DescriptorDefects::SetNode(std::vector<std::byte>& scene,
  const uint32_t index, const world::NodeRecord& node) -> void
{
  const auto desc = ReadRecord<world::SceneAssetDesc>(scene, 0U);
  WriteRecord(scene,
    ElementOffset(desc.nodes, index, sizeof(world::NodeRecord), "node"), node);
}

auto DescriptorDefects::SetComponentTableType(std::vector<std::byte>& scene,
  const data::ComponentType table, const uint32_t type) -> void
{
  EditRecord<world::SceneComponentTableDesc>(scene,
    TableEntryOffset(scene, table),
    [type](auto& entry) -> void { entry.component_type = type; });
}

auto DescriptorDefects::SetComponentEntrySize(std::vector<std::byte>& scene,
  const data::ComponentType type, const uint32_t size) -> void
{
  EditRecord<world::SceneComponentTableDesc>(scene,
    TableEntryOffset(scene, type),
    [size](auto& entry) -> void { entry.table.entry_size = size; });
}

auto DescriptorDefects::ScriptSlotAt(const std::span<const std::byte> scene,
  const uint32_t index) -> script::ScriptSlotRecord
{
  const auto desc = ReadRecord<world::SceneAssetDesc>(scene, 0U);
  return ReadRecord<script::ScriptSlotRecord>(scene,
    ElementOffset(
      desc.script_slots, index, sizeof(script::ScriptSlotRecord), "slot"));
}

auto DescriptorDefects::SetScriptSlot(std::vector<std::byte>& scene,
  const uint32_t index, const script::ScriptSlotRecord& slot) -> void
{
  const auto desc = ReadRecord<world::SceneAssetDesc>(scene, 0U);
  WriteRecord(scene,
    ElementOffset(
      desc.script_slots, index, sizeof(script::ScriptSlotRecord), "slot"),
    slot);
}

auto DescriptorDefects::EnvironmentRecordExtent(
  const std::span<const std::byte> scene,
  const world::EnvironmentComponentType type) -> RecordExtent
{
  const auto block = EnvironmentOffset(scene);
  const auto header
    = ReadRecord<world::SceneEnvironmentBlockHeader>(scene, block);
  auto cursor = block + sizeof(header);
  for (auto i = uint32_t { 0U }; i < header.systems_count; ++i) {
    const auto record
      = ReadRecord<world::SceneEnvironmentSystemRecordHeader>(scene, cursor);
    if (record.system_type == static_cast<uint32_t>(type)) {
      RequireInBounds(scene, cursor, record.record_size);
      return { .offset = cursor, .size = record.record_size };
    }
    cursor += record.record_size;
  }
  throw std::invalid_argument("the scene has no such environment record");
}

auto DescriptorDefects::SetEnvironmentRecordSize(std::vector<std::byte>& scene,
  const world::EnvironmentComponentType type, const uint32_t size) -> void
{
  EditRecord<world::SceneEnvironmentSystemRecordHeader>(scene,
    EnvironmentRecordExtent(scene, type).offset,
    [size](auto& header) -> void { header.record_size = size; });
}

auto DescriptorDefects::SetEnvironmentRecordType(std::vector<std::byte>& scene,
  const world::EnvironmentComponentType record, const uint32_t type) -> void
{
  EditRecord<world::SceneEnvironmentSystemRecordHeader>(scene,
    EnvironmentRecordExtent(scene, record).offset,
    [type](auto& header) -> void { header.system_type = type; });
}

auto DescriptorDefects::SetEnvironmentRecordCount(
  std::vector<std::byte>& scene, const uint32_t count) -> void
{
  EditRecord<world::SceneEnvironmentBlockHeader>(scene,
    EnvironmentOffset(scene),
    [count](auto& header) -> void { header.systems_count = count; });
}

auto DescriptorDefects::DropEnvironmentBlock(std::vector<std::byte>& scene)
  -> void
{
  scene.resize(EnvironmentOffset(scene));
  data::StampDescriptorHash(scene);
}

auto DescriptorDefects::SetSidecarScene(
  std::vector<std::byte>& sidecar, const data::AssetKey& scene) -> void
{
  EditRecord<physics::PhysicsSceneAssetDesc>(sidecar, 0U,
    [&scene](auto& desc) -> void { desc.target_scene_key = scene; });
}

auto DescriptorDefects::SetSidecarNodeCount(
  std::vector<std::byte>& sidecar, const uint32_t count) -> void
{
  EditRecord<physics::PhysicsSceneAssetDesc>(sidecar, 0U,
    [count](auto& desc) -> void { desc.target_node_count = count; });
}

auto DescriptorDefects::SetSidecarBackend(std::vector<std::byte>& sidecar,
  const physics::PhysicsBackend backend) -> void
{
  EditRecord<physics::PhysicsSceneAssetDesc>(
    sidecar, 0U, [backend](auto& desc) -> void { desc.backend = backend; });
}

auto DescriptorDefects::CorruptSidecarSceneLayout(
  std::vector<std::byte>& sidecar) -> void
{
  EditRecord<physics::PhysicsSceneAssetDesc>(sidecar, 0U,
    [](auto& desc) -> void { desc.target_scene_layout_hash[0] ^= 0xFFU; });
}

auto DescriptorDefects::SetBindingEntrySize(std::vector<std::byte>& sidecar,
  const physics::PhysicsBindingType type, const uint32_t size) -> void
{
  EditRecord<physics::PhysicsComponentTableDesc>(sidecar,
    BindingEntryOffset(sidecar, type),
    [size](auto& entry) -> void { entry.table.entry_size = size; });
}

auto DescriptorDefects::SetBindingTableType(std::vector<std::byte>& sidecar,
  const physics::PhysicsBindingType table, const uint32_t type) -> void
{
  EditRecord<physics::PhysicsComponentTableDesc>(
    sidecar, BindingEntryOffset(sidecar, table), [type](auto& entry) -> void {
      entry.binding_type = static_cast<physics::PhysicsBindingType>(type);
    });
}

auto DescriptorDefects::LodRecordOffset(
  const std::span<const std::byte> geometry, const std::optional<uint32_t> view)
  -> size_t
{
  // Each LOD's mesh is followed by its procedural parameters, if any, then
  // by its submeshes, each followed by its views.
  const auto desc = ReadRecord<mesh::GeometryAssetDesc>(geometry, 0U);
  auto at = sizeof(desc);
  auto remaining = view;
  for (auto lod = uint32_t { 0U }; lod < desc.lod_count; ++lod) {
    const auto lod_mesh = ReadRecord<mesh::MeshDesc>(geometry, at);
    at += sizeof(lod_mesh);
    if (lod_mesh.IsProcedural()) {
      at += lod_mesh.info.procedural.params_size;
    }
    for (auto i = uint32_t { 0U }; i < lod_mesh.submesh_count; ++i) {
      const auto submesh = ReadRecord<mesh::SubMeshDesc>(geometry, at);
      at += sizeof(submesh);
      if (remaining.has_value()) {
        if (*remaining < submesh.mesh_view_count) {
          return at + (size_t { *remaining } * sizeof(mesh::MeshViewDesc));
        }
        *remaining -= submesh.mesh_view_count;
      }
      at += size_t { submesh.mesh_view_count } * sizeof(mesh::MeshViewDesc);
    }
  }
  if (view.has_value()) {
    throw std::invalid_argument("the geometry has no such mesh view");
  }
  return at;
}

auto DescriptorDefects::SurfaceDefaultsOffset(
  const std::span<const std::byte> geometry, const uint32_t index) -> size_t
{
  const auto desc = ReadRecord<mesh::GeometryAssetDesc>(geometry, 0U);
  if (index >= desc.surface_count) {
    throw std::invalid_argument("the geometry has no such surface defaults");
  }
  return LodRecordOffset(geometry, std::nullopt)
    + (size_t { index } * sizeof(mesh::SurfaceDesc));
}

auto DescriptorDefects::RecordOffset(const std::span<const std::byte> scene,
  const data::ComponentType type, const uint32_t index, const size_t size)
  -> size_t
{
  const auto entry = ReadRecord<world::SceneComponentTableDesc>(
    scene, TableEntryOffset(scene, type));
  const auto at = ElementOffset(entry.table, index, size, "component");
  RequireInBounds(scene, at, size);
  return at;
}

auto DescriptorDefects::TableEntryOffset(const std::span<const std::byte> scene,
  const data::ComponentType type) -> size_t
{
  const auto desc = ReadRecord<world::SceneAssetDesc>(scene, 0U);
  for (auto i = uint32_t { 0U }; i < desc.component_table_count; ++i) {
    const auto at = static_cast<size_t>(desc.component_table_directory_offset)
      + (size_t { i } * sizeof(world::SceneComponentTableDesc));
    if (ReadRecord<world::SceneComponentTableDesc>(scene, at).component_type
      == static_cast<uint32_t>(type)) {
      return at;
    }
  }
  throw std::invalid_argument("the scene has no such component table");
}

auto DescriptorDefects::BindingOffset(const std::span<const std::byte> sidecar,
  const physics::PhysicsBindingType type, const uint32_t index,
  const size_t size) -> size_t
{
  const auto entry = ReadRecord<physics::PhysicsComponentTableDesc>(
    sidecar, BindingEntryOffset(sidecar, type));
  if (index >= entry.table.count || entry.table.entry_size != size) {
    throw std::invalid_argument("the sidecar has no such binding");
  }
  auto at = static_cast<size_t>(entry.table.offset);
  if (type == physics::PhysicsBindingType::kSoftBody) {
    for (auto i = uint32_t { 0U }; i < index; ++i) {
      const auto body = ReadRecord<physics::SoftBodyBindingRecord>(sidecar, at);
      at += sizeof(body)
        + ((size_t { body.pinned_vertex_count } + body.kinematic_vertex_count)
          * sizeof(uint32_t));
    }
  } else {
    at += static_cast<size_t>(index) * size;
  }
  RequireInBounds(sidecar, at, size);
  return at;
}

auto DescriptorDefects::BindingEntryOffset(
  const std::span<const std::byte> sidecar,
  const physics::PhysicsBindingType type) -> size_t
{
  const auto desc = ReadRecord<physics::PhysicsSceneAssetDesc>(sidecar, 0U);
  for (auto i = uint32_t { 0U }; i < desc.component_table_count; ++i) {
    const auto at = static_cast<size_t>(desc.component_table_directory_offset)
      + (size_t { i } * sizeof(physics::PhysicsComponentTableDesc));
    if (ReadRecord<physics::PhysicsComponentTableDesc>(sidecar, at).binding_type
      == type) {
      return at;
    }
  }
  throw std::invalid_argument("the sidecar has no such binding table");
}

} // namespace oxygen::cooker::testing
