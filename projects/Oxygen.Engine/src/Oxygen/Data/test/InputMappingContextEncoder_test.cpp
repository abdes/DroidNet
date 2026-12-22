//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Data/InputMappingContextEncoder.h

#include <cstdint>
#include <optional>

#include <Oxygen/Content/Loaders/InputMappingContextLoader.h>
#include <Oxygen/Cooker/testing/ProductLoad.h>
#include <Oxygen/Cooker/testing/ProductRefusal.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/InputMappingContextAsset.h>
#include <Oxygen/Data/InputMappingContextEncoder.h>
#include <Oxygen/Data/PakFormat_input.h>
#include <Oxygen/Testing/GTest.h>

namespace {

namespace data = oxygen::data;
namespace input = oxygen::data::pak::input;
using data::EncodeInputMappingContext;
using data::InputMappingContextContent;
using oxygen::content::loaders::LoadInputMappingContextAsset;
using oxygen::cooker::testing::InputContextRefusal;
using oxygen::cooker::testing::LoadDescriptor;

auto Dash() -> data::AssetKey
{
  return data::AssetKey::FromVirtualPath("/Game/Dash.oiact");
}

//! A context `Gameplay` of priority 7 that maps nothing.
auto Gameplay() -> InputMappingContextContent
{
  auto content = InputMappingContextContent {};
  content.record.header.name_offset = content.strings.Add("Gameplay");
  content.record.default_priority = 7;
  return content;
}

//! `Gameplay` with Dash on `Space` when pressed, and on `LeftCtrl` through a
//! combo of the one step Dash.
auto DashingGameplay() -> InputMappingContextContent
{
  auto content = Gameplay();
  content.triggers = {
    { .type = input::InputTriggerType::kPressed },
    { .type = input::InputTriggerType::kCombo, .aux_count = 1U },
  };
  content.trigger_aux = {
    { .action_asset_key = Dash(), .time_to_complete_ns = 5U },
  };
  content.mappings = {
    {
      .action_asset_key = Dash(),
      .slot_name_offset = content.strings.Add("Space"),
      .trigger_start_index = 0U,
      .trigger_count = 1U,
    },
    {
      .action_asset_key = Dash(),
      .slot_name_offset = content.strings.Add("LeftCtrl"),
      .trigger_start_index = 1U,
      .trigger_count = 1U,
    },
  };
  return content;
}

NOLINT_TEST(InputMappingContextEncoderTest, ContextWithoutMappingsReadsBack)
{
  const auto bytes = EncodeInputMappingContext(Gameplay());

  EXPECT_EQ(InputContextRefusal(bytes), std::nullopt);
  const auto read = LoadDescriptor(
    bytes, data::AssetReferences {}, LoadInputMappingContextAsset);
  EXPECT_EQ(read->GetAssetName(), "Gameplay");
  EXPECT_EQ(read->GetDefaultPriority(), 7);
  EXPECT_TRUE(read->GetMappings().empty());
  EXPECT_TRUE(read->GetTriggers().empty());
  EXPECT_TRUE(read->GetTriggerAuxRecords().empty());
}

//! Each table reads back in order: the mappings with their slots, the
//! triggers and the steps of the combos.
NOLINT_TEST(InputMappingContextEncoderTest, TablesReadBackInOrder)
{
  const auto references = data::AssetReferences::Create({},
    {
      {
        .key = Dash(),
        .kind = data::KeyReferenceKind::kAsset,
        .expected_type = data::AssetType::kInputAction,
      },
    });
  ASSERT_HAS_VALUE(references);

  const auto bytes = EncodeInputMappingContext(DashingGameplay());

  EXPECT_EQ(InputContextRefusal(bytes), std::nullopt);
  const auto read
    = LoadDescriptor(bytes, *references, LoadInputMappingContextAsset);
  ASSERT_EQ(read->GetMappings().size(), 2U);
  EXPECT_EQ(
    read->TryGetString(read->GetMappings().front().slot_name_offset), "Space");
  EXPECT_EQ(read->TryGetString(read->GetMappings().back().slot_name_offset),
    "LeftCtrl");
  ASSERT_EQ(read->GetTriggers().size(), 2U);
  EXPECT_EQ(
    read->GetTriggers().front().type, input::InputTriggerType::kPressed);
  EXPECT_EQ(read->GetTriggers().back().type, input::InputTriggerType::kCombo);
  ASSERT_EQ(read->GetTriggerAuxRecords().size(), 1U);
  EXPECT_EQ(read->GetTriggerAuxRecords().front().action_asset_key, Dash());
  EXPECT_EQ(read->GetTriggerAuxRecords().front().time_to_complete_ns, 5U);
}

//! The type and version are the format's, and the tables those of the
//! content, whatever the record says.
NOLINT_TEST(InputMappingContextEncoderTest, HeaderAndTablesComeFromTheContent)
{
  auto content = DashingGameplay();
  content.record.header.asset_type
    = static_cast<uint8_t>(data::AssetType::kScene);
  content.record.header.version = 0U;
  const auto stray
    = input::InputDataTable { .offset = 1U, .count = 9U, .entry_size = 3U };
  content.record.mappings = stray;
  content.record.triggers = stray;
  content.record.trigger_aux = stray;

  EXPECT_EQ(EncodeInputMappingContext(content),
    EncodeInputMappingContext(DashingGameplay()));
}

} // namespace
