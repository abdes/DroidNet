//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <fmt/format.h>

#include <Oxygen/Scripting/Bindings/ApiSearch.h>
#include <Oxygen/Scripting/Bindings/Contracts/BindingDescription.h>
#include <Oxygen/Scripting/Bindings/Contracts/IScriptBindingPack.h>
#include <Oxygen/Scripting/Monitor/ValueText.h>

namespace oxygen::scripting::bindings {

namespace {

  constexpr auto kMostWithComment = std::size_t { 3 };
  constexpr auto kMostShown = std::size_t { 20 };

  enum class Match : std::uint8_t {
    kWholeName,
    kPartOfName,
    kComment,
  };

  struct Entry {
    std::string name;
    std::string_view type;
    std::string_view comment;
    Match match { Match::kComment };
  };

  auto MatchOf(const Entry& entry, const std::string_view text)
    -> std::optional<Match>
  {
    const auto name = InSmallLetters(entry.name);
    if (name.contains(text)) {
      const auto own = name.find_last_of(".:");
      const bool is_whole = name == text
        || (own != std::string::npos
          && std::string_view(name).substr(own + 1) == text);
      return is_whole ? Match::kWholeName : Match::kPartOfName;
    }
    if (InSmallLetters(entry.comment).contains(text)) {
      return Match::kComment;
    }
    return std::nullopt;
  }

  class Search {
  public:
    explicit Search(const std::string_view text)
      : text_(InSmallLetters(text))
    {
    }

    auto Look(const BindingNamespaceDescription& description) -> void
    {
      const auto path = description.path.empty()
        ? std::string("oxygen.")
        : fmt::format("oxygen.{}.", description.path);
      for (const auto& function : description.functions) {
        Add(path + function.name, function.signature, function.comment);
      }
      for (const auto& field : description.fields) {
        Add(path + std::string(field.name), field.type, field.comment);
      }
      for (const auto& type : description.classes) {
        for (const auto& method : type.methods) {
          Add(fmt::format("{}:{}", type.name, method.name), method.signature,
            method.comment);
        }
        for (const auto& property : type.properties) {
          Add(fmt::format("{}.{}", type.name, property.name), property.type,
            property.comment);
        }
      }
      for (const auto& alias : description.types) {
        Add(std::string(alias.name), alias.definition, {});
      }
    }

    [[nodiscard]] auto Matches() && -> ApiMatches
    {
      std::ranges::stable_sort(found_, {}, &Entry::match);
      // A word in a comment is worth a line only when no name has it.
      if (!found_.empty() && found_.front().match != Match::kComment) {
        std::erase_if(found_, [](const Entry& entry) -> bool {
          return entry.match == Match::kComment;
        });
      }
      const auto shown
        = std::span(found_).first(std::min(found_.size(), kMostShown));
      const bool has_comments = found_.size() <= kMostWithComment;
      auto matches = ApiMatches {
        .shown = {},
        .more = found_.size() - shown.size(),
      };
      for (const auto& entry : shown) {
        matches.shown.push_back({
          .name = entry.name,
          .type = std::string(entry.type),
          .comment = std::string(has_comments ? entry.comment : ""),
        });
      }
      return matches;
    }

  private:
    auto Add(std::string name, const std::string_view type,
      const std::string_view comment) -> void
    {
      // Packs that are written by hand describe some types more than once.
      if (std::ranges::contains(found_, name, &Entry::name)) {
        return;
      }
      auto entry
        = Entry { .name = std::move(name), .type = type, .comment = comment };
      if (const auto match = MatchOf(entry, text_)) {
        entry.match = *match;
        found_.push_back(std::move(entry));
      }
    }

    std::string text_;
    std::vector<Entry> found_;
  };

} // namespace

auto SearchApi(const std::span<const contracts::ScriptBindingPackPtr> packs,
  const std::string_view text) -> ApiMatches
{
  auto search = Search { text };
  for (const auto& pack : packs) {
    if (!pack) {
      continue;
    }
    for (const auto& registration : pack->Namespaces()) {
      if (registration.describe == nullptr) {
        continue;
      }
      for (const auto& description : registration.describe()) {
        search.Look(description);
      }
    }
  }
  return std::move(search).Matches();
}

} // namespace oxygen::scripting::bindings
