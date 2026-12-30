//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <string>
#include <string_view>

#include <Oxygen/Base/api_export.h>

namespace oxygen::string_utils {

//! Whether `text` is strict UTF-8: no overlong form, surrogate, value above
//! U+10FFFF or truncated sequence.
OXGN_BASE_NDAPI auto IsValidUtf8(std::string_view text) noexcept -> bool;

//! The part of `text` between the ASCII whitespace at its two ends.
OXGN_BASE_NDAPI auto Trim(std::string_view text) noexcept -> std::string_view;

//! Converts strict UTF-8 to a wide string, which replaces what `out` holds.
/*!
 A wide string is UTF-16 on Windows, and UTF-32 elsewhere.

 @throw std::length_error when `in` is too long for the platform.
 @throw std::system_error on Windows, and std::runtime_error elsewhere, when
   `in` is not valid. `out` keeps what it holds.
*/
OXYGEN_BASE_API auto Utf8ToWide(std::string_view in, std::wstring& out) -> void;

//! Converts a wide string to UTF-8, which replaces what `out` holds.
/*!
 It throws as `Utf8ToWide` does. A surrogate without its pair is not valid.
*/
OXYGEN_BASE_API auto WideToUtf8(std::wstring_view in, std::string& out) -> void;

//! How many slips turn one text into the other: a character that is added,
//! removed or exchanged, or two neighbours in the wrong order. It finds the
//! name that somebody meant to write.
/*!
 It compares bytes, so a character outside of ASCII counts as several.
*/
OXGN_BASE_NDAPI auto EditDistance(std::string_view left, std::string_view right)
  -> std::size_t;

} // namespace oxygen::string_utils
