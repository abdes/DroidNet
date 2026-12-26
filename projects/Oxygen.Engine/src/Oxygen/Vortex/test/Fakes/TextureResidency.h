
#pragma once

#include <cstdint>
#include <memory>
#include <unordered_map>
#include <utility>

#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Vortex/Resources/ITextureResidency.h>
#include <Oxygen/Vortex/Resources/ResidentTextures.h>
#include <Oxygen/Vortex/Types/TextureRevision.h>

namespace oxygen::vortex::testing {

//! Textures that are ready at once, unless a test says otherwise.
class FakeTextureResidency final : public resources::ITextureResidency {
public:
  [[nodiscard]] auto Hold(const content::ResourceKey& key)
    -> resources::TextureHold override
  {
    ++hold_count_;
    auto& texture = textures_[key];
    if (texture == nullptr) {
      texture = std::make_shared<resources::ResidentTexture>();
      texture->index = ShaderVisibleIndex { next_index_++ };
      texture->state = resources::ResidentTexture::State::kReady;
    }
    return texture;
  }

  [[nodiscard]] auto LatestRevision() const noexcept -> TextureRevision override
  {
    return latest_revision_;
  }

  //! Has everybody see `texture` as `key`.
  auto Show(const content::ResourceKey& key, resources::ResidentTexture texture)
    -> void
  {
    auto& shown = textures_[key];
    if (shown == nullptr) {
      shown = std::make_shared<resources::ResidentTexture>();
    }
    *shown = std::move(texture);
    latest_revision_ = TextureRevision { latest_revision_.get() + 1U };
  }

  [[nodiscard]] auto IsHeld(const content::ResourceKey& key) const -> bool
  {
    const auto texture = textures_.find(key);
    return texture != textures_.end() && texture->second.use_count() > 1;
  }

  //! How often anybody asked for a texture.
  [[nodiscard]] auto HoldCount() const noexcept -> std::uint32_t
  {
    return hold_count_;
  }

private:
  std::unordered_map<content::ResourceKey,
    std::shared_ptr<resources::ResidentTexture>>
    textures_;
  std::uint32_t next_index_ { 1U };
  std::uint32_t hold_count_ { 0U };
  TextureRevision latest_revision_;
};

} // namespace oxygen::vortex::testing
