//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <Luau/Ast.h>
#include <Luau/Location.h>
#include <fmt/format.h>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Data/PakFormat_scripting.h>
#include <Oxygen/Scripting/Analysis/DeclarationExtractor.h>
#include <Oxygen/Scripting/Analysis/DeclarationUse.h>
#include <Oxygen/Scripting/Analysis/ScriptAnalyzer.h>
#include <Oxygen/Scripting/Analysis/ScriptDiagnostic.h>
#include <Oxygen/Scripting/Analysis/SimilarName.h>

namespace oxygen::scripting::detail {

namespace {

  using data::pak::scripting::ScriptParamType;

  constexpr auto kState = std::string_view { "state" };

  //! What `on` listens to when it is an input action.
  constexpr auto kActionEdges = std::to_array<std::string_view>({
    "started",
    "triggered",
    "completed",
    "canceled",
  });

  template <typename Node>
  auto SpanOf(const Luau::AstArray<Node>& nodes) -> std::span<Node>
  {
    return { nodes.data, nodes.size };
  }

  auto TextOf(const Luau::AstExprConstantString& text) -> std::string_view
  {
    return { text.value.data, text.value.size };
  }

  //! The names of values or messages.
  template <typename Declared>
  auto NamesOf(const std::vector<Declared>& declared)
    -> std::vector<std::string_view>
  {
    auto names = std::vector<std::string_view> {};
    for (const auto& item : declared) {
      names.push_back(item.name);
    }
    return names;
  }

  //! Whether a constant can be a value of this type. What is computed is seen
  //! when the script runs.
  auto CanBe(const Luau::AstExpr& value, const ScriptParamType type) -> bool
  {
    const auto is_text = value.is<Luau::AstExprConstantString>();
    const auto is_number = value.is<Luau::AstExprConstantNumber>();
    const auto is_truth = value.is<Luau::AstExprConstantBool>();
    if (!is_text && !is_number && !is_truth) {
      return true;
    }
    switch (type) {
    case ScriptParamType::kBool:
      return is_truth;
    case ScriptParamType::kInt32:
    case ScriptParamType::kFloat:
      return is_number;
    case ScriptParamType::kString:
    case ScriptParamType::kAsset:
      return is_text;
    case ScriptParamType::kNone:
    case ScriptParamType::kVec2:
    case ScriptParamType::kVec3:
    case ScriptParamType::kVec4:
    case ScriptParamType::kNode:
      return false;
    }
    return true;
  }

  class UseChecker final : public Luau::AstVisitor {
  public:
    UseChecker(const std::string_view source_name,
      const ExtractedDeclarations& declared,
      const observer_ptr<const DeclaredNames> known,
      std::vector<ScriptDiagnostic>& out)
      : source_name_(source_name)
      , declared_(&declared)
      , known_(known)
      , diagnostics_(&out)
    {
    }

    auto visit(Luau::AstStatFunction* node) -> bool override
    {
      NoteMethod(*node->name, *node->func);
      return true;
    }

    auto visit(Luau::AstStatAssign* node) -> bool override
    {
      for (const auto& [variable, value] :
        std::views::zip(SpanOf(node->vars), SpanOf(node->values))) {
        if (auto* const function = value->as<Luau::AstExprFunction>()) {
          NoteMethod(*variable, *function);
        }
      }
      return true;
    }

    //! `local state = self.state` is the state under another name.
    auto visit(Luau::AstStatLocal* node) -> bool override
    {
      for (const auto& [variable, value] :
        std::views::zip(SpanOf(node->vars), SpanOf(node->values))) {
        if (IsOwnState(*value)) {
          states_.insert(variable);
        }
      }
      return true;
    }

    auto visit(Luau::AstExprIndexName* node) -> bool override
    {
      const auto name = std::string_view(node->index.value);
      const auto* const local = node->expr->as<Luau::AstExprLocal>();
      if (IsOwnState(*node->expr)
        || (local != nullptr && states_.contains(local->local))) {
        CheckName(name, NamesOf(declared_->state), node->indexLocation,
          DiagnosticCode::kUndeclaredState,
          "is not a state that the script declares");
        return true;
      }
      if (local != nullptr) {
        if (const auto message = messages_.find(local->local);
          message != messages_.end()) {
          CheckName(name, NamesOf(message->second->values), node->indexLocation,
            DiagnosticCode::kWrongMessage,
            fmt::format("is not a value of `{}`", message->second->name));
        }
        return true;
      }
      const auto* const owner = node->expr->as<Luau::AstExprIndexName>();
      if (known_ != nullptr && owner != nullptr
        && kState == owner->index.value) {
        CheckKnown(name, known_->state, node->indexLocation, false,
          "is a state of no script of the project");
      }
      return true;
    }

    auto visit(Luau::AstExprCall* node) -> bool override
    {
      const auto* const method = node->func->as<Luau::AstExprIndexName>();
      if (method == nullptr || !node->self) {
        return true;
      }
      const auto arguments = SpanOf(node->args);
      const auto* const name = arguments.empty()
        ? nullptr
        : arguments.front()->as<Luau::AstExprConstantString>();
      if (name == nullptr) {
        return true;
      }
      const auto called = std::string_view(method->index.value);
      if (called == "say" && IsSelf(*method->expr)) {
        CheckSaid(*name, arguments, node->location);
      } else if (known_ != nullptr) {
        CheckSpokenTo(called, *name);
      }
      return true;
    }

  private:
    //! Finds out what `self` is in a method, and what a message is.
    auto NoteMethod(const Luau::AstExpr& name, Luau::AstExprFunction& function)
      -> void
    {
      const auto* const member = name.as<Luau::AstExprIndexName>();
      const auto* const object
        = member != nullptr ? member->expr->as<Luau::AstExprLocal>() : nullptr;
      if (object == nullptr || object->local != declared_->script.get()) {
        return;
      }
      auto parameters = SpanOf(function.args);
      if (function.self != nullptr) {
        selves_.insert(function.self);
      } else if (!parameters.empty()) {
        selves_.insert(parameters.front());
        parameters = parameters.subspan(1);
      }
      const auto called = std::string_view(member->index.value);
      if (parameters.empty() || !called.starts_with("on_")) {
        return;
      }
      const auto& heard = declared_->hears;
      const auto message = std::ranges::find(
        heard, called.substr(3), &ScriptMessageDeclaration::name);
      if (message != heard.end()) {
        messages_.emplace(parameters.front(), observer_ptr { &*message });
      }
    }

    [[nodiscard]] auto IsSelf(const Luau::AstExpr& expression) const -> bool
    {
      const auto* const local = expression.as<Luau::AstExprLocal>();
      return local != nullptr && selves_.contains(local->local);
    }

    [[nodiscard]] auto IsOwnState(const Luau::AstExpr& expression) const -> bool
    {
      const auto* const member = expression.as<Luau::AstExprIndexName>();
      return member != nullptr && kState == member->index.value
        && IsSelf(*member->expr);
    }

    //! Checks `self:say("message", { … })`.
    auto CheckSaid(const Luau::AstExprConstantString& name,
      const std::span<Luau::AstExpr*> arguments, const Luau::Location& call)
      -> void
    {
      const auto& says = declared_->says;
      const auto message = std::ranges::find(
        says, TextOf(name), &ScriptMessageDeclaration::name);
      if (message == says.end()) {
        Report(DiagnosticCode::kWrongMessage,
          fmt::format("`{}` is not in what the script says", TextOf(name)),
          name.location, FindSimilarName(TextOf(name), NamesOf(says)), true);
        return;
      }
      auto given = std::vector<std::string_view> {};
      if (arguments.size() > 1) {
        const auto* const table = arguments[1]->as<Luau::AstExprTable>();
        if (table == nullptr) {
          return; // made elsewhere
        }
        for (const auto& item : table->items) {
          const auto* const key = item.key != nullptr
            ? item.key->as<Luau::AstExprConstantString>()
            : nullptr;
          if (key == nullptr) {
            return; // the name is computed
          }
          given.push_back(TextOf(*key));
          CheckValue(*message, *key, *item.value);
        }
      }
      for (const auto& value : message->values) {
        if (!value.has_default && !std::ranges::contains(given, value.name)) {
          Report(DiagnosticCode::kWrongMessage,
            fmt::format(
              "`{}` must be given with `{}`", value.name, message->name),
            call, {}, false);
        }
      }
    }

    auto CheckValue(const ScriptMessageDeclaration& message,
      const Luau::AstExprConstantString& key, const Luau::AstExpr& value)
      -> void
    {
      const auto declared = std::ranges::find(
        message.values, TextOf(key), &ScriptParamDeclaration::name);
      if (declared == message.values.end()) {
        CheckName(TextOf(key), NamesOf(message.values), key.location,
          DiagnosticCode::kWrongMessage,
          fmt::format("is not a value of `{}`", message.name));
      } else if (!CanBe(value, declared->type)) {
        Report(DiagnosticCode::kWrongMessage,
          fmt::format("`{}` of `{}` is a {}", declared->name, message.name,
            NameOf(declared->type)),
          value.location, {}, false);
      }
    }

    static auto NameOf(const ScriptParamType type) -> std::string
    {
      auto name = std::string(data::pak::scripting::to_string(type));
      std::ranges::transform(name, name.begin(), [](const char letter) -> char {
        return letter >= 'A' && letter <= 'Z'
          ? static_cast<char>(letter - 'A' + 'a')
          : letter;
      });
      return type == ScriptParamType::kInt32 ? "whole number" : name;
    }

    //! Checks what a script says to others, against all that is declared.
    auto CheckSpokenTo(const std::string_view called,
      const Luau::AstExprConstantString& name) -> void
    {
      const auto text = TextOf(name);
      if (called == "tell" || called == "hearing") {
        CheckKnown(text, known_->hears, name.location, true,
          "is heard by no script of the project");
      } else if (called == "on_change" || called == "nearest_with"
        || called == "with_state") {
        CheckKnown(text, known_->state, name.location, true,
          "is a state of no script of the project");
      } else if ((called == "on" || called == "once")
        && !std::ranges::contains(kActionEdges, text)) {
        CheckKnown(text, known_->says, name.location, true,
          "is said by no script of the project");
      }
    }

    auto CheckKnown(const std::string_view name,
      const std::vector<std::string>& known, const Luau::Location& location,
      const bool is_quoted, const std::string_view what) -> void
    {
      if (std::ranges::contains(known, name)) {
        return;
      }
      const auto names
        = std::vector<std::string_view> { known.begin(), known.end() };
      Report(DiagnosticCode::kNameOfNoScript,
        fmt::format("`{}` {}", name, what), location,
        FindSimilarName(name, names), is_quoted);
    }

    auto CheckName(const std::string_view name,
      const std::vector<std::string_view>& declared,
      const Luau::Location& location, const DiagnosticCode code,
      const std::string_view what) -> void
    {
      if (!std::ranges::contains(declared, name)) {
        Report(code, fmt::format("`{}` {}", name, what), location,
          FindSimilarName(name, declared), false);
      }
    }

    auto Report(const DiagnosticCode code, std::string message,
      const Luau::Location& location, const std::string_view meant,
      const bool is_quoted) -> void
    {
      const auto span = ToSpan(source_name_, location);
      auto help = std::optional<Suggestion> {};
      if (!meant.empty()) {
        help = Suggestion {
          .message = fmt::format("did you mean `{}`?", meant),
          .span = span,
          .replacement
          = is_quoted ? fmt::format("\"{}\"", meant) : std::string(meant),
        };
      }
      diagnostics_->push_back(ScriptDiagnostic {
        .severity = DiagnosticSeverity::kError,
        .code = code,
        .message = std::move(message),
        .labels
        = { DiagnosticLabel { .span = span, .message = {}, .primary = true } },
        .notes = {},
        .help = std::move(help),
        .slot = std::nullopt,
      });
    }

    std::string_view source_name_;
    observer_ptr<const ExtractedDeclarations> declared_;
    observer_ptr<const DeclaredNames> known_;
    observer_ptr<std::vector<ScriptDiagnostic>> diagnostics_;
    //! The variables that are `self`, and those that are its state.
    std::unordered_set<const Luau::AstLocal*> selves_;
    std::unordered_set<const Luau::AstLocal*> states_;
    //! The variables that are a message that the script hears.
    std::unordered_map<const Luau::AstLocal*,
      observer_ptr<const ScriptMessageDeclaration>>
      messages_;
  };

} // namespace

auto CheckDeclarationUse(Luau::AstStatBlock& root,
  const std::string_view source_name, const ExtractedDeclarations& declared,
  const observer_ptr<const DeclaredNames> known,
  std::vector<ScriptDiagnostic>& diagnostics) -> void
{
  auto checker = UseChecker { source_name, declared, known, diagnostics };
  root.visit(&checker);
}

} // namespace oxygen::scripting::detail
