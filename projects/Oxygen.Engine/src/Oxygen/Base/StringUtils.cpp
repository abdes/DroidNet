//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <numeric>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <Oxygen/Base/Platforms.h>
#include <Oxygen/Base/StringUtils.h>

#ifdef OXYGEN_WINDOWS
#  include <windows.h> // IWYU pragma: keep

#  include <limits>

#  include <Oxygen/Base/Windows/Exceptions.h>
#else
#  include <utility>
#endif

namespace oxygen::string_utils {

namespace {

  constexpr char32_t kMaxCodePoint = 0x10FFFF;

  constexpr auto IsScalarValue(const char32_t cp) noexcept -> bool
  {
    return cp <= kMaxCodePoint && (cp < 0xD800 || cp > 0xDFFF);
  }

  //! Decodes one strict UTF-8 sequence at `pos`, which lies before the end of
  //! `in`, and advances `pos` past it. Nothing for an overlong form, a
  //! surrogate, a value above U+10FFFF or a truncated sequence.
  auto TryDecodeUtf8(const std::string_view in, std::size_t& pos) noexcept
    -> std::optional<char32_t>
  {
    struct Shape {
      std::size_t extra;
      char32_t bits;
      char32_t min;
    };
    const auto lead = static_cast<unsigned char>(in[pos++]);
    if (lead < 0x80U) {
      return lead;
    }
    const auto shape = [lead]() -> std::optional<Shape> {
      if ((lead & 0xE0U) == 0xC0U) {
        return Shape { .extra = 1, .bits = lead & 0x1FU, .min = 0x80 };
      }
      if ((lead & 0xF0U) == 0xE0U) {
        return Shape { .extra = 2, .bits = lead & 0x0FU, .min = 0x800 };
      }
      if ((lead & 0xF8U) == 0xF0U) {
        return Shape { .extra = 3, .bits = lead & 0x07U, .min = 0x10000 };
      }
      return std::nullopt;
    }();
    if (!shape || in.size() - pos < shape->extra) {
      return std::nullopt;
    }
    auto cp = shape->bits;
    for (std::size_t i = 0; i < shape->extra; ++i) {
      const auto next = static_cast<unsigned char>(in[pos++]);
      if ((next & 0xC0U) != 0x80U) {
        return std::nullopt;
      }
      cp = (cp << 6U) | (next & 0x3FU);
    }
    if (cp < shape->min || !IsScalarValue(cp)) {
      return std::nullopt;
    }
    return cp;
  }

#ifdef OXYGEN_WINDOWS

  //! The length of a string as the Windows conversion functions take it.
  /*!
   They take an `int`, and read `-1` as "up to a terminator", so a length that
   does not fit is refused rather than narrowed.
  */
  auto ToApiLength(const std::size_t size) -> int
  {
    if (size > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
      throw std::length_error(
        "string is too long for a Windows conversion API");
    }
    return static_cast<int>(size);
  }

  //! The length that a Windows conversion function has returned.
  auto CheckedLength(const int length) -> int
  {
    if (length <= 0) {
      windows::WindowsException::ThrowFromLastError();
    }
    return length;
  }

#else

  static_assert(sizeof(wchar_t) == 4, "POSIX wide strings are UTF-32");

  //! Appends the UTF-8 encoding of a Unicode scalar value.
  auto AppendUtf8(std::string& out, const char32_t cp) -> void
  {
    const auto append
      = [&out](const char32_t byte) { out.push_back(static_cast<char>(byte)); };
    if (!IsScalarValue(cp)) {
      throw std::runtime_error("Invalid wide character sequence");
    }
    if (cp < 0x80) {
      append(cp);
    } else if (cp < 0x800) {
      append(0xC0U | (cp >> 6U));
      append(0x80U | (cp & 0x3FU));
    } else if (cp < 0x10000) {
      append(0xE0U | (cp >> 12U));
      append(0x80U | ((cp >> 6U) & 0x3FU));
      append(0x80U | (cp & 0x3FU));
    } else {
      append(0xF0U | (cp >> 18U));
      append(0x80U | ((cp >> 12U) & 0x3FU));
      append(0x80U | ((cp >> 6U) & 0x3FU));
      append(0x80U | (cp & 0x3FU));
    }
  }

#endif

} // namespace

auto IsValidUtf8(const std::string_view text) noexcept -> bool
{
  std::size_t pos = 0;
  while (pos < text.size()) {
    if (!TryDecodeUtf8(text, pos)) {
      return false;
    }
  }
  return true;
}

auto Trim(const std::string_view text) noexcept -> std::string_view
{
  constexpr auto kWhitespace = std::string_view { " \t\n\v\f\r" };
  const auto first = text.find_first_not_of(kWhitespace);
  if (first == std::string_view::npos) {
    return {};
  }
  return text.substr(first, text.find_last_not_of(kWhitespace) - first + 1);
}

#ifdef OXYGEN_WINDOWS

// The length goes with the data, checked by ToApiLength, which the check
// cannot see through.
// NOLINTBEGIN(bugprone-suspicious-stringview-data-usage)

auto Utf8ToWide(const std::string_view in, std::wstring& out) -> void
{
  // The Windows functions take no empty string.
  if (in.empty()) {
    out.clear();
    return;
  }
  const auto in_length = ToApiLength(in.size());
  const auto out_length = CheckedLength(MultiByteToWideChar(
    CP_UTF8, MB_ERR_INVALID_CHARS, in.data(), in_length, nullptr, 0));
  out.resize(static_cast<std::size_t>(out_length));
  CheckedLength(MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, in.data(),
    in_length, out.data(), out_length));
}

auto WideToUtf8(const std::wstring_view in, std::string& out) -> void
{
  if (in.empty()) {
    out.clear();
    return;
  }
  const auto in_length = ToApiLength(in.size());
  const auto out_length = CheckedLength(WideCharToMultiByte(CP_UTF8,
    WC_ERR_INVALID_CHARS, in.data(), in_length, nullptr, 0, nullptr, nullptr));
  out.resize(static_cast<std::size_t>(out_length));
  CheckedLength(WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, in.data(),
    in_length, out.data(), out_length, nullptr, nullptr));
}

// NOLINTEND(bugprone-suspicious-stringview-data-usage)

#else

auto Utf8ToWide(const std::string_view in, std::wstring& out) -> void
{
  std::wstring decoded;
  decoded.reserve(in.size());
  for (std::size_t pos = 0; pos < in.size();) {
    const auto cp = TryDecodeUtf8(in, pos);
    if (!cp) {
      throw std::runtime_error("Invalid UTF-8 sequence");
    }
    decoded.push_back(static_cast<wchar_t>(*cp));
  }
  out = std::move(decoded);
}

auto WideToUtf8(const std::wstring_view in, std::string& out) -> void
{
  std::string encoded;
  encoded.reserve(in.size());
  for (const auto letter : in) {
    AppendUtf8(encoded, static_cast<char32_t>(letter));
  }
  out = std::move(encoded);
}

#endif

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters) - it is symmetric
auto EditDistance(const std::string_view left, const std::string_view right)
  -> std::size_t
{
  // The costs to reach each prefix of `right` from a prefix of `left`: the
  // present one, the one before, and the one before that. The first is empty,
  // so every character is added.
  auto present = std::vector<std::size_t>(right.size() + 1);
  std::ranges::iota(present, std::size_t { 0 });
  auto before = present;
  auto two_before = present;
  for (auto row = std::size_t { 1 }; row <= left.size(); ++row) {
    std::swap(two_before, before);
    std::swap(before, present);
    present.front() = row;
    for (auto column = std::size_t { 1 }; column <= right.size(); ++column) {
      const bool is_same = left[row - 1] == right[column - 1];
      present[column] = std::min({
        present[column - 1] + 1,
        before[column] + 1,
        before[column - 1] + (is_same ? 0 : 1),
      });
      const bool is_swapped = row > 1 && column > 1
        && left[row - 1] == right[column - 2]
        && left[row - 2] == right[column - 1];
      if (is_swapped) {
        present[column] = std::min(present[column], two_before[column - 2] + 1);
      }
    }
  }
  return present.back();
}

} // namespace oxygen::string_utils
