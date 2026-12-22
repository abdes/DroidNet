//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <vector>

#include <Oxygen/Cooker/testing/ProductRefusal.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/ComponentType.h>
#include <Oxygen/Data/DescriptorStrings.h>
#include <Oxygen/Data/PakFormat_scripting.h>
#include <Oxygen/Data/PakFormat_world.h>
#include <Oxygen/Data/SceneAsset.h>
#include <Oxygen/Data/SceneEncoder.h>
#include <Oxygen/Data/SceneIds.h>
#include <Oxygen/Data/SceneRecordDefaults.h>
#include <Oxygen/Serio/ByteReader.h>
#include <Oxygen/Serio/Testing/TestBytes.h>
#include <Oxygen/Serio/Types.h>
#include <Oxygen/Testing/GTest.h>

namespace {

namespace data = oxygen::data;
namespace script = oxygen::data::pak::scripting;
namespace world = oxygen::data::pak::world;
using data::ComponentType;
using data::EncodeScene;
using data::SceneAsset;
using data::SceneContent;
using data::SceneTable;
using oxygen::cooker::testing::SceneRefusal;
using oxygen::serio::testing::BytesEqual;

auto Key(const char* path) -> data::AssetKey
{
  return data::AssetKey::FromVirtualPath(path);
}

//! The records of a scene of a root and a camera below it, with a script on
//! each: the root's has one parameter, the camera's first slot none and its
//! second two.
class SceneEncoderTest : public ::testing::Test {
protected:
  SceneEncoderTest()
  {
    nodes_.at(0).node_id = data::NodeId::FromStableIdentity("root");
    nodes_.at(0).scene_name_offset = strings_.Add("root");
    nodes_.at(1).node_id = data::NodeId::FromStableIdentity("eye");
    nodes_.at(1).scene_name_offset = strings_.Add("eye");
    renderables_.at(0).geometry_key = Key("/Game/Crate.ogeo");
    cameras_.at(0).node_index = 1U;
    components_ = {
      {
        { .node_index = 0U, .slot_start_index = 0U, .slot_count = 1U },
        { .node_index = 1U, .slot_start_index = 1U, .slot_count = 2U },
      },
    };
    slots_ = { Slot("a", 1U), Slot("b", 0U), Slot("c", 2U) };
    params_ = { Param("speed", 1.0F), Param("near", 2.0F), Param("far", 3.0F) };
  }

  static auto Slot(const char* identity, const uint32_t params)
    -> script::ScriptSlotRecord
  {
    return {
      .slot_id = data::ScriptSlotId::FromStableIdentity(identity),
      .script_asset_key = Key("/Game/Spin.oscript"),
      .params_count = params,
    };
  }

  auto Param(const char* key, const float value) -> script::ScriptParamRecord
  {
    auto param = script::ScriptParamRecord {};
    param.key_offset = strings_.Add(key);
    param.type = script::ScriptParamType::kFloat;
    param.value.as_float = value;
    return param;
  }

  [[nodiscard]] auto Content() const -> SceneContent
  {
    return {
      .name = "Main",
      .starting_camera = { .node_index = 1U },
      .nodes = nodes_,
      .strings = strings_,
      .tables = {
        SceneTable::Of<world::RenderableRecord>(renderables_),
        SceneTable::Of<world::PerspectiveCameraRecord>(cameras_),
        SceneTable::Of<script::ScriptingComponentRecord>(components_),
      },
      .script_slots = slots_,
      .script_params = params_,
      .environment = { std::as_bytes(std::span { &fog_, 1U }) },
    };
  }

  std::array<world::NodeRecord, 2> nodes_ {};
  data::DescriptorStringsBuilder strings_;
  std::array<world::RenderableRecord, 1> renderables_ {};
  std::array<world::PerspectiveCameraRecord, 1> cameras_ {
    world::MakeDefaultRecord<world::PerspectiveCameraRecord>(),
  };
  std::array<script::ScriptingComponentRecord, 2> components_ {};
  std::array<script::ScriptSlotRecord, 3> slots_ {};
  std::array<script::ScriptParamRecord, 3> params_ {};
  world::FogEnvironmentRecord fog_ {};
};

//! The component types the directory of the scene `bytes` lists, in order.
auto DirectoryTypes(const std::vector<std::byte>& bytes)
  -> std::vector<ComponentType>
{
  using oxygen::serio::ByteOffset;
  using oxygen::serio::CopyAt;
  const auto desc = CopyAt<world::SceneAssetDesc>(bytes).value();
  auto types = std::vector<ComponentType> {};
  for (uint32_t index = 0U; index < desc.component_table_count; ++index) {
    const auto entry = CopyAt<world::SceneComponentTableDesc>(bytes,
      ByteOffset { desc.component_table_directory_offset
        + (uint64_t { index } * sizeof(world::SceneComponentTableDesc)) });
    types.push_back(static_cast<ComponentType>(entry.value().component_type));
  }
  return types;
}

//! The product reader accepts the encoded scene and reads back what it holds.
NOLINT_TEST_F(SceneEncoderTest, ReadsBack)
{
  const auto bytes = EncodeScene(Content());

  EXPECT_EQ(SceneRefusal(bytes), std::nullopt);
  const auto scene = SceneAsset(Key("/Game/Main.oscene"), bytes);
  EXPECT_EQ(scene.GetAssetName(), "Main");
  EXPECT_FALSE(scene.IsModelScene());
  ASSERT_EQ(scene.GetNodes().size(), 2U);
  EXPECT_EQ(scene.GetNodeName(scene.GetNode(1U)), "eye");
  const auto camera = scene.GetStartingCamera();
  ASSERT_HAS_VALUE(camera);
  EXPECT_EQ(camera->node_index, 1U);
  const auto* const renderable
    = scene.FindComponent<world::RenderableRecord>(0U);
  ASSERT_THAT(renderable, ::testing::NotNull());
  EXPECT_EQ(renderable->geometry_key, Key("/Game/Crate.ogeo"));
  ASSERT_EQ(scene.GetEnvironmentSystemRecords().size(), 1U);
  EXPECT_THAT(scene.GetEnvironmentSystemRecords().front().bytes,
    BytesEqual(std::as_bytes(std::span { &fog_, 1U })));
}

//! Each slot takes the next of the parameters, whatever place its record
//! names, and a slot without any names none.
NOLINT_TEST_F(SceneEncoderTest, SlotsTakeTheirParametersInOrder)
{
  slots_.at(0).params_array_offset = 0xBADU;

  const auto bytes = EncodeScene(Content());

  const auto scene = SceneAsset(Key("/Game/Main.oscene"), bytes);
  const auto slots = scene.ReadScriptSlots(0U, 3U);
  EXPECT_EQ(slots.at(1).params_array_offset, 0U);
  const auto first = scene.ReadScriptParameters(slots.at(0));
  const auto last = scene.ReadScriptParameters(slots.at(2));
  ASSERT_EQ(first.size(), 1U);
  ASSERT_EQ(last.size(), 2U);
  EXPECT_FLOAT_EQ(first.front().value.as_float, 1.0F);
  EXPECT_FLOAT_EQ(last.front().value.as_float, 2.0F);
  EXPECT_FLOAT_EQ(last.back().value.as_float, 3.0F);
  EXPECT_EQ(scene.GetStrings().TryGet(last.back().key_offset), "far");
}

//! The directory lists the tables in the content's order, without the ones
//! that hold no record.
NOLINT_TEST_F(SceneEncoderTest, DirectoryKeepsTheOrderOfFilledTables)
{
  auto content = Content();
  content.tables.insert(
    content.tables.begin(), SceneTable::Of<world::PointLightRecord>({}));
  auto reversed = content;
  std::ranges::reverse(reversed.tables);

  EXPECT_THAT(DirectoryTypes(EncodeScene(content)),
    ::testing::ElementsAre(ComponentType::kRenderable,
      ComponentType::kPerspectiveCamera, ComponentType::kScripting));
  EXPECT_THAT(DirectoryTypes(EncodeScene(reversed)),
    ::testing::ElementsAre(ComponentType::kScripting,
      ComponentType::kPerspectiveCamera, ComponentType::kRenderable));
  EXPECT_EQ(SceneRefusal(EncodeScene(reversed)), std::nullopt);
}

//! A scene of nothing still ends with an environment block.
NOLINT_TEST_F(SceneEncoderTest, EmptySceneReadsBack)
{
  const auto bytes = EncodeScene({
    .name = "Empty",
    .flags = world::SceneAssetFlags::kModelScene,
  });

  EXPECT_EQ(SceneRefusal(bytes), std::nullopt);
  const auto scene = SceneAsset(Key("/Game/Empty.oscene"), bytes);
  EXPECT_TRUE(scene.IsModelScene());
  EXPECT_TRUE(scene.GetNodes().empty());
  EXPECT_FALSE(scene.GetStartingCamera().has_value());
  EXPECT_EQ(scene.GetEnvironmentBlockHeader().byte_size,
    sizeof(world::SceneEnvironmentBlockHeader));
}

//! Content no layout can hold is a producer's mistake, refused where it is
//! encoded.
NOLINT_TEST_F(SceneEncoderTest, RefusesWhatItCannotLayOut)
{
  auto of_a_table_twice = Content();
  of_a_table_twice.tables.push_back(of_a_table_twice.tables.front());
  auto of_too_few_params = Content();
  of_too_few_params.script_params = std::span { params_ }.first(2U);
  auto of_unowned_params = Content();
  of_unowned_params.script_slots = {};
  auto of_a_short_record = Content();
  of_a_short_record.environment.front()
    = of_a_short_record.environment.front().first(sizeof(fog_) - 1U);
  auto of_no_record = Content();
  of_no_record.environment.emplace_back();

  EXPECT_THROW(
    static_cast<void>(EncodeScene(of_a_table_twice)), std::invalid_argument);
  EXPECT_THROW(
    static_cast<void>(EncodeScene(of_too_few_params)), std::invalid_argument);
  EXPECT_THROW(
    static_cast<void>(EncodeScene(of_unowned_params)), std::invalid_argument);
  EXPECT_THROW(
    static_cast<void>(EncodeScene(of_a_short_record)), std::invalid_argument);
  EXPECT_THROW(
    static_cast<void>(EncodeScene(of_no_record)), std::invalid_argument);
}

} // namespace
