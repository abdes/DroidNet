//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <ranges>
#include <string>
#include <string_view>

#include <Oxygen/Scripting/Bindings/DefinitionComment.h>

namespace oxygen::scripting::bindings {

auto DefinitionComment(
  // NOLINTNEXTLINE(bugprone-easily-swappable-parameters): both are texts.
  const std::string_view comment, const std::string_view indent) -> std::string
{
  constexpr auto kWidth = std::size_t { 80 };
  const auto start = std::string(indent) + "---";
  auto text = std::string {};
  if (comment.empty()) {
    return text;
  }
  for (const auto paragraph : comment | std::views::split('\n')) {
    auto line = start;
    for (const auto word : paragraph | std::views::split(' ')) {
      const auto letters = std::string_view(word);
      if (letters.empty()) {
        continue;
      }
      if (line.size() + 1 + letters.size() > kWidth && line != start) {
        text += line + '\n';
        line = start;
      }
      line += ' ';
      line += letters;
    }
    text += line + '\n';
  }
  return text;
}

} // namespace oxygen::scripting::bindings
