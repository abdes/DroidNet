//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <atomic>
#include <cstdint>
#include <thread>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/api_export.h>

// What only a debug build finds out about how a table is used. A mistake stops
// the program where it is made.
namespace oxygen::detail {

//! Somebody has locked access to an item.
/*!
 Whoever has it must not ask for the same lock again, and two threads could wait
 for each other if one lock is asked for inside of another one of its kind.
*/
class LockedAccessCheck {
public:
  //! @param locks Has the locks. Only one of them may be asked for at a time.
  //! @param item Says which item it is, for the message.
  OXYGEN_BASE_API LockedAccessCheck(const void* locks, std::uint64_t item);
  OXYGEN_BASE_API ~LockedAccessCheck();

  //! Stops the program if this thread has one of these locks.
  OXYGEN_BASE_API static auto ExpectNone(const void* locks, std::uint64_t item)
    -> void;

  OXYGEN_MAKE_NON_COPYABLE(LockedAccessCheck)
  OXYGEN_MAKE_NON_MOVABLE(LockedAccessCheck)

private:
  const void* locks_;
  std::uint64_t item_;
  const LockedAccessCheck* outer_;
};

//! Somebody says that they are alone in a table.
class AloneCheck {
public:
  //! For as long as this object lives, no other thread may use the table.
  class Claim {
  public:
    explicit Claim(AloneCheck& check)
      : check_(&check)
    {
      check.ExpectNobodyElse();
      check.alone_.store(std::this_thread::get_id());
    }
    ~Claim() { check_->alone_.store({}); }

    OXYGEN_MAKE_NON_COPYABLE(Claim)
    OXYGEN_MAKE_NON_MOVABLE(Claim)

  private:
    AloneCheck* check_;
  };

  //! Stops the program if another thread has said that it is alone.
  OXYGEN_BASE_API auto ExpectNobodyElse() const -> void;

private:
  std::atomic<std::thread::id> alone_;
};

} // namespace oxygen::detail
