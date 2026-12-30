//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Data/ScriptEncoder.h

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include <Oxygen/Content/Loaders/ScriptLoader.h>
#include <Oxygen/Cooker/testing/ProductLoad.h>
#include <Oxygen/Cooker/testing/ProductRefusal.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/PakFormat_scripting.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Data/ScriptEncoder.h>
#include <Oxygen/Testing/GTest.h>

namespace {

namespace data = oxygen::data;
using data::EncodeScript;
using data::ScriptContent;
using data::ScriptParam;
using oxygen::content::loaders::LoadScriptAsset;
using oxygen::cooker::testing::LoadDescriptor;
using oxygen::cooker::testing::ScriptRefusal;

//! A script `Spin` whose source is only external.
auto Spin() -> ScriptContent
{
  auto content = ScriptContent {};
  content.record.header.name_offset = content.strings.Add("Spin");
  content.record.external_source_path_offset
    = content.strings.Add("/Game/Spin.lua");
  return content;
}

//! Declares the parameter `key` of `content`, with the default `value`.
auto Declare(ScriptContent& content, const std::string_view key,
  const ScriptParam& value) -> void
{
  const auto rows = data::EncodeScriptDeclarations(
    { .params = { { std::string { key }, value } } }, content.strings);
  if (!rows.has_value()) {
    throw std::invalid_argument("the test declares an invalid parameter");
  }
  content.declarations.insert(
    content.declarations.end(), rows->begin(), rows->end());
}

NOLINT_TEST(ScriptEncoderTest, ScriptWithoutParametersReadsBack)
{
  const auto bytes = EncodeScript(Spin());

  EXPECT_EQ(ScriptRefusal(bytes), std::nullopt);
  const auto read
    = LoadDescriptor(bytes, data::AssetReferences {}, LoadScriptAsset);
  EXPECT_EQ(read->GetAssetName(), "Spin");
  EXPECT_EQ(read->TryGetExternalSourcePath(), "/Game/Spin.lua");
  EXPECT_EQ(read->ParametersCount(), 0U);
}

//! The parameters follow the record in declaration order, each with its value.
NOLINT_TEST(ScriptEncoderTest, ParametersReadBackInOrder)
{
  auto content = Spin();
  Declare(content, "speed", 2.0F);
  Declare(content, "label", std::string { "fast" });

  const auto bytes = EncodeScript(content);

  EXPECT_EQ(ScriptRefusal(bytes), std::nullopt);
  const auto read
    = LoadDescriptor(bytes, data::AssetReferences {}, LoadScriptAsset);
  ASSERT_EQ(read->ParametersCount(), 2U);
  EXPECT_EQ(read->Parameters().front().key, "speed");
  EXPECT_EQ(read->Parameters().back().key, "label");
  EXPECT_EQ(read->GetParameter("speed"), ScriptParam { 2.0F });
  EXPECT_EQ(
    read->GetParameter("label"), ScriptParam { std::string { "fast" } });
}

//! State and messages read back as they were declared. A message can have no
//! values, and a value knows whether it has a default.
NOLINT_TEST(ScriptEncoderTest, DeclarationsReadBack)
{
  const auto declarations = data::ScriptDeclarations {
    .params = { { "speed", 2.0F } },
    .state = { { "health", 5.0F }, { "target", data::ScriptNodeParam {} } },
    .hears = {
      {
        .name = "hit",
        .values = {
          { .name = "harm", .usual = 0.0F, .has_default = false },
          { .name = "by", .usual = std::string { "a spark" }, .has_default = true },
        },
      },
      { .name = "stop", .values = {} },
    },
    .says = { { .name = "fallen", .values = {} } },
  };
  auto content = Spin();
  auto rows = data::EncodeScriptDeclarations(declarations, content.strings);
  ASSERT_TRUE(rows.has_value());
  content.declarations = std::move(*rows);

  const auto bytes = EncodeScript(content);

  EXPECT_EQ(ScriptRefusal(bytes), std::nullopt);
  const auto read
    = LoadDescriptor(bytes, data::AssetReferences {}, LoadScriptAsset);
  EXPECT_EQ(read->Declarations(), declarations);
}

//! A name that a descriptor cannot hold is refused, and named.
NOLINT_TEST(ScriptEncoderTest, NameThatCannotBeStoredIsRefused)
{
  auto strings = data::DescriptorStringsBuilder {};
  const auto message = data::EncodeScriptDeclarations(
    { .says = { { .name = "", .values = {} } } }, strings);
  const auto value = data::EncodeScriptDeclarations(
    { .state = { { std::string { "a\0b", 3 }, 1.0F } } }, strings);

  ASSERT_FALSE(message.has_value());
  EXPECT_EQ(message.error(), "");
  ASSERT_FALSE(value.has_value());
  EXPECT_EQ(value.error(), std::string("a\0b", 3));
}

//! A record read from another descriptor keeps that one's type, version and
//! table; the encoder writes those of the script it encodes.
NOLINT_TEST(ScriptEncoderTest, HeaderAndTableComeFromTheContent)
{
  auto content = Spin();
  content.record.header.asset_type
    = static_cast<uint8_t>(data::AssetType::kScene);
  content.record.header.version = 0U;
  content.record.declarations = { .offset = 1U, .count = 9U, .entry_size = 3U };

  EXPECT_EQ(EncodeScript(content), EncodeScript(Spin()));
}

} // namespace
