//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include <Oxygen/Data/CookedFormatError.h>
#include <Oxygen/Data/PakFormat_scripting.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::data::CookedDefect;
using oxygen::data::CookedFormatError;
using oxygen::data::ReadScriptParamDeclarations;
using oxygen::data::pak::scripting::ScriptAssetDesc;
using oxygen::data::pak::scripting::ScriptDataTable;
using oxygen::data::pak::scripting::ScriptParamRecord;
using oxygen::data::pak::scripting::ScriptParamType;

//! A float declaration: its key is the string at `key_offset`.
struct FloatParam final {
  uint32_t key_offset = 0U;
  float value = 0.0F;
};

auto FloatDeclaration(const FloatParam& param) -> ScriptParamRecord
{
  auto record = ScriptParamRecord {};
  record.key_offset = param.key_offset;
  record.type = ScriptParamType::kFloat;
  record.value.as_float = param.value;
  return record;
}

//! The bytes of a script descriptor up to its string table: the fixed
//! descriptor, then `gap` zero bytes, then `declarations`.
auto DescriptorRecords(const std::span<const ScriptParamRecord> declarations,
  const size_t gap = 0U) -> std::vector<std::byte>
{
  const auto fixed
    = std::bit_cast<std::array<std::byte, sizeof(ScriptAssetDesc)>>(
      ScriptAssetDesc {});
  auto bytes = std::vector<std::byte>(fixed.begin(), fixed.end());
  bytes.resize(bytes.size() + gap);
  for (const auto& declaration : declarations) {
    const auto record
      = std::bit_cast<std::array<std::byte, sizeof(ScriptParamRecord)>>(
        declaration);
    bytes.insert(bytes.end(), record.begin(), record.end());
  }
  return bytes;
}

//! The table of `count` declarations that start `offset` bytes in.
auto Table(const uint32_t offset, const uint32_t count) -> ScriptDataTable
{
  return ScriptDataTable {
    .offset = offset,
    .count = count,
    .entry_size = sizeof(ScriptParamRecord),
  };
}

//! The defect `ReadScriptParamDeclarations` refuses `records` with.
auto Refusal(const std::span<const std::byte> records,
  const ScriptDataTable& table) -> CookedDefect
{
  try {
    static_cast<void>(ReadScriptParamDeclarations(records, table));
  } catch (const CookedFormatError& error) {
    return error.Defect();
  }
  ADD_FAILURE() << "the declarations were accepted";
  return CookedDefect::kInconsistent;
}

//! The declarations `1: 2.0` and `7: -0.5`.
auto TwoDeclarations() -> std::array<ScriptParamRecord, 2>
{
  return {
    FloatDeclaration({ .key_offset = 1U, .value = 2.0F }),
    FloatDeclaration({ .key_offset = 7U, .value = -0.5F }),
  };
}

//! Declarations that end where the string table starts are read in order.
NOLINT_TEST(ScriptParamDeclarationsTest, ReadsDeclarationsBeforeTheStrings)
{
  const auto records = DescriptorRecords(TwoDeclarations());

  const auto declarations
    = ReadScriptParamDeclarations(records, Table(sizeof(ScriptAssetDesc), 2U));

  ASSERT_EQ(declarations.size(), 2U);
  EXPECT_EQ(declarations.at(0).key_offset, 1U);
  EXPECT_FLOAT_EQ(declarations.at(0).value.as_float, 2.0F);
  EXPECT_EQ(declarations.at(1).key_offset, 7U);
  EXPECT_FLOAT_EQ(declarations.at(1).value.as_float, -0.5F);
}

//! Declarations may start past the fixed descriptor.
NOLINT_TEST(ScriptParamDeclarationsTest, ReadsDeclarationsAfterAGap)
{
  constexpr auto kGap = size_t { 8U };
  const auto records = DescriptorRecords(TwoDeclarations(), kGap);

  const auto declarations = ReadScriptParamDeclarations(
    records, Table(sizeof(ScriptAssetDesc) + kGap, 2U));

  EXPECT_EQ(declarations.size(), 2U);
}

//! A script without declarations reads none.
NOLINT_TEST(ScriptParamDeclarationsTest, ReadsNoDeclarations)
{
  const auto records = DescriptorRecords({});

  EXPECT_TRUE(ReadScriptParamDeclarations(records, {}).empty());
}

//! An empty table must not point anywhere.
NOLINT_TEST(ScriptParamDeclarationsTest, RefusesAnEmptyTableWithAnOffset)
{
  const auto records = DescriptorRecords({});

  EXPECT_EQ(Refusal(records, Table(sizeof(ScriptAssetDesc), 0U)),
    CookedDefect::kInconsistent);
}

//! Without declarations the string table follows the fixed descriptor.
NOLINT_TEST(ScriptParamDeclarationsTest, RefusesBytesBeforeTheStringsOfNone)
{
  const auto records = DescriptorRecords({}, 4U);

  EXPECT_EQ(Refusal(records, {}), CookedDefect::kSizeMismatch);
}

//! Declarations of another size are refused, not reinterpreted.
NOLINT_TEST(ScriptParamDeclarationsTest, RefusesAnotherEntrySize)
{
  const auto records = DescriptorRecords(TwoDeclarations());
  auto table = Table(sizeof(ScriptAssetDesc), 2U);
  table.entry_size = sizeof(ScriptParamRecord) + 1U;

  EXPECT_EQ(Refusal(records, table), CookedDefect::kWrongRowSize);
}

//! Declarations cannot overlap the fixed descriptor.
NOLINT_TEST(ScriptParamDeclarationsTest, RefusesAnOffsetInsideTheDescriptor)
{
  const auto records = DescriptorRecords(TwoDeclarations());

  EXPECT_EQ(Refusal(records, Table(sizeof(ScriptAssetDesc) - 1U, 2U)),
    CookedDefect::kOutOfBounds);
}

//! Declarations cannot run into the string table.
NOLINT_TEST(ScriptParamDeclarationsTest, RefusesDeclarationsPastTheRecords)
{
  const auto records = DescriptorRecords(TwoDeclarations());

  EXPECT_EQ(Refusal(records, Table(sizeof(ScriptAssetDesc), 3U)),
    CookedDefect::kTruncated);
}

//! Bytes between the declarations and the string table are refused.
NOLINT_TEST(ScriptParamDeclarationsTest, RefusesBytesAfterTheDeclarations)
{
  const auto records = DescriptorRecords(TwoDeclarations());

  EXPECT_EQ(Refusal(records, Table(sizeof(ScriptAssetDesc), 1U)),
    CookedDefect::kSizeMismatch);
}

//! A declaration its format does not define is refused.
NOLINT_TEST(ScriptParamDeclarationsTest, RefusesAnUndefinedDeclaration)
{
  const auto declarations
    = std::array { FloatDeclaration({ .key_offset = 0U, .value = 1.0F }) };
  const auto records = DescriptorRecords(declarations);

  EXPECT_EQ(Refusal(records, Table(sizeof(ScriptAssetDesc), 1U)),
    CookedDefect::kInvalidValue);
}

} // namespace
