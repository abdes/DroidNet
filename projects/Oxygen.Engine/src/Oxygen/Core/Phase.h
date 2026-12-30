//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <type_traits>

#include <Oxygen/Base/EnumIndexedArray.h>

namespace oxygen::core {

//! Ordered list of engine frame phases
/*!
 Canonical, ordered list of engine frame phases. The numeric values are
 intentionally stable and must match the engine frame loop ordering. These
 enumerators are used for PhaseMask bit operations and indexing into the phase
 registry tables.

 A module says with them when it wants its turn. What is known about a phase,
 for people and for tools, is in `PhaseRegistry.h`.
*/
enum class PhaseId : std::uint32_t {
  kFirst = 0,

  kFrameStart = kFirst,
  kInput = 1,
  kNetworkReconciliation = 2,
  kRandomSeedManagement = 3,
  kFixedSimulation = 4,
  kFixedSceneMutation = 5,
  kPhysicsStep = 6,
  kGameplay = 7,
  kSceneMutation = 8,
  kTransformPropagation = 9,
  kPublishViews = 10,
  kSnapshot = 11,
  kParallelTasks = 12,
  kPostParallel = 13,
  kGuiUpdate = 14,
  kPreRender = 15,
  kRender = 16,
  kCompositing = 17,
  kPresent = 18,
  kAsyncPoll = 19,
  kBudgetAdapt = 20,
  kFrameEnd = 21,
  kDetachedServices = 22,

  kCount = 23, // Must be last
};
using PhaseIndex = EnumAsIndex<PhaseId>;

//! Bitmask type for PhaseId values
/*!
 PhaseMask is the compact integer type used for bitmask operations that
 represent sets of phases. It is intentionally a 32-bit unsigned type to allow
 efficient bit operations across the commonly-sized PhaseId enum.
*/
using PhaseMask = std::uint32_t;

//! MakePhaseMask helper
/*!
 Build a PhaseMask for a single PhaseId at compile time.

 @param id PhaseId enumerator to construct the mask for.
 @return PhaseMask with the bit for `id` set.
*/
constexpr auto MakePhaseMask(PhaseId id) noexcept
{
  return 1U << static_cast<std::underlying_type_t<PhaseId>>(id);
}

} // namespace oxygen::core
