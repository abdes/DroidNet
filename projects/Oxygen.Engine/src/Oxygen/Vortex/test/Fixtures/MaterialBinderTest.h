//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <array>
#include <filesystem>
#include <memory>
#include <optional>
#include <unordered_map>

#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Data/BufferResource.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/TextureResource.h>
#include <Oxygen/Graphics/Common/DescriptorAllocationHandle.h>
#include <Oxygen/Graphics/Common/DescriptorAllocator.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Resources/ITextureResidency.h>
#include <Oxygen/Vortex/Resources/MaterialBinder.h>
#include <Oxygen/Vortex/Resources/ResidentTextures.h>
#include <Oxygen/Vortex/test/Fakes/AssetLoader.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>

namespace oxygen::vortex::testing {

class MaterialBinderTest : public ::testing::Test {
protected:
  struct MaterialRecipe {
    content::ResourceKey base_color_key;
    content::ResourceKey normal_key;
    uint32_t raw_base_color_index {};
    uint32_t raw_normal_index {};
    std::array<float, 4> base_color {
      1.0F,
      0.5F,
      0.25F,
      1.0F,
    };
    std::array<data::pak::render::TextureSlotSampling,
      data::kMaterialTextureSlotCount>
      texture_sampling {};
  };
  [[nodiscard]] static auto MakeMaterial(const MaterialRecipe& recipe)
    -> std::shared_ptr<const data::MaterialAsset>;

  auto SetUp() -> void override;
  auto TearDown() -> void override;

  [[nodiscard]] auto GfxPtr() const -> observer_ptr<Graphics>;
  [[nodiscard]] auto Gfx() const -> FakeGraphics& { return *gfx_; }

  [[nodiscard]] auto Uploader() const -> vortex::upload::UploadCoordinator&;
  [[nodiscard]] auto Textures() const -> resources::ITextureResidency&;
  [[nodiscard]] auto MatBinder() const -> resources::MaterialBinder&;
  [[nodiscard]] auto MaterialConstants(sceneprep::MaterialHandle handle) const
    -> const MaterialShadingConstants&;
  [[nodiscard]] auto GridConstants(sceneprep::MaterialHandle handle) const
    -> const ProceduralGridMaterialConstants&;
  void EmitMaterialAssetEviction(
    const data::AssetKey& key, content::EvictionReason reason) const;

  [[nodiscard]] auto AllocatedTextureSrvCount() const -> uint32_t;

  [[nodiscard]] auto TotalHolds() const -> uint32_t;
  [[nodiscard]] auto HoldsOf(const content::ResourceKey& key) const -> uint32_t;

  // Test helpers to control / observe FakeTextureResidency behavior.
  [[nodiscard]] auto GetPlaceholderIndexForKey(
    const content::ResourceKey& key) const -> ShaderVisibleIndex;
  void SetAllocateOnRequest(bool v) const;

  // Test helper: mark a ResourceKey which the FakeTextureResidency will report
  // as error.
  void SetTextureErrorKey(const content::ResourceKey& key) const;

  //! Says that `key` is still on its way, or has failed.
  void SetTextureState(const content::ResourceKey& key,
    resources::ResidentTexture::State state) const;
  void SetTextureType(const content::ResourceKey& key, TextureType type) const;
  [[nodiscard]] auto IsTextureHeld(const content::ResourceKey& key) const
    -> bool;

  //! Test helper: the FakeTextureResidency publishes a new index for `key`.
  void PublishTextureIndex(
    const content::ResourceKey& key, ShaderVisibleIndex index) const;

private:
  class FakeTextureResidency final : public resources::ITextureResidency {
  public:
    FakeTextureResidency() = default;

    void SetDescriptorAllocator(graphics::DescriptorAllocator* a)
    {
      allocator_ = a;
    }

    [[nodiscard]] auto GetDescriptorAllocator() const
      -> graphics::DescriptorAllocator*
    {
      return allocator_;
    }

    void SetErrorKey(content::ResourceKey key) { error_key_ = key; }

    //! Publishes a new index for `key`, as when its texture version changes.
    void PublishIndex(content::ResourceKey key, ShaderVisibleIndex index)
    {
      Place(key).index = index;
      Advance();
    }

    void SetState(
      content::ResourceKey key, resources::ResidentTexture::State state)
    {
      Place(key).state = state;
      Advance();
    }

    void SetType(content::ResourceKey key, TextureType type)
    {
      Place(key).type = type;
      Advance();
    }

    [[nodiscard]] auto IsHeld(const content::ResourceKey& key) const -> bool
    {
      const auto it = textures_.find(key);
      return it != textures_.end() && it->second.use_count() > 1;
    }

    [[nodiscard]] auto LatestRevision() const noexcept
      -> TextureRevision override
    {
      return latest_revision_;
    }
    void SetAllocateOnRequest(bool v) { allocate_on_request_ = v; }

    [[nodiscard]] auto TotalHolds() const -> uint32_t { return total_holds_; }

    [[nodiscard]] auto HoldsOf(const content::ResourceKey& key) const
      -> uint32_t
    {
      const auto it = holds_by_key_.find(key);
      return it == holds_by_key_.end() ? 0U : it->second;
    }

    //! Ready at once, unless a test says otherwise.
    [[nodiscard]] auto Hold(const content::ResourceKey& key)
      -> resources::TextureHold override
    {
      ++total_holds_;
      ++holds_by_key_[key];
      std::ignore = Place(key);
      return textures_.at(key);
    }

    [[nodiscard]] static auto GetErrorTextureIndex() -> ShaderVisibleIndex
    {
      return ShaderVisibleIndex {
        0U,
      };
    }

  private:
    auto Place(const content::ResourceKey& key) -> resources::ResidentTexture&
    {
      const auto it = textures_.find(key);
      if (it != textures_.end()) {
        return *it->second;
      }
      auto texture = std::make_shared<resources::ResidentTexture>();
      texture->state = resources::ResidentTexture::State::kReady;
      if (key.IsError() || error_key_ == key) {
        texture->state = resources::ResidentTexture::State::kFailed;
        texture->index = GetErrorTextureIndex();
      } else if (allocator_ != nullptr && allocate_on_request_) {
        auto handle = allocator_->AllocateBindless(
          oxygen::bindless::generated::kTexturesDomain,
          graphics::ResourceViewType::kTexture_SRV);
        texture->index = allocator_->GetShaderVisibleIndex(handle);
        handles_.emplace(key, std::move(handle));
      } else {
        texture->index = ShaderVisibleIndex { next_++ };
      }
      return *textures_.emplace(key, std::move(texture)).first->second;
    }

    auto Advance() -> void
    {
      latest_revision_ = TextureRevision { latest_revision_.get() + 1U };
    }

    std::unordered_map<content::ResourceKey,
      std::shared_ptr<resources::ResidentTexture>>
      textures_;
    std::unordered_map<content::ResourceKey, graphics::BindlessHandle> handles_;
    std::unordered_map<content::ResourceKey, uint32_t> holds_by_key_;
    uint32_t total_holds_ {
      0U,
    };
    std::uint32_t next_ {
      1U,
    };
    std::optional<content::ResourceKey> error_key_;
    TextureRevision latest_revision_;
    graphics::DescriptorAllocator* allocator_ {
      nullptr,
    };
    // Each texture has a descriptor of its own, unless a test turns it off.
    bool allocate_on_request_ {
      true,
    };
  };

  std::shared_ptr<FakeGraphics> gfx_;
  std::unique_ptr<vortex::upload::UploadCoordinator> uploader_;
  std::shared_ptr<vortex::upload::StagingProvider> staging_provider_;
  std::unique_ptr<FakeTextureResidency> textures_;
  std::unique_ptr<graphics::DescriptorAllocator> texture_descriptor_allocator_;
  std::unique_ptr<FakeAssetLoader> asset_loader_;
  std::unique_ptr<resources::MaterialBinder> material_binder_;
};

} // namespace oxygen::vortex::testing
