//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>

#include <gmock/gmock-matchers.h>

#include <Oxygen/Base/Platforms.h>
#include <Oxygen/Base/StringUtils.h>
#include <Oxygen/Base/Windows/Exceptions.h>
#include <Oxygen/Testing/GTest.h>

#ifdef OXYGEN_WINDOWS
using oxygen::windows::WindowsException;
#endif

namespace oxygen::string_utils {

struct StringConversionTestParam {
  std::string_view input;
  std::wstring expected_output;
};

class ToWideTest : public ::testing::TestWithParam<StringConversionTestParam> {
};

NOLINT_TEST_P(ToWideTest, ConvertsValidUtf8SequenceToWideString)
{
  const auto& [input, expected_output] = GetParam();
  std::wstring output;

  NOLINT_EXPECT_NO_THROW(Utf8ToWide(input, output));

  EXPECT_EQ(output, expected_output);
}

INSTANTIATE_TEST_SUITE_P( // NOLINT
  ToWideTests, ToWideTest,
  ::testing::Values(StringConversionTestParam { "", L"" },
    StringConversionTestParam { "Hello, World!", L"Hello, World!" },
    StringConversionTestParam { "こんにちは世界", L"こんにちは世界" }),
  [](const ::testing::TestParamInfo<ToWideTest::ParamType>& info) {
    // Return a simple name based on the index
    return std::to_string(info.index);
  });

NOLINT_TEST_F(ToWideTest, RejectsInvalidUtf8Sequence)
{
  constexpr auto kInvalidUtf8 = std::string_view { "\xC3\x28" };
  std::wstring output {};
  try {
    Utf8ToWide(kInvalidUtf8, output);
    FAIL() << "Expected an invalid-sequence exception";
#ifdef OXYGEN_WINDOWS
  } catch (const WindowsException& ex) {
    static_assert(ERROR_NO_UNICODE_TRANSLATION >= 0);
    EXPECT_EQ(ex.GetErrorCode(),
      static_cast<DWORD>(
        ERROR_NO_UNICODE_TRANSLATION)); // Replace with the expected error code
    EXPECT_THAT(ex.what(), ::testing::StartsWith("1113"));
#else
  } catch (const std::runtime_error& ex) {
    EXPECT_THAT(ex.what(), ::testing::HasSubstr("Invalid"));
#endif
  } catch (...) {
    FAIL() << "Expected an invalid-sequence exception";
  }

  EXPECT_TRUE(output.empty());
}

NOLINT_TEST_F(ToWideTest, CanConvertLargeUtf8String)
{
  constexpr size_t length = 1000;
  const std::string big_utf8(length, '*');

  std::wstring output {};
  NOLINT_EXPECT_NO_THROW(Utf8ToWide(big_utf8, output));

  EXPECT_EQ(length, output.size());
}

struct WideStringConversionTestParam {
  std::wstring_view input;
  std::string expected_output;
};

class ToUtf8Test
  : public ::testing::TestWithParam<WideStringConversionTestParam> { };

NOLINT_TEST_P(ToUtf8Test, ConvertsValidWideStringToUtf8String)
{
  const auto& [input, expected_output] = GetParam();
  std::string output;

  NOLINT_EXPECT_NO_THROW(WideToUtf8(input, output));

  EXPECT_EQ(output, expected_output);
}

INSTANTIATE_TEST_SUITE_P( // NOLINT
  ToUtf8Tests, ToUtf8Test,
  ::testing::Values(WideStringConversionTestParam { L"", "" },
    WideStringConversionTestParam { L"Hello, World!", "Hello, World!" },
    WideStringConversionTestParam { L"こんにちは世界", "こんにちは世界" },
    WideStringConversionTestParam { L"\U0001F600", "\xF0\x9F\x98\x80" }),
  [](const ::testing::TestParamInfo<ToUtf8Test::ParamType>& info) {
    // Return a simple name based on the index
    return std::to_string(info.index);
  });

NOLINT_TEST_F(ToUtf8Test, RejectsInvalidWideSequence)
{
  // A surrogate without its pair.
  constexpr auto kInvalidWide = std::wstring_view { L"\xD800"
                                                    L"a" };
  std::string output {};
  try {
    WideToUtf8(kInvalidWide, output);
    FAIL() << "Expected an invalid-sequence exception";
#ifdef OXYGEN_WINDOWS
  } catch (const WindowsException& ex) {
    static_assert(ERROR_NO_UNICODE_TRANSLATION >= 0);
    EXPECT_EQ(
      ex.GetErrorCode(), static_cast<DWORD>(ERROR_NO_UNICODE_TRANSLATION));
    EXPECT_THAT(ex.what(), ::testing::StartsWith("1113"));
#else
  } catch (const std::runtime_error& ex) {
    EXPECT_THAT(ex.what(), ::testing::HasSubstr("Invalid"));
#endif
  } catch (...) {
    FAIL() << "Expected an invalid-sequence exception";
  }
  EXPECT_TRUE(output.empty());
}

NOLINT_TEST_F(ToUtf8Test, CanConvertLargeWideString)
{
  constexpr size_t length = 200;
  constexpr wchar_t value = L'a';
  // Create an array and fill it with the same value
  std::array<wchar_t, length> big_wide {};
  big_wide.fill(value);
  big_wide.back() = L'\0'; // Null-terminate the string

  std::string output {};
  NOLINT_EXPECT_NO_THROW(WideToUtf8(big_wide.data(), output););

  EXPECT_EQ(length - 1, output.size());
}

#ifdef OXYGEN_WINDOWS
//! The Windows functions take a length as an `int`. A longer one is refused,
//! never narrowed to a negative length that would make them scan for a
//! terminator.
NOLINT_TEST(StringUtilsTest, RefusesALengthAnIntCannotHold)
{
  constexpr auto kTooLong
    = static_cast<size_t>(std::numeric_limits<int>::max()) + 1U;
  std::string narrow = "kept";
  std::wstring wide = L"kept";

  // The length is refused before anything is read.
  EXPECT_THROW(
    Utf8ToWide(std::string_view { "x", kTooLong }, wide), std::length_error);
  EXPECT_THROW(WideToUtf8(std::wstring_view { L"x", kTooLong }, narrow),
    std::length_error);

  EXPECT_EQ(narrow, "kept");
  EXPECT_EQ(wide, L"kept");
}
#endif

//! Strict UTF-8 accepts every well-formed sequence length, the empty text and
//! embedded NUL, which is a valid code point.
NOLINT_TEST(StringUtilsTest, IsValidUtf8AcceptsWellFormedText)
{
  EXPECT_TRUE(IsValidUtf8(""));
  EXPECT_TRUE(IsValidUtf8("G\x72\xC3\xBC\xF0\x9F\x98\x80\xCE\xA9"));
  EXPECT_TRUE(IsValidUtf8(std::string_view { "a\0b", 3 }));
  EXPECT_TRUE(IsValidUtf8("\xF4\x8F\xBF\xBF")); // U+10FFFF
}

//! Strict UTF-8 refuses every malformed sequence the decoder refuses.
NOLINT_TEST(StringUtilsTest, IsValidUtf8RefusesMalformedText)
{
  EXPECT_FALSE(IsValidUtf8("\xFF")); // no lead byte
  EXPECT_FALSE(IsValidUtf8("\x80")); // lone continuation
  EXPECT_FALSE(IsValidUtf8("\xC3")); // truncated
  EXPECT_FALSE(IsValidUtf8("\xC3\x28")); // bad continuation
  EXPECT_FALSE(IsValidUtf8("\xC0\xAF")); // overlong '/'
  EXPECT_FALSE(IsValidUtf8("\xED\xA0\x80")); // surrogate U+D800
  EXPECT_FALSE(IsValidUtf8("\xF4\x90\x80\x80")); // above U+10FFFF
}

struct EditDistanceTestParam {
  std::string_view left;
  std::string_view right;
  size_t distance;
};

class EditDistanceTest
  : public ::testing::TestWithParam<EditDistanceTestParam> { };

NOLINT_TEST_P(EditDistanceTest, CountsTheCharactersThatDiffer)
{
  const auto& [left, right, distance] = GetParam();
  EXPECT_EQ(EditDistance(left, right), distance);
  EXPECT_EQ(EditDistance(right, left), distance) << "it is symmetric";
}

INSTANTIATE_TEST_SUITE_P( // NOLINT
  EditDistanceTests, EditDistanceTest,
  ::testing::Values(
    EditDistanceTestParam { .left = "", .right = "", .distance = 0 },
    EditDistanceTestParam { .left = "", .right = "range", .distance = 5 },
    EditDistanceTestParam { .left = "range", .right = "range", .distance = 0 },
    EditDistanceTestParam { .left = "rang", .right = "range", .distance = 1 },
    EditDistanceTestParam { .left = "rnage", .right = "range", .distance = 1 },
    EditDistanceTestParam { .left = "arneg", .right = "range", .distance = 2 },
    EditDistanceTestParam { .left = "Range", .right = "range", .distance = 1 },
    EditDistanceTestParam {
      .left = "kitten", .right = "sitting", .distance = 3 }));

struct TrimTestParam {
  std::string_view text;
  std::string_view trimmed;
};

class TrimTest : public ::testing::TestWithParam<TrimTestParam> { };

NOLINT_TEST_P(TrimTest, RemovesTheWhitespaceAtBothEnds)
{
  const auto& [text, trimmed] = GetParam();
  EXPECT_EQ(Trim(text), trimmed);
}

INSTANTIATE_TEST_SUITE_P( // NOLINT
  TrimTests, TrimTest,
  ::testing::Values(TrimTestParam { .text = "", .trimmed = "" },
    TrimTestParam { .text = " \t\n\v\f\r", .trimmed = "" },
    TrimTestParam { .text = "crane", .trimmed = "crane" },
    TrimTestParam { .text = "  crane", .trimmed = "crane" },
    TrimTestParam { .text = "crane\r\n", .trimmed = "crane" },
    TrimTestParam { .text = "\tharbour crane ", .trimmed = "harbour crane" }));

} // namespace oxygen::string_utils
