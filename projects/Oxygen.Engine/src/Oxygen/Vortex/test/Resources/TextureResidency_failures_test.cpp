//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <ranges>
#include <span>
#include <string_view>

#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/RendererTag.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>
#include <Oxygen/Vortex/test/Fixtures/TexturePayloads.h>
#include <Oxygen/Vortex/test/Fixtures/TextureResidencyTest.h>

namespace {

using oxygen::content::ResourceKey;
using oxygen::vortex::testing::FakeGraphics;
using oxygen::vortex::testing::MakeCookedTexture1x1Rgba8Payload;
using oxygen::vortex::testing::MakeCookedTexture4x4Bc1Payload;
using oxygen::vortex::testing::MakeTightPackedTextureCube1x1Rgba8Payload;
using oxygen::vortex::testing::TextureResidencyTest;

[[nodiscard]] auto GetTextureDebugName(const oxygen::graphics::Texture* texture)
  -> std::string_view
{
  if (texture == nullptr) {
    return {};
  }
  return texture->GetDescriptor().debug_name;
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

class TextureResidencyFailureTest : public TextureResidencyTest {
protected:
  [[nodiscard]] auto ErrorIndex() -> oxygen::ShaderVisibleIndex
  {
    return Use(ResourceKey::kError);
  }
};

class TextureResidencyUploadFailureTest : public TextureResidencyTest { };

//! Every failed entry publishes the one shared error binding.
/*! Verified through fake-backend SRV view telemetry and the publicly
    observable `TextureDesc::debug_name`. */
NOLINT_TEST_F(TextureResidencyFailureTest, ErrorTexture_IsSharedAndObservable)
{
  // Arrange
  const auto before = AllocatedSrvCount();
  const ResourceKey key_a = Loader().MintSyntheticTextureKey();
  const ResourceKey key_b = Loader().MintSyntheticTextureKey();
  (void)Use(key_a);
  (void)Use(key_b);

  // Act: drain queued load failures.
  BeginFrame();

  // Assert
  const auto idx_a = Use(key_a);
  EXPECT_EQ(idx_a, Use(key_b));
  EXPECT_EQ(idx_a, ErrorIndex());
  EXPECT_EQ(AllocatedSrvCount(), before);
  EXPECT_EQ(GetTextureDebugName(LastSrvViewTextureForIndex(Gfx(), idx_a.get())),
    "TextureResidency.Error2D");
}

//! A load failure publishes the error binding instead of the placeholder,
//! without rewriting either descriptor.
NOLINT_TEST_F(TextureResidencyFailureTest, LoadFailure_PublishesError)
{
  // Arrange
  const ResourceKey key = Loader().MintSyntheticTextureKey();
  const auto loading = Use(key);
  const auto views = Gfx().srv_view_log_.events.size();
  const auto revision = Residency().LatestRevision();

  // Act: drain queued load failure.
  BeginFrame();

  // Assert
  EXPECT_EQ(loading, Use(ResourceKey::kPlaceholder));
  EXPECT_EQ(Use(key), ErrorIndex());
  EXPECT_TRUE(HasFailed(key));
  EXPECT_GT(Residency().LatestRevision(), revision);
  EXPECT_EQ(Gfx().srv_view_log_.events.size(), views);
}

//! A failed entry keeps publishing the error binding; later frames change
//! nothing.
NOLINT_TEST_F(TextureResidencyFailureTest, ForcedError_IsDeterministic)
{
  // Arrange
  const ResourceKey key = Loader().MintSyntheticTextureKey();
  (void)Use(key);
  BeginFrame();
  const auto revision = Residency().LatestRevision();
  const auto views = Gfx().srv_view_log_.events.size();

  // Act
  const auto index = Use(key);
  BeginFrame();

  // Assert
  EXPECT_EQ(index, ErrorIndex());
  EXPECT_EQ(Use(key), index);
  EXPECT_EQ(Residency().LatestRevision(), revision);
  EXPECT_EQ(Gfx().srv_view_log_.events.size(), views);
}

//! Unsupported formats publish the error binding.
NOLINT_TEST_F(TextureResidencyFailureTest, UnsupportedFormat_Rejected)
{
  // Arrange
  const auto before = AllocatedSrvCount();
  const ResourceKey key = Loader().MintSyntheticTextureKey();
  const auto payload = MakeCookedTexture4x4Bc1Payload();
  Loader().PreloadCookedTexture(key, std::span(payload.data(), payload.size()));
  (void)Use(key);

  // Act: process the queued upload attempt.
  BeginFrame();

  // Assert
  EXPECT_EQ(Use(key), ErrorIndex());
  EXPECT_EQ(AllocatedSrvCount(), before);
}

//! A rejected cube publishes the cube error binding, so cube readers never
//! sample a 2D view.
NOLINT_TEST_F(TextureResidencyFailureTest, RejectedCube_PublishesCubeError)
{
  // Arrange
  const ResourceKey key = Loader().MintSyntheticTextureKey();
  const auto payload
    = MakeTightPackedTextureCube1x1Rgba8Payload(oxygen::Format::kBC1UNorm);
  Loader().PreloadCookedTexture(key, std::span(payload.data(), payload.size()));
  (void)Use(key);

  // Act: process the queued upload attempt.
  BeginFrame();

  // Assert
  ASSERT_TRUE(HasFailed(key));
  const auto index = Use(key);
  EXPECT_NE(index, ErrorIndex());
  const auto* const texture = LastSrvViewTextureForIndex(Gfx(), index.get());
  ASSERT_NE(texture, nullptr);
  EXPECT_EQ(
    texture->GetDescriptor().texture_type, oxygen::TextureType::kTextureCube);
  EXPECT_EQ(GetTextureDebugName(texture), "TextureResidency.ErrorCube");
}

//! A texture that cannot be sent shows the error texture, as one that cannot
//! be loaded.
NOLINT_TEST_F(
  TextureResidencyUploadFailureTest, UploadSubmissionFailure_ShowsTheError)
{
  // Arrange
  const auto before = AllocatedSrvCount();
  const ResourceKey key = Loader().MintSyntheticTextureKey();
  const auto payload = MakeCookedTexture1x1Rgba8Payload();
  Loader().PreloadCookedTexture(key, std::span(payload.data(), payload.size()));
  Uploader().OnFrameStart(oxygen::vortex::internal::RendererTagFactory::Get(),
    oxygen::frame::Slot { 1 });
  const auto loading = Use(key);
  Gfx().SetFailMap(true);

  // Act: the staging map is configured to fail.
  BeginFrame();

  // Assert
  EXPECT_EQ(loading, Use(ResourceKey::kPlaceholder));
  EXPECT_EQ(Use(key), Use(ResourceKey::kError));
  EXPECT_TRUE(HasFailed(key));
  EXPECT_EQ(AllocatedSrvCount(), before);
}

//! It stays failed, so that it is not loaded again in each frame.
NOLINT_TEST_F(
  TextureResidencyFailureTest, FailedTextureStaysFailedWhileItIsHeld)
{
  const auto key = Loader().MintSyntheticTextureKey();
  const auto texture = Residency().Hold(key);
  EXPECT_EQ(texture->texture, nullptr);
  BeginFrame();
  EXPECT_TRUE(HasFailed(key));
  EXPECT_EQ(texture->texture, nullptr);
  const auto payload = MakeCookedTexture1x1Rgba8Payload();
  Loader().PreloadCookedTexture(key, std::span(payload));
  (void)Use(key);
  BeginFrame();
  EXPECT_TRUE(HasFailed(key));
}

//! Who asks for it after all have let go gets another try.
NOLINT_TEST_F(TextureResidencyFailureTest, ReleasedFailureIsTriedAgain)
{
  const auto key = Loader().MintSyntheticTextureKey();
  (void)Use(key);
  BeginFrame();
  ASSERT_EQ(Use(key), ErrorIndex());
  const auto payload = MakeCookedTexture1x1Rgba8Payload();
  Loader().PreloadCookedTexture(key, std::span(payload));

  Release(key);
  BeginFrame();
  Uploader().OnFrameStart(oxygen::vortex::internal::RendererTagFactory::Get(),
    oxygen::frame::Slot { 1 });
  EXPECT_NE(Use(key), ErrorIndex());
  BeginFrame();
  Uploader().OnFrameStart(oxygen::vortex::internal::RendererTagFactory::Get(),
    oxygen::frame::Slot { 2 });
  BeginFrame();
  EXPECT_TRUE(IsReady(key));
}

} // namespace
