//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <ratio>
#include <string>
#include <vector>

#include <Oxygen/Content/EvictionEvents.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Graphics/Common/Detail/DeferredReclaimer.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/RendererTag.h>
#include <Oxygen/Vortex/Resources/GeometryResidency.h>
#include <Oxygen/Vortex/test/Fakes/AssetLoader.h>
#include <Oxygen/Vortex/test/Fixtures/GeometryResidencyTest.h>

namespace {
using oxygen::frame::Slot;
using oxygen::vortex::internal::RendererTagFactory;
using oxygen::vortex::testing::GeometryResidencyTest;

// CPU ownership/queue baseline with FakeGraphics. Native driver release cost is
// measured separately in application traces; this test has no timing assertion.
class GeometryMaintenanceBenchmark : public GeometryResidencyTest { };

NOLINT_TEST_F(GeometryMaintenanceBenchmark, DISABLED_LargeUnloadCpuBaseline)
{
  constexpr auto kAssetCount = std::uint32_t { 4096U };
  std::vector<oxygen::data::AssetKey> keys;
  keys.reserve(kAssetCount);
  for (std::uint32_t index = 0U; index < kAssetCount; ++index) {
    keys.push_back(MakeKey("maintenance-" + std::to_string(index)));
    (void)AskLoaded(keys.back(), MakeMesh());
  }
  auto& geometry = Residency();
  geometry.EnsureFrameResources();
  BeginFrame();
  for (const auto& key : keys) {
    Loader().EmitGeometryAssetEviction(
      key, oxygen::content::EvictionReason::kClear);
  }

  const auto budget = Limits().max_eviction_visits_per_frame;
  const auto drain_frames = (kAssetCount + budget - 1U) / budget;
  std::vector<double> samples;
  samples.reserve(drain_frames + 2U);
  auto& reclaimer = Gfx().GetDeferredReclaimer();
  for (std::size_t frame = 0U; frame < drain_frames + 2U; ++frame) {
    const auto slot = Slot { static_cast<std::uint32_t>(frame % 2U) };
    const auto start = std::chrono::steady_clock::now();
    reclaimer.OnBeginFrame(slot);
    geometry.OnFrameStart(RendererTagFactory::Get(), slot);
    samples.push_back(std::chrono::duration<double, std::micro>(
      std::chrono::steady_clock::now() - start)
        .count());
  }
  ASSERT_EQ(geometry.GetPendingUploadCount(), 0U);
  const auto first = samples.front();
  std::ranges::sort(samples);
  const auto p95 = samples.at((((samples.size() * 95U) + 99U) / 100U) - 1U);
  std::cout << "maintenance_cpu assets=" << kAssetCount << " budget=" << budget
            << " first_us=" << first << " p95_us=" << p95
            << " max_us=" << samples.back() << '\n';
}
} // namespace
