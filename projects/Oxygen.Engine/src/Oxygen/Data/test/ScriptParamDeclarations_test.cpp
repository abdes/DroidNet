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
using oxygen::data::ReadScriptDeclarations;
using oxygen::data::pak::scripting::ScriptAssetDesc;
using oxygen::data::pak::scripting::ScriptDataTable;
using oxygen::data::pak::scripting::ScriptDeclarationRecord;
using oxygen::data::pak::scripting::ScriptDeclarationRole;
using oxygen::data::pak::scripting::ScriptParamType;

//! A float declaration: its key is the string at `key_offset`.
struct FloatParam final {
  uint32_t key_offset = 0U;
  float value = 0.0F;
};

auto FloatDeclaration(const FloatParam& param) -> ScriptDeclarationRecord
{
  auto record = ScriptDeclarationRecord {};
  record.value.key_offset = param.key_offset;
  record.value.type = ScriptParamType::kFloat;
  record.value.value.as_float = param.value;
  return record;
}

//! The bytes of a script descriptor up to its string table: the fixed
//! descriptor, then `gap` zero bytes, then `declarations`.
auto DescriptorRecords(
  const std::span<const ScriptDeclarationRecord> declarations,
  const size_t gap = 0U) -> std::vector<std::byte>
{
  const auto fixed
    = std::bit_cast<std::array<std::byte, sizeof(ScriptAssetDesc)>>(
      ScriptAssetDesc {});
  auto bytes = std::vector<std::byte>(fixed.begin(), fixed.end());
  bytes.resize(bytes.size() + gap);
  for (const auto& declaration : declarations) {
    const auto record
      = std::bit_cast<std::array<std::byte, sizeof(ScriptDeclarationRecord)>>(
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
    .entry_size = sizeof(ScriptDeclarationRecord),
  };
}

//! The defect `ReadScriptDeclarations` refuses `records` with.
auto Refusal(const std::span<const std::byte> records,
  const ScriptDataTable& table) -> CookedDefect
{
  try {
    static_cast<void>(ReadScriptDeclarations(records, table));
  } catch (const CookedFormatError& error) {
    return error.Defect();
  }
  ADD_FAILURE() << "the declarations were accepted";
  return CookedDefect::kInconsistent;
}

//! The declarations `1: 2.0` and `7: -0.5`.
auto TwoDeclarations() -> std::array<ScriptDeclarationRecord, 2>
{
  return {
    FloatDeclaration({ .key_offset = 1U, .value = 2.0F }),
    FloatDeclaration({ .key_offset = 7U, .value = -0.5F }),
  };
}

//! Declarations that end where the string table starts are read in order.
NOLINT_TEST(ScriptDeclarationsTest, ReadsDeclarationsBeforeTheStrings)
{
  const auto records = DescriptorRecords(TwoDeclarations());

  const auto declarations
    = ReadScriptDeclarations(records, Table(sizeof(ScriptAssetDesc), 2U));

  ASSERT_EQ(declarations.size(), 2U);
  EXPECT_EQ(declarations.at(0).value.key_offset, 1U);
  EXPECT_FLOAT_EQ(declarations.at(0).value.value.as_float, 2.0F);
  EXPECT_EQ(declarations.at(1).value.key_offset, 7U);
  EXPECT_FLOAT_EQ(declarations.at(1).value.value.as_float, -0.5F);
}

//! Declarations may start past the fixed descriptor.
NOLINT_TEST(ScriptDeclarationsTest, ReadsDeclarationsAfterAGap)
{
  constexpr auto kGap = size_t { 8U };
  const auto records = DescriptorRecords(TwoDeclarations(), kGap);

  const auto declarations = ReadScriptDeclarations(
    records, Table(sizeof(ScriptAssetDesc) + kGap, 2U));

  EXPECT_EQ(declarations.size(), 2U);
}

//! A script without declarations reads none.
NOLINT_TEST(ScriptDeclarationsTest, ReadsNoDeclarations)
{
  const auto records = DescriptorRecords({});

  EXPECT_TRUE(ReadScriptDeclarations(records, {}).empty());
}

//! An empty table must not point anywhere.
NOLINT_TEST(ScriptDeclarationsTest, RefusesAnEmptyTableWithAnOffset)
{
  const auto records = DescriptorRecords({});

  EXPECT_EQ(Refusal(records, Table(sizeof(ScriptAssetDesc), 0U)),
    CookedDefect::kInconsistent);
}

//! Without declarations the string table follows the fixed descriptor.
NOLINT_TEST(ScriptDeclarationsTest, RefusesBytesBeforeTheStringsOfNone)
{
  const auto records = DescriptorRecords({}, 4U);

  EXPECT_EQ(Refusal(records, {}), CookedDefect::kSizeMismatch);
}

//! Declarations of another size are refused, not reinterpreted.
NOLINT_TEST(ScriptDeclarationsTest, RefusesAnotherEntrySize)
{
  const auto records = DescriptorRecords(TwoDeclarations());
  auto table = Table(sizeof(ScriptAssetDesc), 2U);
  table.entry_size = sizeof(ScriptDeclarationRecord) + 1U;

  EXPECT_EQ(Refusal(records, table), CookedDefect::kWrongRowSize);
}

//! Declarations cannot overlap the fixed descriptor.
NOLINT_TEST(ScriptDeclarationsTest, RefusesAnOffsetInsideTheDescriptor)
{
  const auto records = DescriptorRecords(TwoDeclarations());

  EXPECT_EQ(Refusal(records, Table(sizeof(ScriptAssetDesc) - 1U, 2U)),
    CookedDefect::kOutOfBounds);
}

//! Declarations cannot run into the string table.
NOLINT_TEST(ScriptDeclarationsTest, RefusesDeclarationsPastTheRecords)
{
  const auto records = DescriptorRecords(TwoDeclarations());

  EXPECT_EQ(Refusal(records, Table(sizeof(ScriptAssetDesc), 3U)),
    CookedDefect::kTruncated);
}

//! Bytes between the declarations and the string table are refused.
NOLINT_TEST(ScriptDeclarationsTest, RefusesBytesAfterTheDeclarations)
{
  const auto records = DescriptorRecords(TwoDeclarations());

  EXPECT_EQ(Refusal(records, Table(sizeof(ScriptAssetDesc), 1U)),
    CookedDefect::kSizeMismatch);
}

//! A declaration its format does not define is refused.
NOLINT_TEST(ScriptDeclarationsTest, RefusesAnUndefinedDeclaration)
{
  const auto valid = FloatDeclaration({ .key_offset = 1U, .value = 1.0F });
  auto unnamed = valid;
  unnamed.value.key_offset = 0U;
  auto unknown_role = valid;
  unknown_role.role = static_cast<ScriptDeclarationRole>(0xFFU);
  auto unclear_default = valid;
  unclear_default.has_default = 2U;
  auto message_with_a_type = valid;
  message_with_a_type.role = ScriptDeclarationRole::kHears;
  auto state_without_a_type = valid;
  state_without_a_type.role = ScriptDeclarationRole::kState;
  state_without_a_type.value.type = ScriptParamType::kNone;

  const auto wrong = std::array {
    unnamed,
    unknown_role,
    unclear_default,
    message_with_a_type,
    state_without_a_type,
  };
  for (const auto& declaration : wrong) {
    const auto records = DescriptorRecords(std::span { &declaration, 1U });
    EXPECT_EQ(Refusal(records, Table(sizeof(ScriptAssetDesc), 1U)),
      CookedDefect::kInvalidValue);
  }
}

} // namespace
