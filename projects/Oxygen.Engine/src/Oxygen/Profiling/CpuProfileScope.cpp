//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <source_location>
#include <string>
#include <string_view>
#include <utility>

#include <Oxygen/Profiling/CpuProfileScope.h>
#include <Oxygen/Profiling/Internal/CpuProfileCoordinator.h>
#include <Oxygen/Profiling/ProfileScope.h>
#ifdef OXYGEN_WITH_TRACY
#  include <Oxygen/Tracy/Cpu.h>
#endif

namespace oxygen::profiling {

CpuProfileScope::CpuProfileScope(
  const CpuProfileScopeDesc& desc, const std::source_location callsite)
{
  const auto state = internal::BeginCpuScope(desc, callsite);
  tracy_zone_state_ = state.tracy_zone_state;
  flags_ = state.flags;
}

CpuProfileScope::CpuProfileScope(const std::string_view label,
  const ProfileCategory category, ScopeVariables variables,
  const ProfileColor color, const std::source_location callsite)
  : CpuProfileScope(
      CpuProfileScopeDesc {
        .label = std::string(label),
        .variables = std::move(variables),
        .category = category,
        .color = color,
      },
      callsite)
{
}

CpuProfileScope::~CpuProfileScope()
{
  internal::EndCpuScope(internal::CpuScopeState {
    .tracy_zone_state = tracy_zone_state_,
    .flags = flags_,
  });
}

auto MarkFrame() -> void
{
#ifdef OXYGEN_WITH_TRACY
  tracy::cpu::MarkFrame();
#endif
}

} // namespace oxygen::profiling
