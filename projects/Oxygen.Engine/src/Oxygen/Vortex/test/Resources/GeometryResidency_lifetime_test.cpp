//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

#include <Oxygen/Content/EvictionEvents.h>
#include <Oxygen/Core/Types/AssetKey.h>
#if defined(_MSC_VER) && defined(_DEBUG)
#  include <new>

#  include <Oxygen/Graphics/Common/test/HeapAllocationFailure.h>
#endif
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Resources/GeometryResidency.h>
#include <Oxygen/Vortex/ScenePrep/Handles.h>
#include <Oxygen/Vortex/test/Fixtures/GeometryResidencyTest.h>

namespace {

using oxygen::content::EvictionReason;
using oxygen::vortex::sceneprep::GeometryHandle;

//! Its vertices and its indices.
constexpr auto kBuffersPerMesh = std::size_t { 2U };

//! How long a mesh stays on the GPU.
class MeshLifetimeTest : public oxygen::vortex::testing::GeometryResidencyTest {
protected:
  //! Has the asset loader evict it.
  auto Unload(const oxygen::data::AssetKey& key) -> void
  {
    Loader().EmitGeometryAssetEviction(key, EvictionReason::kTrim);
  }

  //! One that the asset loader has, and that is ready.
  auto MakeReady(const oxygen::data::AssetKey& key, const Mesh& mesh)
    -> GeometryHandle
  {
    const auto handle = AskLoaded(key, mesh);
    std::ignore = SendAndCount();
    BeginFrame();
    EXPECT_TRUE(IsReady(handle));
    return handle;
  }
};

//! The asset loader evicts only what nobody holds.
NOLINT_TEST_F(MeshLifetimeTest, MeshIsHeldOnlyUntilItHasArrived)
{
  const auto mesh = MakeMesh();
  std::ignore = Ask(MakeKey("rock"), mesh);
  EXPECT_EQ(mesh.use_count(), 2);
  std::ignore = SendAndCount();
  BeginFrame();
  EXPECT_EQ(mesh.use_count(), 1);
}

NOLINT_TEST_F(MeshLifetimeTest, MeshStaysAsLongAsTheLoaderHasIt)
{
  const auto key = MakeKey("rock");
  const auto handle = MakeReady(key, MakeMesh());
  const auto before = ResourceCount();
  BeginFrame();
  EXPECT_TRUE(IsReady(handle));

  Unload(key);
  BeginFrame();
  EXPECT_EQ(Find(handle), nullptr);
  // Frames on their way still read it.
  EXPECT_EQ(ResourceCount(), before);
  CompleteFrames();
  EXPECT_EQ(ResourceCount(), before - kBuffersPerMesh);
}

NOLINT_TEST_F(MeshLifetimeTest, MeshStaysAsLongAsSomebodyHoldsIt)
{
  const auto key = MakeKey("rock");
  auto mesh = MakeMesh();
  const auto handle = MakeReady(key, mesh);
  Unload(key);
  BeginFrame();
  BeginFrame();
  EXPECT_TRUE(IsReady(handle));
  EXPECT_EQ(Ask(key, mesh), handle);
  EXPECT_EQ(SendAndCount(), 0U);

  mesh.reset();
  BeginFrame();
  EXPECT_EQ(Find(handle), nullptr);
}

//! The loader never says that it gives up what a script has made.
NOLINT_TEST_F(MeshLifetimeTest, MadeMeshLeavesWithItsLastHolder)
{
  auto mesh = MakeMesh();
  const auto handle = Ask(MakeKey("made"), mesh);
  std::ignore = SendAndCount();
  BeginFrame();
  EXPECT_TRUE(IsReady(handle));

  mesh.reset();
  BeginFrame();
  EXPECT_EQ(Find(handle), nullptr);
}

//! The loader evicted it and has loaded it again before the frame starts.
NOLINT_TEST_F(MeshLifetimeTest, MeshThatIsLoadedAgainStays)
{
  const auto key = MakeKey("rock");
  const auto handle = MakeReady(key, MakeMesh());
  Unload(key);
  EXPECT_EQ(AskLoaded(key, MakeMesh()), handle);
  std::ignore = SendAndCount();
  BeginFrame();
  EXPECT_TRUE(IsReady(handle));

  Unload(key);
  BeginFrame();
  EXPECT_EQ(Find(handle), nullptr);
}

//! It leaves while its pieces are on their way. They arrive later, when its
//! place is that of another mesh.
NOLINT_TEST_F(MeshLifetimeTest, MeshThatLeavesOnItsWayIsNotMissed)
{
  auto mesh = MakeMesh();
  const auto handle = Ask(MakeKey("old"), mesh);
  std::ignore = SendAndCount();
  mesh.reset();
  BeginFrameWithoutArrivals();
  EXPECT_EQ(Find(handle), nullptr);
  EXPECT_EQ(Residency().GetPendingUploadCount(), 0U);
  BeginFrameWithoutArrivals();
  BeginFrameWithoutArrivals();

  const auto next = MakeMesh();
  const auto next_handle = Ask(MakeKey("next"), next);
  EXPECT_EQ(next_handle.get(), handle.get());
  EXPECT_NE(next_handle, handle);
  BeginFrame();
  EXPECT_FALSE(IsReady(next_handle));
  std::ignore = SendAndCount();
  BeginFrame();
  EXPECT_TRUE(IsReady(next_handle));
}

class MeshEvictionLimitTest : public MeshLifetimeTest {
protected:
  [[nodiscard]] auto Limits() const
    -> oxygen::vortex::resources::GeometryResidency::Limits override
  {
    return { .max_eviction_visits_per_frame = 1U };
  }
};

//! All LODs of an asset go, one in each frame.
NOLINT_TEST_F(MeshEvictionLimitTest, EachFrameEvictsALimitedNumber)
{
  constexpr auto kLods = 4U;
  const auto key = MakeKey("rock");
  auto handles = std::vector<GeometryHandle> {};
  for (auto lod = 0U; lod < kLods; ++lod) {
    handles.push_back(AskLoaded(key, MakeMesh(), lod));
  }
  std::ignore = SendAndCount();
  BeginFrame();
  Unload(key);

  const auto count_ready = [&]() -> std::uint32_t {
    return static_cast<std::uint32_t>(std::ranges::count_if(
      handles, [&](const auto handle) -> bool { return IsReady(handle); }));
  };
  for (auto left = kLods; left > 0U; --left) {
    EXPECT_EQ(count_ready(), left);
    BeginFrame();
  }
  EXPECT_EQ(count_ready(), 0U);
}

#if defined(_MSC_VER) && defined(_DEBUG)
//! Memory runs out in the middle of an eviction.
NOLINT_TEST_F(MeshLifetimeTest, FailedEvictionIsDoneInTheNextFrame)
{
  const auto key = MakeKey("rock");
  const auto handle = MakeReady(key, MakeMesh());
  const auto before = ResourceCount();
  Unload(key);
  auto failed = false;
  {
    const oxygen::graphics::testing::HeapAllocationFailure deny_allocations;
    try {
      BeginFrameWithoutArrivals();
    } catch (const std::bad_alloc&) {
      failed = true;
    }
  }
  EXPECT_TRUE(failed);

  BeginFrameWithoutArrivals();
  EXPECT_EQ(Find(handle), nullptr);
  CompleteFrames();
  EXPECT_EQ(ResourceCount(), before - kBuffersPerMesh);
}
#endif

NOLINT_TEST_F(MeshLifetimeTest, StatsCountWhatComesAndGoes)
{
  auto mesh = MakeMesh();
  const auto key = MakeKey("rock");
  std::ignore = Ask(key, mesh);
  EXPECT_EQ(Residency().GetStats().coming, 1U);

  const auto sent = SendAndCount();
  BeginFrame();
  auto stats = Residency().GetStats();
  EXPECT_EQ(stats.coming, 0U);
  EXPECT_EQ(stats.ready, 1U);
  EXPECT_EQ(stats.bytes, sent);
  EXPECT_EQ(stats.sent_bytes, sent);

  mesh.reset();
  BeginFrame();
  stats = Residency().GetStats();
  EXPECT_EQ(stats.ready, 0U);
  EXPECT_EQ(stats.bytes, 0U);
  EXPECT_EQ(stats.added, 1U);
  EXPECT_EQ(stats.evicted, 1U);
  EXPECT_EQ(stats.sent_bytes, sent);
}

} // namespace
