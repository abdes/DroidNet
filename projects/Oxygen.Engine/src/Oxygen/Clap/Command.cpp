//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <fmt/color.h>
#include <fmt/format.h>
#include <fmt/ranges.h>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Clap/Cli.h>
#include <Oxygen/Clap/CliTheme.h>
#include <Oxygen/Clap/Command.h>
#include <Oxygen/Clap/CommandLineContext.h>
#include <Oxygen/Clap/Internal/StyledWrap.h>
#include <Oxygen/Clap/Option.h>
#include <Oxygen/Clap/ValueSemantics.h>
#include <Oxygen/TextWrap/TextWrap.h>

namespace {

using oxygen::clap::Option;

constexpr auto kIndent = std::string_view { "   " };
constexpr auto kContinuationIndent = std::string_view { "      " };

//! An option as the synopsis shows it, in brackets unless it is required.
auto SynopsisOf(const Option& option) -> std::string
{
  auto text = std::string {};
  if (!option.Short().empty()) {
    text += "-" + option.Short();
  }
  if (!option.Long().empty()) {
    text += (text.empty() ? "--" : ",--") + option.Long();
  }
  const auto semantics = option.value_semantic();
  if (!semantics->IsFlag()) {
    text += " <" + semantics->UserFriendlyName() + ">";
  }
  if (!option.IsRequired()) {
    text = "[" + text + "]";
  }
  if (semantics->IsRepeatable()) {
    text += "...";
  }
  return text;
}

//! A positional argument as the synopsis shows it, in brackets unless it is
//! required.
auto SynopsisOfPositional(const Option& option) -> std::string
{
  const auto text = "<" + option.UserFriendlyName() + ">";
  return option.IsRequired() ? text : "[" + text + "]";
}

//! Lays out help text: paragraphs, which an empty line separates, are wrapped
//! to `width`; a line that starts with a space is kept as it is.
auto LayOutHelpText(const std::string& text, const unsigned int width)
  -> std::string
{
  const auto wrap = oxygen::clap::detail::MakeStyledWrapper(
    width, std::string(kIndent), std::string(kIndent));
  auto output = std::string {};
  auto paragraph = std::string {};
  const auto end_paragraph = [&] -> void {
    if (!paragraph.empty()) {
      output += wrap.Fill(paragraph).value_or("__wrapping_error__") + "\n";
      paragraph.clear();
    }
  };
  auto lines = std::istringstream(text);
  for (auto line = std::string {}; std::getline(lines, line);) {
    if (line.empty()) {
      end_paragraph();
      output += '\n';
    } else if (line.starts_with(' ')) {
      end_paragraph();
      output += std::string(kIndent) + line + "\n";
    } else {
      paragraph += (paragraph.empty() ? "" : " ") + line;
    }
  }
  end_paragraph();
  return output;
}

} // namespace

auto oxygen::clap::Command::ProgramName() const -> std::string
{
  return parent_cli_ ? parent_cli_->ProgramName() : "<program>";
}

auto oxygen::clap::Command::PrintSynopsis(
  const CommandLineContext& context) const -> void
{
  // What the command cannot run without comes first.
  auto parts = std::vector<std::string> {};
  for (const auto required : { true, false }) {
    for (const auto& option : options_) {
      if (option->IsRequired() == required) {
        parts.push_back(SynopsisOf(*option));
      }
    }
  }
  for (const auto& positional : positional_args_) {
    parts.push_back(SynopsisOfPositional(*positional));
  }

  // An option stays on one line with its value.
  auto line = std::string(kIndent) + ProgramName();
  if (!IsDefault()) {
    line += " " + PathAsString();
  }
  for (const auto& part : parts) {
    if (line.size() + 1 + part.size() > context.output_width) {
      *context.out << line << "\n";
      line = std::string(kContinuationIndent) + part;
    } else {
      line += " " + part;
    }
  }
  *context.out << line;
}

auto oxygen::clap::Command::PrintSections(
  const CommandLineContext& context, const unsigned int width) const -> void
{
  const CliTheme& theme = context.theme ? *context.theme : CliTheme::Plain();
  for (const auto& [title, text] : sections_) {
    *context.out << fmt::format(theme.section_header, "{}\n", title)
                 << LayOutHelpText(text, width) << "\n";
  }
}

auto oxygen::clap::Command::HasHiddenOptionGroups() const -> bool
{
  return std::ranges::any_of(groups_, [](const auto& group_entry) -> auto {
    const auto& [group, hidden] = group_entry;
    return hidden && group;
  });
}

auto oxygen::clap::Command::PrintOptions(
  const CommandLineContext& context, unsigned int width) const -> void
{
  for (unsigned option_index = 0; option_index < options_.size();
    ++option_index) {
    if (options_in_groups_[option_index]) {
      continue;
    }
    options_[option_index]->Print(context, width);
    *context.out << "\n\n";
  }

  for (const auto& [group, hidden] : groups_) {
    if (!hidden) {
      group->Print(context, width);
      *context.out << "\n\n";
    }
  }

  for (const auto& positional : positional_args_) {
    positional->Print(context, width);
    *context.out << "\n\n";
  }
}

auto oxygen::clap::Command::PrintHiddenOptions(
  const CommandLineContext& context, unsigned int width) const -> void
{
  bool wrote_anything = false;
  for (const auto& [group, hidden] : groups_) {
    if (!hidden || !group) {
      continue;
    }
    if (wrote_anything) {
      *context.out << "\n\n";
    }
    group->Print(context, width);
    wrote_anything = true;
  }
}

auto oxygen::clap::Command::WithOptions(
  std::shared_ptr<Options> options, bool hidden) -> void
{
  DCHECK_NOTNULL_F(options);
  for (const auto& option : *options) {
    options_.push_back(option);
    options_in_groups_.push_back(true);
  }
  groups_.emplace_back(std::move(options), hidden);
}

auto oxygen::clap::Command::WithOption(std::shared_ptr<Option>&& option) -> void
{
  DCHECK_NOTNULL_F(option);
  if (option->Key() == HELP || option->Key() == VERSION) {
    options_.emplace(options_.begin(), option);
    options_in_groups_.insert(options_in_groups_.begin(), false);
  } else {
    options_.push_back(std::move(option));
    options_in_groups_.push_back(false);
  }
}

auto oxygen::clap::Command::Print(
  const CommandLineContext& context, unsigned int width) const -> void
{
  const wrap::TextWrapper wrap = detail::MakeStyledWrapper(width, "   ", "   ");

  const CliTheme& theme = context.theme ? *context.theme : CliTheme::Plain();
  *context.out << fmt::format(theme.section_header, "SYNOPSIS\n");
  PrintSynopsis(context);
  *context.out << "\n\n";

  *context.out << fmt::format(theme.section_header, "DESCRIPTION\n");
  const auto& about = PathAsString() == DEFAULT ? parent_cli_->About() : about_;
  *context.out << wrap.Fill(about).value_or("__wrapping_error__");
  *context.out << "\n\n";
  if (!details_.empty()) {
    *context.out << LayOutHelpText(details_, width) << "\n";
  }

  bool has_visible_globals = false;
  if (context.global_option_groups && !context.global_option_groups->empty()) {
    for (const auto& [group, hidden] : *context.global_option_groups) {
      if (!hidden && group) {
        has_visible_globals = true;
        break;
      }
    }
  }

  if (has_visible_globals) {
    *context.out << fmt::format(theme.section_header, "GLOBAL OPTIONS\n")
                 << "\n";
    for (const auto& [group, hidden] : *context.global_option_groups) {
      if (!hidden && group) {
        group->Print(context, width);
        *context.out << "\n\n";
      }
    }
  }

  bool has_visible_command_options = false;
  for (unsigned option_index = 0; option_index < options_.size();
    ++option_index) {
    if (!options_in_groups_[option_index]) {
      has_visible_command_options = true;
      break;
    }
  }
  if (!has_visible_command_options) {
    for (const auto& [group, hidden] : groups_) {
      if (!hidden && group) {
        has_visible_command_options = true;
        break;
      }
    }
  }
  if (!has_visible_command_options) {
    has_visible_command_options = !positional_args_.empty();
  }

  if (has_visible_command_options) {
    *context.out << fmt::format(theme.section_header, "OPTIONS\n") << "\n";
    PrintOptions(context, width);
  }

  PrintSections(context, width);
}

auto oxygen::clap::Command::PathAsString() const -> std::string
{
  return fmt::format("{}", fmt::join(path_, " "));
}
