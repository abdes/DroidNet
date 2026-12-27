//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Each iteration is one frame, in which all indices come and go. The time for
// one index is the reciprocal of `items_per_second`.

#include <cstddef>
#include <cstdint>
#include <vector>

#include <benchmark/benchmark.h>

#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Nexus/IndexPool.h>
#include <Oxygen/Nexus/IndexReuse.h>

namespace {
namespace frame = oxygen::frame;
using Pool = oxygen::nexus::IndexPool<std::uint32_t>;
using Reuse = oxygen::nexus::IndexReuse<std::uint32_t>;

constexpr auto kSlotCount = frame::kFramesInFlight.get();

auto CountOf(const benchmark::State& state) -> std::size_t
{
  return static_cast<std::size_t>(state.range(0));
}

auto ReportIndices(benchmark::State& state) -> void
{
  state.SetItemsProcessed(state.iterations() * state.range(0));
}

auto PoolOneByOne(benchmark::State& state) -> void
{
  Pool pool;
  auto handles = std::vector<Pool::Handle>(CountOf(state));
  auto slot = 0U;
  for ([[maybe_unused]] auto _ : state) {
    pool.OnBeginFrame(frame::Slot { slot });
    for (auto& handle : handles) {
      handle = pool.Allocate();
    }
    for (const auto& handle : handles) {
      pool.Release(handle);
    }
    slot = (slot + 1U) % kSlotCount;
  }
  ReportIndices(state);
}

auto PoolTogether(benchmark::State& state) -> void
{
  Pool pool;
  auto handles = std::vector<Pool::Handle>(CountOf(state));
  auto slot = 0U;
  for ([[maybe_unused]] auto _ : state) {
    pool.OnBeginFrame(frame::Slot { slot });
    pool.Allocate(handles);
    pool.Release(handles);
    slot = (slot + 1U) % kSlotCount;
  }
  ReportIndices(state);
}

auto PoolReleaseNow(benchmark::State& state) -> void
{
  Pool pool;
  auto handles = std::vector<Pool::Handle>(CountOf(state));
  for ([[maybe_unused]] auto _ : state) {
    pool.Allocate(handles);
    for (const auto& handle : handles) {
      pool.ReleaseNow(handle);
    }
  }
  ReportIndices(state);
}

//! The same with tickets, for comparison: what waits for the GPU itself uses
//! them.
auto TicketFinishedAtOnce(benchmark::State& state) -> void
{
  Reuse reuse;
  const auto count = static_cast<std::uint32_t>(state.range(0));
  auto handles
    = std::vector<oxygen::nexus::VersionedIndex<std::uint32_t>>(count);
  for ([[maybe_unused]] auto _ : state) {
    for (auto index = 0U; index < count; ++index) {
      handles[index] = reuse.ActivateSlot(index);
    }
    for (const auto& handle : handles) {
      if (auto ticket = reuse.TryRetire(handle)) {
        benchmark::DoNotOptimize(ticket->Finalize());
      }
    }
  }
  ReportIndices(state);
}

BENCHMARK(PoolOneByOne)->Arg(1)->Arg(500)->Arg(3000)->Arg(30000);
BENCHMARK(PoolTogether)->Arg(1)->Arg(500)->Arg(3000)->Arg(30000);
BENCHMARK(PoolReleaseNow)->Arg(500)->Arg(3000);
BENCHMARK(TicketFinishedAtOnce)->Arg(500)->Arg(3000);

} // namespace
