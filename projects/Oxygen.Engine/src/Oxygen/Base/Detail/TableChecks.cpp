//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <thread>

#include <Oxygen/Base/Detail/TableChecks.h>
#include <Oxygen/Base/Logging.h>

namespace oxygen::detail {

namespace {
  // The innermost of those that this thread has at the moment.
  // NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
  thread_local const LockedAccessCheck* innermost { nullptr };
} // namespace

LockedAccessCheck::LockedAccessCheck(
  const void* const locks, const std::uint64_t item)
  : locks_(locks)
  , item_(item)
  , outer_(innermost)
{
  ExpectNone(locks, item);
  innermost = this;
}

LockedAccessCheck::~LockedAccessCheck() { innermost = outer_; }

auto LockedAccessCheck::ExpectNone(
  const void* const locks, const std::uint64_t item) -> void
{
  for (const auto* access = innermost; access != nullptr;
    access = access->outer_) {
    if (access->locks_ == locks) {
      ABORT_F("locked access to item {} inside of locked access to item {}: it "
              "could wait for ever",
        item, access->item_);
    }
  }
}

auto AloneCheck::ExpectNobodyElse() const -> void
{
  const auto alone = alone_.load();
  if (alone != std::thread::id {} && alone != std::this_thread::get_id()) {
    ABORT_F("a thread uses a table while another one has exclusive access");
  }
}

} // namespace oxygen::detail
