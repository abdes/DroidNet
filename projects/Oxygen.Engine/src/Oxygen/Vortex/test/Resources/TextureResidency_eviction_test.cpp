//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <tuple>

#if defined(_MSC_VER) && defined(_DEBUG)
#  include <new>

#  include <Oxygen/Graphics/Common/ResourceRegistry.h>
#  include <Oxygen/Graphics/Common/test/HeapAllocationFailure.h>
#endif
#include <Oxygen/Content/EvictionEvents.h>
#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Graphics/Common/Types/QueueRole.h>
#include <Oxygen/Graphics/Common/Types/ResourceStates.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/RendererTag.h>
#include <Oxygen/Vortex/Resources/ResidentTextures.h>
#include <Oxygen/Vortex/Resources/TextureResidency.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>
#include <Oxygen/Vortex/test/Fixtures/TexturePayloads.h>
#include <Oxygen/Vortex/test/Fixtures/TextureResidencyTest.h>

namespace {

using oxygen::content::EvictionReason;
using oxygen::content::ResourceKey;
using oxygen::vortex::testing::FakeGraphics;
using oxygen::vortex::testing::MakeCookedTexture1x1Rgba8Payload;
using oxygen::vortex::testing::MakeTightPackedTextureCube1x1Rgba8Payload;
using oxygen::vortex::testing::TextureResidencyTest;
using State = oxygen::vortex::resources::ResidentTexture::State;

[[nodiscard]] auto GetTextureDebugName(const oxygen::graphics::Texture* texture)
  -> std::string_view
{
  if (texture == nullptr) {
    return {};
  }
  return texture->GetDescriptor().debug_name;
}

[[nodiscard]] auto MakeTextureDebugName(const ResourceKey key) -> std::string
{
  return std::string("Texture(") + oxygen::content::to_string(key) + ")";
}

[[nodiscard]] auto CountSrvViewCreationsForIndex(
  const FakeGraphics& gfx, const uint32_t index) -> std::size_t
{
  return static_cast<std::size_t>(
    std::ranges::count_if(gfx.srv_view_log_.events,
      [&](const auto& e) -> auto { return e.index == index; }));
}

[[nodiscard]] auto LastSrvViewTextureForIndex(const FakeGraphics& gfx,
  const uint32_t index) -> const oxygen::graphics::Texture*
{
  for (auto& event : std::views::reverse(gfx.srv_view_log_.events)) {
    if (event.index == index) {
      return event.texture;
    }
  }
  return nullptr;
}

class TextureResidencyEvictionTest : public TextureResidencyTest {
protected:
  auto StartUploaderFrame(const std::uint32_t slot) const -> void
  {
    Uploader().OnFrameStart(oxygen::vortex::internal::RendererTagFactory::Get(),
      oxygen::frame::Slot { slot });
  }

  //! Requests `key`, completes its upload and publishes it.
  auto LoadResident(const ResourceKey key) -> oxygen::ShaderVisibleIndex
  {
    StartUploaderFrame(1);
    (void)Use(key);
    BeginFrame();
    StartUploaderFrame(2);
    BeginFrame();
    EXPECT_TRUE(IsReady(key));
    return Use(key);
  }

  //! The loader gives `key` up, and nobody uses it any more.
  auto GiveUpAndRelease(const ResourceKey key) -> void
  {
    Loader().EmitTextureEviction(key, EvictionReason::kTrim);
    Release(key);
  }

  [[nodiscard]] auto Placeholder() -> oxygen::ShaderVisibleIndex
  {
    return Use(ResourceKey::kPlaceholder);
  }
};

//! Eviction publishes the shared placeholder; the evicted version keeps its
//! descriptor, unchanged, until the frames that may read it complete.
NOLINT_TEST_F(TextureResidencyEvictionTest, EvictionPublishesPlaceholder)
{
  // Arrange
  const auto payload = MakeCookedTexture1x1Rgba8Payload();
  const ResourceKey key
    = Loader().PreloadCookedTexture(std::span(payload.data(), payload.size()));
  const auto loaded = LoadResident(key);
  ASSERT_NE(loaded, Placeholder());
  const auto descriptors = AllocatedSrvCount();
  const auto revision = Residency().LatestRevision();

  // Act
  GiveUpAndRelease(key);
  BeginFrame();

  // Assert: the placeholder is published; the old descriptor is untouched.
  EXPECT_FALSE(IsReady(key));
  EXPECT_GT(Residency().LatestRevision(), revision);
  EXPECT_EQ(CountSrvViewCreationsForIndex(Gfx(), loaded.get()), 1U);
  EXPECT_EQ(
    GetTextureDebugName(LastSrvViewTextureForIndex(Gfx(), loaded.get())),
    MakeTextureDebugName(key));
  EXPECT_EQ(AllocatedSrvCount(), descriptors);

  // Assert: the descriptor returns to the allocator once frames complete.
  CompleteRetiredFrames();
  EXPECT_EQ(AllocatedSrvCount(), descriptors - 1U);
  EXPECT_EQ(Use(key), Placeholder());
}

//! An evicted cube publishes the shared cube placeholder, so cube readers
//! never sample a 2D view.
NOLINT_TEST_F(
  TextureResidencyEvictionTest, CubeEvictionPublishesCubePlaceholder)
{
  // Arrange
  const auto payload = MakeTightPackedTextureCube1x1Rgba8Payload();
  const ResourceKey key
    = Loader().PreloadCookedTexture(std::span(payload.data(), payload.size()));
  const auto loaded = LoadResident(key);
  ASSERT_NE(loaded, Placeholder());

  // Act
  GiveUpAndRelease(key);
  BeginFrame();

  // Assert
  const auto evicted = Use(key);
  EXPECT_NE(evicted, loaded);
  EXPECT_NE(evicted, Placeholder());
  const auto* const texture = LastSrvViewTextureForIndex(Gfx(), evicted.get());
  ASSERT_NE(texture, nullptr);
  EXPECT_EQ(
    texture->GetDescriptor().texture_type, oxygen::TextureType::kTextureCube);
  EXPECT_EQ(texture->GetDescriptor().array_size, 6U);
  EXPECT_EQ(GetTextureDebugName(texture), "TextureResidency.PlaceholderCube");
}

//! Eviction discards late upload completions for in-flight uploads.
NOLINT_TEST_F(TextureResidencyEvictionTest, InFlightCompletionIsDiscarded)
{
  // Arrange
  const auto payload = MakeCookedTexture1x1Rgba8Payload();
  const ResourceKey key
    = Loader().PreloadCookedTexture(std::span(payload.data(), payload.size()));
  StartUploaderFrame(1);
  (void)Use(key);
  auto q = Gfx().GetFakeCommandQueue(oxygen::graphics::QueueRole::kTransfer);
  ASSERT_NE(q, nullptr);
  q->SetAutoComplete(false);
  q->CompleteThrough(0);
  BeginFrame();
  const auto descriptors = AllocatedSrvCount();

  // Act
  GiveUpAndRelease(key);
  BeginFrame();
  q->CompleteThrough(q->GetCurrentValue());
  StartUploaderFrame(2);
  BeginFrame();

  // Assert: nothing published for the discarded upload.
  EXPECT_FALSE(IsReady(key));
  EXPECT_EQ(AllocatedSrvCount(), descriptors);
  EXPECT_TRUE(std::ranges::none_of(
    Gfx().srv_view_log_.events, [&](const auto& event) -> bool {
      return GetTextureDebugName(event.texture) == MakeTextureDebugName(key);
    }));
}

//! An evicted entry reloads into a new version with a new descriptor.
NOLINT_TEST_F(
  TextureResidencyEvictionTest, EvictionThenReloadPublishesNewVersion)
{
  // Arrange
  const auto payload = MakeCookedTexture1x1Rgba8Payload();
  const ResourceKey key
    = Loader().PreloadCookedTexture(std::span(payload.data(), payload.size()));
  const auto first = LoadResident(key);
  const auto* const first_texture
    = LastSrvViewTextureForIndex(Gfx(), first.get());
  GiveUpAndRelease(key);
  BeginFrame();
  ASSERT_EQ(Use(key), Placeholder());

  // Act: the request above started the reload; complete it.
  BeginFrame();
  StartUploaderFrame(3);
  BeginFrame();

  // Assert
  ASSERT_TRUE(IsReady(key));
  const auto second = Use(key);
  EXPECT_NE(second, Placeholder());
  const auto* const second_texture
    = LastSrvViewTextureForIndex(Gfx(), second.get());
  EXPECT_EQ(GetTextureDebugName(second_texture), MakeTextureDebugName(key));
  EXPECT_NE(second_texture, first_texture);
}

//! A repeated eviction of an evicted entry changes nothing.
NOLINT_TEST_F(TextureResidencyEvictionTest, EvictionIsIdempotent)
{
  // Arrange
  const auto payload = MakeCookedTexture1x1Rgba8Payload();
  const ResourceKey key
    = Loader().PreloadCookedTexture(std::span(payload.data(), payload.size()));
  (void)LoadResident(key);
  GiveUpAndRelease(key);
  BeginFrame();
  const auto views = Gfx().srv_view_log_.events.size();
  const auto revision = Residency().LatestRevision();

  // Act
  Loader().EmitTextureEviction(key, EvictionReason::kTrim);
  BeginFrame();

  // Assert
  EXPECT_EQ(Gfx().srv_view_log_.events.size(), views);
  EXPECT_EQ(Residency().LatestRevision(), revision);
}

//! It leaves the GPU when the loader has given it up, and the last who holds it
//! has let go. Until then it is the same, under the same index.
NOLINT_TEST_F(TextureResidencyEvictionTest, HeldTextureStaysUntilTheLastLetsGo)
{
  const auto payload = MakeCookedTexture1x1Rgba8Payload();
  const auto key = Loader().PreloadCookedTexture(std::span(payload));
  const auto index = LoadResident(key);
  auto material = Residency().Hold(key);
  auto mask = Residency().Hold(key);
  Release(key);
  EXPECT_EQ(material, mask);
  EXPECT_EQ(mask->index, index);
  ASSERT_NE(mask->texture, nullptr);
  EXPECT_EQ(mask->texture->GetDescriptor().initial_state,
    oxygen::graphics::ResourceStates::kCommon);

  Loader().EmitTextureEviction(key, EvictionReason::kTrim);
  BeginFrame();
  EXPECT_EQ(material->index, index);
  material.reset();
  BeginFrame();
  EXPECT_TRUE(IsReady(key));
  EXPECT_EQ(mask->index, index);
  mask.reset();
  BeginFrame();
  EXPECT_EQ(StateOf(key), State::kGone);
}

NOLINT_TEST_F(TextureResidencyEvictionTest, StatsCountWhatComesAndGoes)
{
  const auto payload = MakeCookedTexture1x1Rgba8Payload();
  const auto key = Loader().PreloadCookedTexture(std::span(payload));
  std::ignore = LoadResident(key);
  auto stats = Residency().GetStats();
  constexpr auto kTexelBytes = 4U;
  EXPECT_EQ(stats.ready, 1U);
  EXPECT_GE(stats.bytes, kTexelBytes);
  EXPECT_EQ(stats.sent_bytes, stats.bytes);

  Release(key);
  Loader().EmitTextureEviction(key, EvictionReason::kTrim);
  BeginFrame();
  stats = Residency().GetStats();
  EXPECT_EQ(stats.ready, 0U);
  EXPECT_EQ(stats.bytes, 0U);
  EXPECT_EQ(stats.added, 1U);
  EXPECT_EQ(stats.evicted, 1U);
  EXPECT_GT(stats.sent_bytes, 0U);
}

//! Materials let go of their textures only after the mounts are cleared.
NOLINT_TEST_F(TextureResidencyEvictionTest, TextureClearedWhileItIsHeldStays)
{
  const auto payload = MakeCookedTexture1x1Rgba8Payload();
  const auto key = Loader().PreloadCookedTexture(std::span(payload));
  const auto index = LoadResident(key);
  Loader().EmitTextureEviction(key, EvictionReason::kClear);
  BeginFrame();
  EXPECT_TRUE(IsReady(key));
  EXPECT_EQ(Use(key), index);
  Release(key);
  BeginFrame();
  EXPECT_EQ(StateOf(key), State::kGone);
}

//! One that nobody holds stays as long as the loader keeps it.
NOLINT_TEST_F(TextureResidencyEvictionTest, TheLoaderDecidesWhatStays)
{
  const auto payload = MakeCookedTexture1x1Rgba8Payload();
  const auto key = Loader().PreloadCookedTexture(std::span(payload));
  (void)LoadResident(key);
  Release(key);
  BeginFrame();
  EXPECT_TRUE(IsReady(key));
}

//! The loader never says that it gives up what found no room in its cache.
NOLINT_TEST_F(
  TextureResidencyEvictionTest, TextureOutsideTheCacheLeavesWithItsLastUser)
{
  const auto payload = MakeCookedTexture1x1Rgba8Payload();
  const auto key = Loader().PreloadCookedTexture(std::span(payload));
  StartUploaderFrame(1);
  (void)Use(key);
  Loader().TrimCache(); // Without a notice, as when it was never there.
  BeginFrame();
  StartUploaderFrame(2);
  BeginFrame();
  EXPECT_TRUE(IsReady(key));
  Release(key);
  BeginFrame();
  EXPECT_EQ(StateOf(key), State::kGone);
}

class TextureResidencyEvictionBudgetTest : public TextureResidencyEvictionTest {
protected:
  [[nodiscard]] auto Limits() const
    -> oxygen::vortex::resources::TextureResidency::UploadLimits override
  {
    auto limits = oxygen::vortex::resources::TextureResidency::UploadLimits {};
    limits.max_eviction_visits_per_frame = 1U;
    return limits;
  }
};

NOLINT_TEST_F(TextureResidencyEvictionBudgetTest,
  DelayedDuplicateEvictionCannotInvalidateReload)
{
  const auto payload = MakeCookedTexture1x1Rgba8Payload();
  const auto key = Loader().PreloadCookedTexture(payload);
  (void)LoadResident(key);
  Loader().EmitTextureEviction(key, EvictionReason::kTrim);
  GiveUpAndRelease(key);
  BeginFrame();
  EXPECT_FALSE(IsReady(key));
  EXPECT_EQ(Use(key), Placeholder());
  BeginFrame();
  StartUploaderFrame(0);
  BeginFrame();
  EXPECT_TRUE(IsReady(key));
  EXPECT_NE(Use(key), Placeholder());
}

NOLINT_TEST_F(
  TextureResidencyEvictionBudgetTest, PinnedVisitsYieldToOtherEvictions)
{
  const auto payload = MakeCookedTexture1x1Rgba8Payload();
  const auto pinned = Loader().MintSyntheticTextureKey();
  const auto other = Loader().MintSyntheticTextureKey();
  Loader().SetCookedTexturePayload(pinned, payload);
  Loader().SetCookedTexturePayload(other, payload);
  (void)Use(pinned);
  (void)LoadResident(other);
  const auto other_loaded = Use(other);
  const auto other_texture = Residency().Textures().Find(other);
  Loader().EmitTextureEviction(pinned, EvictionReason::kRefCountZero);
  GiveUpAndRelease(other);
  BeginFrame();
  EXPECT_TRUE(IsReady(pinned));
  EXPECT_EQ(other_texture->index, other_loaded);
  BeginFrame();
  EXPECT_TRUE(IsReady(pinned));
  EXPECT_EQ(other_texture->index, Placeholder());
  Release(pinned);
  BeginFrame();
  EXPECT_FALSE(IsReady(pinned));
}

#if defined(_MSC_VER) && defined(_DEBUG)
NOLINT_TEST_F(TextureResidencyEvictionBudgetTest,
  AllocationFailurePreservesEvictionForRetry)
{
  const auto payload = MakeCookedTexture1x1Rgba8Payload();
  const auto key = Loader().PreloadCookedTexture(payload);
  (void)LoadResident(key);
  const auto before = Gfx().GetResourceRegistry().GetRegisteredResourceCount();
  GiveUpAndRelease(key);
  bool failed = false;
  {
    const oxygen::graphics::testing::HeapAllocationFailure deny_allocations;
    try {
      BeginFrame();
    } catch (const std::bad_alloc&) {
      failed = true;
    }
  }
  EXPECT_TRUE(failed);
  EXPECT_EQ(Gfx().GetResourceRegistry().GetRegisteredResourceCount(), before);
  EXPECT_TRUE(IsReady(key));
  BeginFrame();
  CompleteRetiredFrames();
  EXPECT_EQ(
    Gfx().GetResourceRegistry().GetRegisteredResourceCount(), before - 1U);
  EXPECT_EQ(Use(key), Placeholder());
}
#endif

} // namespace
