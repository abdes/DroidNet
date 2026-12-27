//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include <Oxygen/Base/Hash.h>
#include <Oxygen/Vortex/Shadows/Internal/ShadowCasterDependencies.h>
#include <Oxygen/Vortex/Types/ShadowCaster.h>

namespace oxygen::vortex::shadows::internal {

auto ShadowCasterDependencies::LiveRecordCount() const -> std::size_t
{
  return std::ranges::count_if(records_,
    [](const auto& entry) -> bool { return !entry.second.expired(); });
}

auto ShadowCasterDependencies::Intern(const ShadowCasterRecord& record,
  std::uint64_t hash) -> std::shared_ptr<const ShadowCasterRecord>
{
  const auto [first, last] = records_.equal_range(hash);
  for (auto it = first; it != last; ++it) {
    if (auto existing = it->second.lock(); existing && *existing == record) {
      return existing;
    }
  }
  auto result = std::make_shared<const ShadowCasterRecord>(record);
  records_.emplace(hash, result);
  return result;
}

auto ShadowCasterDependencies::Prune() -> void
{
  std::erase_if(
    records_, [](const auto& entry) -> bool { return entry.second.expired(); });
}

auto ShadowCasterDependencies::Build(
  const std::span<const ShadowCaster> casters,
  std::vector<ShadowCasterDependency>& dependencies) -> void
{
  // Build transactionally while the preceding snapshot keeps equal records
  // alive. Alternate the two vectors so their capacities survive frame reuse.
  scratch_.clear();
  scratch_.reserve(casters.size());
  for (const auto& [record, sphere] : casters) {
    auto hash = std::size_t { 0U };
    HashCombine(hash, record.node);
    HashCombine(hash, record.place.get());
    HashCombine(hash, record.lod);
    HashCombine(hash, record.submesh);
    HashCombine(hash, record.mesh_view);
    HashCombine(hash, record.mesh.ToPacked().get());
    HashCombine(hash, record.mesh_revision.get());
    HashCombine(hash, record.state.get());
    HashCombine(hash, record.material.ToPacked().get());
    HashCombine(hash, record.material_revision.get());
    scratch_.push_back({
      .sphere = sphere,
      .fingerprint = hash,
      .record = Intern(record, hash),
    });
  }
  dependencies.swap(scratch_);
  scratch_.clear();
}

} // namespace oxygen::vortex::shadows::internal
