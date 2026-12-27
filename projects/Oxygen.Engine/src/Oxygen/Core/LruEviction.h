//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <algorithm>
#include <cstddef>
#include <functional>
#include <iterator>
#include <list>
#include <optional>
#include <utility>

#include <Oxygen/Composition/TypeErased.h>
#include <Oxygen/Core/CachePolicyContract.h>

namespace oxygen {

template <typename K> struct LruEviction {
  using KeyType = K;
  using ValueType = TypeErased;
  using RefcountType = std::size_t;
  struct EntryType {
    KeyType key;
    ValueType value;
    RefcountType ref_count { 0 };
  };
  using ContainerType = std::list<EntryType>;
  using IteratorType = typename ContainerType::iterator;
  using CostType = std::size_t;
  using CostFunc = std::function<CostType(const ValueType&)>;

  LruEviction() = default;

  explicit LruEviction(const CostType budget, CostFunc cost_func = nullptr)
    : budget_(budget)
    , cost_func_(std::move(cost_func))
  {
  }

  auto SetBudget(const CostType budget) -> void { budget_ = budget; }
  [[nodiscard]] auto Budget() const noexcept -> CostType { return budget_; }
  [[nodiscard]] auto Consumed() const noexcept -> CostType { return consumed_; }
  auto SetCostFunction(CostFunc fn) -> void { cost_func_ = std::move(fn); }

  auto Clear() -> void
  {
    eviction_list_.clear();
    consumed_ = 0;
  }

  auto MakeEntry(const KeyType& key, const ValueType& value) const -> EntryType
  {
    return { .key = key, .value = value };
  }

  [[nodiscard]] auto IsEnd(const IteratorType& it) const noexcept -> bool
  {
    return it == eviction_list_.end();
  }

  [[nodiscard]] auto Cost(const ValueType& value) const -> size_t
  {
    if (cost_func_) {
      return cost_func_(value);
    }
    return 1;
  }

  auto Store(EntryType&& entry) -> IteratorType
  {
    entry.ref_count = 1;
    const auto item_cost = Cost(entry.value);
    if (consumed_ + item_cost > budget_) {
      return eviction_list_.end();
    }
    eviction_list_.emplace_front(std::move(entry));
    consumed_ += item_cost;
    return eviction_list_.begin();
  }

  auto TryReplace(IteratorType& it, const ValueType& value) -> bool
  {
    if (it->ref_count != 1) {
      return false;
    }
    const auto old_cost = Cost(it->value);
    const auto new_cost = Cost(value);
    if ((consumed_ - old_cost + new_cost) > budget_) {
      return false;
    }
    consumed_ = consumed_ - old_cost + new_cost;
    it->value = value;
    eviction_list_.splice(eviction_list_.begin(), eviction_list_, it);
    return true;
  }

  auto Evict(IteratorType& it) -> std::optional<EntryType>
  {
    if (it->ref_count != 1) {
      return std::nullopt;
    }
    consumed_ -= Cost(it->value);
    auto evicted = *it;
    it = eviction_list_.erase(it);
    return evicted;
  }

  auto CheckOut(IteratorType& it) -> void
  {
    ++it->ref_count;
    eviction_list_.splice(eviction_list_.begin(), eviction_list_, it);
  }

  //! Retire a publication irrespective of outstanding usages.
  auto Erase(IteratorType& it) -> EntryType
  {
    auto retired = *it;
    consumed_ -= Cost(retired.value);
    it = eviction_list_.erase(it);
    return retired;
  }

  auto CheckIn(IteratorType& it) -> std::optional<EntryType>
  {
    auto& refcount = it->ref_count;
    if (refcount == 0) {
      return std::nullopt;
    }
    --refcount;
    if (refcount == 0) {
      consumed_ -= Cost(it->value);
      auto evicted = *it;
      it = eviction_list_.erase(it);
      return evicted;
    }
    eviction_list_.splice(eviction_list_.begin(), eviction_list_, it);
    return std::nullopt;
  }

  auto EnforceBudget(std::function<void(const K&)> erase_map)
    -> PolicyBudgetStatus
  {
    while (consumed_ > budget_) {
      auto evicted_this_pass = false;
      for (auto it = eviction_list_.rbegin(); it != eviction_list_.rend();) {
        auto base_it = std::prev(it.base());
        if (base_it->ref_count == 1) {
          const auto key = base_it->key;
          erase_map(key);
          consumed_ -= Cost(base_it->value);
          it = std::make_reverse_iterator(eviction_list_.erase(base_it));
          evicted_this_pass = true;
          break;
        }
        ++it;
      }
      if (!evicted_this_pass) {
        break;
      }
    }
    return (consumed_ <= budget_) ? PolicyBudgetStatus::kSatisfied
                                  : PolicyBudgetStatus::kUnsatisfiedBestEffort;
  }

  [[nodiscard]] auto KeyOf(const IteratorType& it) const -> const KeyType&
  {
    return it->key;
  }
  [[nodiscard]] auto ValueOf(const IteratorType& it) const -> const ValueType&
  {
    return it->value;
  }
  [[nodiscard]] auto RefCountOf(const IteratorType& it) const -> std::size_t
  {
    return it->ref_count;
  }
  [[nodiscard]] auto EntryKey(const EntryType& entry) const -> const KeyType&
  {
    return entry.key;
  }
  [[nodiscard]] auto EntryValue(const EntryType& entry) const
    -> const ValueType&
  {
    return entry.value;
  }

private:
  CostType budget_ { 0 };
  CostType consumed_ { 0 };
  ContainerType eviction_list_;
  CostFunc cost_func_;
};

} // namespace oxygen
