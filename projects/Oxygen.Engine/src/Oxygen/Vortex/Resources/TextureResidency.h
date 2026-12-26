//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <memory>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Vortex/Resources/ITextureResidency.h>
#include <Oxygen/Vortex/Resources/ResidencyStats.h>
#include <Oxygen/Vortex/Resources/ResidentTextures.h>
#include <Oxygen/Vortex/Types/TextureRevision.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen {
class Graphics;
} // namespace oxygen

namespace oxygen::vortex::upload {
class StagingProvider;
class UploadCoordinator;
} // namespace oxygen::vortex::upload

namespace oxygen::content {
class IAssetLoader;
} // namespace oxygen::content

namespace oxygen::vortex::resources {

//! Keeps textures on the GPU, once for all views, scenes and services.
/*!
 It is the only one that asks the asset loader for a texture to draw with, and
 the only writer of `ResidentTextures`.

 ### What shaders see

 | State  | Index                                       |
 | ------ | ------------------------------------------- |
 | Coming | White, of the shape of the texture          |
 | Ready  | The texture, under an index of its own      |
 | Failed | The error texture, of the same shape        |
 | Gone   | White                                       |

 A descriptor that recorded GPU work may read is never written again. A texture
 that comes back gets another index, and the old one retires with the frames
 that may read it. White and the error texture belong to the residency: they are
 there from the start, and never leave.

 ### How long a texture stays

 The asset loader decides what stays in memory. It says when it gives a texture
 up, and only then the texture leaves the GPU, as soon as nobody holds it. For
 some textures it will never say so, and they count as given up at once: those
 that it could not load, and those that found no room in its cache. So a texture
 that failed is loaded again when somebody asks for it later.

 The content of a key never changes: a source that is mounted again gives other
 keys. So a texture that is held is never out of date, and it stays also when
 the host clears its mounts.
*/
class TextureResidency final : public ITextureResidency {
public:
  using ProviderT = vortex::upload::StagingProvider;
  using CoordinatorT = vortex::upload::UploadCoordinator;

  struct UploadLimits {
    static constexpr std::size_t kDefaultMaxUploadBytesPerFrame
      = 128ULL * 1024ULL * 1024ULL;
    static constexpr std::size_t kDefaultMaxPendingUploadBytes
      = 128ULL * 1024ULL * 1024ULL;
    static constexpr std::size_t kDefaultDeferredRetryLowWatermarkBytes
      = 64ULL * 1024ULL * 1024ULL;
    static constexpr std::size_t kDefaultMaxDeferredRetriesPerFrame = 4U;

    std::size_t max_completion_visits_per_frame { 128U };
    std::size_t max_upload_visits_per_frame { 128U };
    std::size_t max_eviction_visits_per_frame { 64U };
    std::size_t max_upload_bytes_per_frame { kDefaultMaxUploadBytesPerFrame };
    std::size_t max_pending_upload_bytes { kDefaultMaxPendingUploadBytes };
    std::size_t deferred_retry_low_watermark_bytes {
      kDefaultDeferredRetryLowWatermarkBytes,
    };
    std::size_t max_deferred_retries_per_frame {
      kDefaultMaxDeferredRetriesPerFrame,
    };
  };

  OXGN_VRTX_API TextureResidency(observer_ptr<Graphics> gfx,
    observer_ptr<ProviderT> staging_provider,
    observer_ptr<CoordinatorT> uploader,
    observer_ptr<content::IAssetLoader> texture_loader, UploadLimits limits);

  OXGN_VRTX_API TextureResidency(observer_ptr<Graphics> gfx,
    observer_ptr<ProviderT> staging_provider,
    observer_ptr<CoordinatorT> uploader,
    observer_ptr<content::IAssetLoader> texture_loader);

  OXYGEN_MAKE_NON_COPYABLE(TextureResidency)
  OXYGEN_MAKE_NON_MOVABLE(TextureResidency)

  OXGN_VRTX_API ~TextureResidency() override;

  //! Once in each frame, before anybody uses a texture.
  /*!
   Takes away what is given up and not held, shows what has arrived on the GPU,
   and sends what has come from the loader, up to the limits of a frame.
  */
  OXGN_VRTX_API auto OnFrameStart() -> void;

  OXGN_VRTX_NDAPI auto Hold(const content::ResourceKey& key)
    -> TextureHold override;

  OXGN_VRTX_NDAPI auto Textures() const noexcept -> const ResidentTextures&;

  OXGN_VRTX_NDAPI auto LatestRevision() const noexcept
    -> TextureRevision override;

  //! Each stay of a texture is one that was added.
  OXGN_VRTX_NDAPI auto GetStats() const -> ResidencyStats;

  OXGN_VRTX_NDAPI auto GetPendingUploadCount() const noexcept -> std::size_t;
  OXGN_VRTX_NDAPI auto GetPendingUploadBytes() const noexcept -> std::size_t;
  OXGN_VRTX_NDAPI auto GetDeferredRetryCount() const noexcept -> std::size_t;
  OXGN_VRTX_NDAPI auto GetPendingUploadByteBudget() const noexcept
    -> std::size_t;

private:
  class Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace oxygen::vortex::resources
