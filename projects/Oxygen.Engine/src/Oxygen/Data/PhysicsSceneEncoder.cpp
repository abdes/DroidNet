//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/DescriptorStrings.h>
#include <Oxygen/Data/Internal/DescriptorBytes.h>
#include <Oxygen/Data/PakFormat_core.h>
#include <Oxygen/Data/PakFormat_physics.h>
#include <Oxygen/Data/PhysicsSceneEncoder.h>

namespace oxygen::data {

namespace {

  namespace physics = pak::physics;
  using internal::AppendBytes;
  using internal::AppendRecord;
  using internal::AppendRecords;
  using internal::ToField32;
  using physics::PhysicsBindingType;

  //! One binding table: its type, its row size and its encoded rows.
  struct Table final {
    PhysicsBindingType type = PhysicsBindingType::kUnknown;
    uint32_t row_size = 0U;
    std::size_t count = 0U;
    std::vector<std::byte> bytes;
  };

  //! The table of `records`, in the order of the key `order` gives each.
  template <typename Record, typename Order>
  auto TableOf(const PhysicsBindingType type, std::vector<Record> records,
    const Order& order) -> Table
  {
    std::ranges::stable_sort(records, {}, order);
    auto table = Table {
      .type = type,
      .row_size = sizeof(Record),
      .count = records.size(),
      .bytes = {},
    };
    AppendRecords(table.bytes, std::span<const Record> { records });
    return table;
  }

  //! The table of `bodies` by node, each record followed by its vertex lists.
  auto SoftBodyTable(std::vector<SoftBodyBinding> bodies) -> Table
  {
    std::ranges::stable_sort(
      bodies, {}, [](const SoftBodyBinding& body) -> auto {
        return body.record.node_index;
      });
    auto table = Table {
      .type = PhysicsBindingType::kSoftBody,
      .row_size = sizeof(physics::SoftBodyBindingRecord),
      .count = bodies.size(),
      .bytes = {},
    };
    for (auto& [record, vertices] : bodies) {
      // The pinned list comes first, at an offset from the record's start; an
      // empty list has no offset.
      auto end = uint64_t { sizeof(record) };
      const auto place = [&end](const std::vector<uint32_t>& list) -> uint32_t {
        if (list.empty()) {
          return 0U;
        }
        return ToField32(
          std::exchange(end, end + (list.size() * sizeof(uint32_t))),
          "a soft body's vertex list offset");
      };
      constexpr auto kCount = "a soft body's vertex count";
      record.pinned_vertex_count = ToField32(vertices.pinned.size(), kCount);
      record.pinned_vertex_byte_offset = place(vertices.pinned);
      record.kinematic_vertex_count
        = ToField32(vertices.kinematic.size(), kCount);
      record.kinematic_vertex_byte_offset = place(vertices.kinematic);
      AppendRecord(table.bytes, record);
      AppendRecords(table.bytes, std::span<const uint32_t> { vertices.pinned });
      AppendRecords(
        table.bytes, std::span<const uint32_t> { vertices.kinematic });
    }
    return table;
  }

  //! Adds to `tables` the table of `vehicles` by node, and that of their
  //! wheels, in which each vehicle's slice follows the previous one's.
  auto AddVehicleTables(
    std::vector<Table>& tables, std::vector<VehicleBinding> vehicles) -> void
  {
    std::ranges::stable_sort(
      vehicles, {}, [](const VehicleBinding& vehicle) -> auto {
        return vehicle.record.node_index;
      });
    auto vehicle_table = Table {
      .type = PhysicsBindingType::kVehicle,
      .row_size = sizeof(physics::VehicleBindingRecord),
      .count = vehicles.size(),
      .bytes = {},
    };
    auto wheel_table = Table {
      .type = PhysicsBindingType::kVehicleWheel,
      .row_size = sizeof(physics::VehicleWheelBindingRecord),
      .count = 0U,
      .bytes = {},
    };
    for (auto& [record, wheels] : vehicles) {
      std::ranges::stable_sort(wheels, {},
        [](const physics::VehicleWheelBindingRecord& wheel) -> auto {
          return std::tuple { wheel.axle_index, std::to_underlying(wheel.side),
            wheel.wheel_node_index };
        });
      record.wheel_slice_offset
        = ToField32(wheel_table.count, "a vehicle's wheel slice offset");
      record.wheel_slice_count
        = ToField32(wheels.size(), "a vehicle's wheel count");
      wheel_table.count += wheels.size();
      for (auto& wheel : wheels) {
        wheel.vehicle_node_index = record.node_index;
        AppendRecord(wheel_table.bytes, wheel);
      }
      AppendRecord(vehicle_table.bytes, record);
    }
    tables.push_back(std::move(vehicle_table));
    tables.push_back(std::move(wheel_table));
  }

  //! The tables of `content` that hold bindings, in type order.
  auto TablesOf(PhysicsSceneContent content) -> std::vector<Table>
  {
    const auto by_node
      = [](const auto& record) -> auto { return record.node_index; };
    auto tables = std::vector<Table> {};
    tables.push_back(TableOf(PhysicsBindingType::kRigidBody,
      std::move(content.rigid_bodies), by_node));
    tables.push_back(TableOf(
      PhysicsBindingType::kCollider, std::move(content.colliders), by_node));
    tables.push_back(TableOf(
      PhysicsBindingType::kCharacter, std::move(content.characters), by_node));
    tables.push_back(SoftBodyTable(std::move(content.soft_bodies)));
    tables.push_back(
      TableOf(PhysicsBindingType::kJoint, std::move(content.joints),
        [](const physics::JointBindingRecord& joint) -> auto {
          return std::tuple { joint.node_index_a, joint.node_index_b };
        }));
    AddVehicleTables(tables, std::move(content.vehicles));
    tables.push_back(TableOf(
      PhysicsBindingType::kAggregate, std::move(content.aggregates), by_node));

    std::erase_if(
      tables, [](const Table& table) -> bool { return table.count == 0U; });
    std::ranges::sort(tables, {}, &Table::type);
    return tables;
  }

} // namespace

auto EncodePhysicsScene(PhysicsSceneContent content) -> std::vector<std::byte>
{
  auto desc = physics::PhysicsSceneAssetDesc {};
  desc.header.asset_type = static_cast<uint8_t>(AssetType::kPhysicsScene);
  desc.header.version = physics::kPhysicsSceneAssetVersion;
  auto strings = DescriptorStringsBuilder {};
  desc.header.name_offset = strings.Add(content.name);
  desc.target_scene_key = content.target_scene_key;
  desc.target_node_count = content.target_node_count;
  desc.backend = content.backend;
  std::ranges::copy(
    content.target_node_layout_hash, std::begin(desc.target_scene_layout_hash));

  const auto tables = TablesOf(std::move(content));
  desc.component_table_count
    = ToField32(tables.size(), "the sidecar's binding table count");
  desc.component_table_directory_offset = tables.empty() ? 0U : sizeof(desc);

  auto bytes = std::vector<std::byte> {};
  AppendRecord(bytes, desc);
  auto offset = uint64_t { sizeof(desc) }
    + (tables.size() * sizeof(physics::PhysicsComponentTableDesc));
  for (const auto& table : tables) {
    AppendRecord(bytes,
      physics::PhysicsComponentTableDesc {
        .binding_type = table.type,
        .table = {
          .offset = offset,
          .count = ToField32(table.count, "a binding table's row count"),
          .entry_size = table.row_size,
        },
      });
    offset += table.bytes.size();
  }
  for (const auto& table : tables) {
    AppendBytes(bytes, table.bytes);
  }
  AppendDescriptorStrings(bytes, strings);
  return bytes;
}

} // namespace oxygen::data
