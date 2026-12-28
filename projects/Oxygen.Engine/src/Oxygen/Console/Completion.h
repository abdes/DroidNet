//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <string>

#include <Oxygen/Console/api_export.h>

namespace oxygen::console {

//! What a name in the console stands for.
enum class CompletionKind : uint8_t {
  kCommand,
  kCVar,
};

//! A name that completes what was typed.
struct CompletionCandidate {
  CompletionKind kind { CompletionKind::kCommand };
  std::string token;
  std::string help;
};

//! A command or a variable, and how much it was used in this session.
struct ConsoleSymbol {
  CompletionKind kind { CompletionKind::kCommand };
  std::string token;
  std::string help;
  uint64_t usage_frequency { 0 };
  uint64_t usage_last_tick { 0 };
};

OXGN_CONS_NDAPI auto to_string(CompletionKind value) -> const char*;

} // namespace oxygen::console
