//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Data/InputActionEncoder.h

#include <cstdint>
#include <optional>

#include <Oxygen/Content/Loaders/InputActionLoader.h>
#include <Oxygen/Cooker/testing/ProductLoad.h>
#include <Oxygen/Cooker/testing/ProductRefusal.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/InputActionAsset.h>
#include <Oxygen/Data/InputActionEncoder.h>
#include <Oxygen/Data/PakFormat_input.h>
#include <Oxygen/Testing/GTest.h>

namespace {

namespace data = oxygen::data;
namespace input = oxygen::data::pak::input;
using data::EncodeInputAction;
using data::InputActionContent;
using oxygen::content::loaders::LoadInputActionAsset;
using oxygen::cooker::testing::InputActionRefusal;
using oxygen::cooker::testing::LoadDescriptor;

//! An action `Move` of two axes, which consumes its input.
auto Move() -> InputActionContent
{
  auto content = InputActionContent {};
  content.record.header.name_offset = content.strings.Add("Move");
  content.record.value_type = input::InputActionValueType::kAxis2D;
  content.record.flags = input::InputActionAssetFlags::kConsumesInput;
  return content;
}

NOLINT_TEST(InputActionEncoderTest, ActionReadsBack)
{
  const auto bytes = EncodeInputAction(Move());

  EXPECT_EQ(InputActionRefusal(bytes), std::nullopt);
  const auto read
    = LoadDescriptor(bytes, data::AssetReferences {}, LoadInputActionAsset);
  EXPECT_EQ(read->GetAssetName(), "Move");
  EXPECT_EQ(read->GetValueType(), input::InputActionValueType::kAxis2D);
  EXPECT_EQ(read->GetFlags(), input::InputActionAssetFlags::kConsumesInput);
}

//! The type and version are the format's, whatever the record says.
NOLINT_TEST(InputActionEncoderTest, HeaderIsTheFormats)
{
  auto content = Move();
  content.record.header.asset_type
    = static_cast<uint8_t>(data::AssetType::kScene);
  content.record.header.version = 0U;

  EXPECT_EQ(EncodeInputAction(content), EncodeInputAction(Move()));
}

} // namespace
