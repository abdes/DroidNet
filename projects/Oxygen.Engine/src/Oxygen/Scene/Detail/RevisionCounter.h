//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <algorithm>
#include <utility>
#include <vector>

#include <Oxygen/Composition/Typed.h>

namespace oxygen::scene::detail {

//! Gives out the revisions of one kind of thing in a scene.
template <typename Revision> class RevisionCounter {
public:
  //! The number for a thing that is new or different.
  auto Next() noexcept -> Revision
  {
    last_ = Revision { last_.get() + 1U };
    return last_;
  }

  //! The last number that was given out: another one when any of the things is
  //! different, or gone.
  [[nodiscard]] auto Last() const noexcept -> Revision { return last_; }

  //! Remembers for the next update that a number has to be used, though there
  //! is no thing to put it on.
  auto Note() noexcept -> void { is_noted_ = true; }

  auto CountNoted() noexcept -> void
  {
    if (std::exchange(is_noted_, false)) {
      Next();
    }
  }

private:
  Revision last_ {};
  bool is_noted_ { false };
};

//! A counter for each type of component.
template <typename Revision> class CountersByType {
public:
  auto Of(const TypeId type) -> RevisionCounter<Revision>&
  {
    auto known = std::ranges::find(entries_, type, &Entry::type);
    if (known == entries_.end()) {
      known = entries_.insert(known, Entry { .type = type, .counter = {} });
    }
    return known->counter;
  }

  [[nodiscard]] auto Last(const TypeId type) const noexcept -> Revision
  {
    const auto known = std::ranges::find(entries_, type, &Entry::type);
    return known != entries_.end() ? known->counter.Last() : Revision {};
  }

  auto CountNoted() noexcept -> void
  {
    for (auto& entry : entries_) {
      entry.counter.CountNoted();
    }
  }

private:
  struct Entry {
    TypeId type { kInvalidTypeId };
    RevisionCounter<Revision> counter;
  };
  std::vector<Entry> entries_;
};

} // namespace oxygen::scene::detail
