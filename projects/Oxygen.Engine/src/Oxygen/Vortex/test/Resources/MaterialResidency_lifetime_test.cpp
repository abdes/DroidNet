//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cstddef>
#include <string>
#include <tuple>

#include <Oxygen/Content/EvictionEvents.h>
#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Resources/MaterialResidency.h>
#include <Oxygen/Vortex/ScenePrep/Handles.h>
#include <Oxygen/Vortex/test/Fixtures/MaterialResidencyTest.h>

namespace {

using oxygen::content::EvictionReason;
using oxygen::content::ResourceKey;

constexpr auto kTexture = ResourceKey { 2001U };

//! How long a material stays on the GPU.
class MaterialLifetimeTest
  : public oxygen::vortex::testing::MaterialResidencyTest {
protected:
  //! One that the asset loader has.
  [[nodiscard]] auto Load(const std::string& name, const Desc& desc = {},
    const ResourceKey texture = kTexture) -> Material
  {
    auto material = MakeMaterial(name, desc, { texture });
    Loader().SetAssetLoaded(material->GetAssetKey());
    return material;
  }

  //! Has the asset loader evict it.
  auto Unload(const oxygen::data::AssetKey& key) -> void
  {
    Loader().EmitMaterialAssetEviction(key, EvictionReason::kTrim);
  }
};

//! The asset loader evicts only what nobody holds.
NOLINT_TEST_F(MaterialLifetimeTest, ResidencyDoesNotHoldTheAsset)
{
  const auto material = Load("stone");
  std::ignore = Ask(material);
  std::ignore = Ask(material);
  EXPECT_EQ(material.use_count(), 1);
}

NOLINT_TEST_F(MaterialLifetimeTest, MaterialStaysAsLongAsTheLoaderHasIt)
{
  auto material = Load("stone");
  const auto key = material->GetAssetKey();
  const auto handle = Ask(material);
  material.reset();
  BeginFrame();
  EXPECT_TRUE(Contains(handle));
  EXPECT_TRUE(Textures().IsHeld(kTexture));

  Unload(key);
  BeginFrame();
  EXPECT_FALSE(Contains(handle));
  EXPECT_FALSE(Textures().IsHeld(kTexture));
  EXPECT_EQ(Residency().Materials().RevisionOf(handle).get(), 0U);
}

NOLINT_TEST_F(MaterialLifetimeTest, MaterialStaysAsLongAsSomebodyHoldsIt)
{
  auto material = Load("stone");
  const auto handle = Ask(material);
  Unload(material->GetAssetKey());
  BeginFrame();
  BeginFrame();
  EXPECT_TRUE(Contains(handle));
  EXPECT_EQ(Ask(material), handle);

  material.reset();
  BeginFrame();
  EXPECT_FALSE(Contains(handle));
}

//! The loader never says that it gives up what a script has made.
NOLINT_TEST_F(MaterialLifetimeTest, MadeMaterialLeavesWithItsLastHolder)
{
  auto material = MakeMaterial("made", {}, { kTexture });
  const auto handle = Ask(material);
  BeginFrame();
  EXPECT_TRUE(Contains(handle));

  material.reset();
  BeginFrame();
  EXPECT_FALSE(Contains(handle));
}

NOLINT_TEST_F(MaterialLifetimeTest, SharedRowStaysUntilItsLastAssetIsGone)
{
  auto first = Load("first");
  auto second = Load("second");
  const auto first_key = first->GetAssetKey();
  const auto second_key = second->GetAssetKey();
  const auto handle = Ask(first);
  ASSERT_EQ(Ask(second), handle);
  first.reset();
  second.reset();

  Unload(first_key);
  BeginFrame();
  EXPECT_TRUE(Contains(handle));

  Unload(second_key);
  BeginFrame();
  EXPECT_FALSE(Contains(handle));
}

//! The loader evicted it and has loaded it again before the frame starts.
NOLINT_TEST_F(MaterialLifetimeTest, MaterialThatIsLoadedAgainStays)
{
  auto material = Load("stone");
  const auto key = material->GetAssetKey();
  const auto handle = Ask(material);
  material.reset();
  Unload(key);
  material = Load("stone");
  EXPECT_EQ(Ask(material), handle);
  material.reset();
  BeginFrame();
  EXPECT_TRUE(Contains(handle));

  Unload(key);
  BeginFrame();
  EXPECT_FALSE(Contains(handle));
}

//! Frames on their way still read the row, so nobody else gets it before.
NOLINT_TEST_F(MaterialLifetimeTest, RowIsUsedAgainWithAnotherGeneration)
{
  auto material = MakeMaterial("old");
  const auto old_handle = Ask(material);
  material.reset();
  BeginFrame();
  ASSERT_FALSE(Contains(old_handle));

  auto bright = Desc {};
  bright.base_color[0] = 2.0F;
  const auto next = MakeMaterial("next", bright);
  EXPECT_NE(Ask(next).get(), old_handle.get());

  BeginFrame();
  BeginFrame();
  auto brighter = Desc {};
  brighter.base_color[0] = 3.0F;
  const auto last = MakeMaterial("last", brighter);
  const auto handle = Ask(last);
  EXPECT_EQ(handle.get(), old_handle.get());
  EXPECT_NE(handle.GenerationValue(), old_handle.GenerationValue());
  EXPECT_FALSE(Contains(old_handle));
}

class MaterialEvictionLimitTest : public MaterialLifetimeTest {
protected:
  [[nodiscard]] auto Limits() const
    -> oxygen::vortex::resources::MaterialResidency::Limits override
  {
    return { .max_eviction_visits_per_frame = 1U };
  }
};

//! One that somebody holds does not keep the others from their turn.
NOLINT_TEST_F(MaterialEvictionLimitTest, EachFrameVisitsALimitedNumber)
{
  const auto make = [&](const float scale) -> Material {
    auto desc = Desc {};
    desc.normal_scale = scale;
    return MakeMaterial(std::to_string(scale), desc);
  };
  const auto held = make(1.0F);
  auto second = make(2.0F);
  auto third = make(3.0F);
  const auto held_handle = Ask(held);
  const auto handles = std::array { Ask(second), Ask(third) };
  second.reset();
  third.reset();
  const auto left = [&]() -> std::size_t {
    return static_cast<std::size_t>(Contains(handles[0]))
      + static_cast<std::size_t>(Contains(handles[1]));
  };

  BeginFrame();
  EXPECT_GE(left(), 1U);
  constexpr auto kRounds = 4U;
  for (auto frame = 0U; frame < kRounds; ++frame) {
    BeginFrame();
  }
  EXPECT_EQ(left(), 0U);
  EXPECT_TRUE(Contains(held_handle));
}

NOLINT_TEST_F(MaterialLifetimeTest, StatsCountWhatComesAndGoes)
{
  auto stone = MakeMaterial("stone");
  auto bright = Desc {};
  bright.base_color[0] = 2.0F;
  const auto lamp = MakeMaterial("lamp", bright);
  auto broken = Desc {};
  broken.base_color[0] = -1.0F;
  std::ignore = Ask(stone);
  std::ignore = Ask(lamp);
  std::ignore = Ask(MakeMaterial("broken", broken));

  auto stats = Residency().GetStats();
  EXPECT_EQ(stats.coming, 2U);
  EXPECT_EQ(stats.ready, 0U);
  EXPECT_EQ(stats.failed, 1U);
  EXPECT_EQ(stats.sent_bytes, 0U);

  ASSERT_EQ(SendAndCount(), 2U);
  stats = Residency().GetStats();
  const auto sent = stats.sent_bytes;
  EXPECT_EQ(stats.coming, 0U);
  EXPECT_EQ(stats.ready, 2U);
  EXPECT_GT(sent, 0U);
  EXPECT_GE(stats.bytes, sent);

  stone.reset();
  BeginFrame();
  ASSERT_EQ(SendAndCount(), 0U);
  stats = Residency().GetStats();
  EXPECT_EQ(stats.ready, 1U);
  EXPECT_EQ(stats.added, 2U);
  EXPECT_EQ(stats.evicted, 1U);
  EXPECT_EQ(stats.most, 2U);
  EXPECT_EQ(stats.sent_bytes, sent);
}

} // namespace
