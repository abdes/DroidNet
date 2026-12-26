//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <string>

#include <fmt/format.h>

#include <Oxygen/Vortex/Resources/ResidencyStats.h>

namespace oxygen::vortex::resources {

auto ResidencyStats::operator+=(const ResidencyStats& other) -> ResidencyStats&
{
  ready += other.ready;
  coming += other.coming;
  failed += other.failed;
  bytes += other.bytes;
  most += other.most;
  added += other.added;
  evicted += other.evicted;
  sent_bytes += other.sent_bytes;
  return *this;
}

auto to_string(const ResidencyStats& stats) -> std::string
{
  constexpr auto kBytesPerMebibyte = 1024.0 * 1024.0;
  return fmt::format("{} ready, {} coming, {} failed, {:.1f} MB; at most {} at "
                     "a time, {} added, {} evicted, {:.1f} MB sent",
    stats.ready, stats.coming, stats.failed,
    static_cast<double>(stats.bytes) / kBytesPerMebibyte, stats.most,
    stats.added, stats.evicted,
    static_cast<double>(stats.sent_bytes) / kBytesPerMebibyte);
}

} // namespace oxygen::vortex::resources
