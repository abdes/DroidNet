//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/ShaderReference.h>
#include <Oxygen/Graphics/Common/Queues.h>
#include <Oxygen/Vortex/Passes/Generated.RowWriteContracts.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/RendererTag.h>
#include <Oxygen/Vortex/Resources/MaterialResidency.h>
#include <Oxygen/Vortex/Resources/ResidentTextures.h>
#include <Oxygen/Vortex/ScenePrep/Handles.h>
#include <Oxygen/Vortex/ScenePrep/MaterialRef.h> // IWYU pragma: keep
#include <Oxygen/Vortex/Types/MaterialShadingConstants.h>
#include <Oxygen/Vortex/Types/ProceduralGridMaterialConstants.h>
#include <Oxygen/Vortex/Types/TextureRevision.h>
#include <Oxygen/Vortex/Upload/UploadCoordinator.h>
#include <Oxygen/Vortex/Upload/UploadPolicy.h>
#include <Oxygen/Vortex/Upload/UploaderTag.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>
#include <Oxygen/Vortex/test/Fakes/StagingProvider.h>
#include <Oxygen/Vortex/test/Fixtures/MaterialResidencyTest.h>

namespace oxygen::vortex::upload::internal {
auto UploaderTagFactory::Get() noexcept -> UploaderTag
{
  return UploaderTag {};
}
} // namespace oxygen::vortex::upload::internal

namespace oxygen::vortex::internal {
auto RendererTagFactory::Get() noexcept -> RendererTag
{
  return RendererTag {};
}
} // namespace oxygen::vortex::internal

namespace oxygen::vortex::testing {

namespace {
  constexpr auto kFramesInFlight = 2U;
  constexpr auto kStagingAlignment = 16U;
} // namespace

//=== FakeTextureResidency ==================================================//

auto FakeTextureResidency::Hold(const content::ResourceKey& key)
  -> resources::TextureHold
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

auto FakeTextureResidency::Show(
  const content::ResourceKey& key, resources::ResidentTexture texture) -> void
{
  auto& shown = textures_[key];
  if (shown == nullptr) {
    shown = std::make_shared<resources::ResidentTexture>();
  }
  *shown = std::move(texture);
  latest_revision_ = TextureRevision { latest_revision_.get() + 1U };
}

auto FakeTextureResidency::IsHeld(const content::ResourceKey& key) const -> bool
{
  const auto texture = textures_.find(key);
  return texture != textures_.end() && texture->second.use_count() > 1;
}

//=== MaterialResidencyTest =================================================//

auto MaterialResidencyTest::MakeMaterial(const std::string_view name,
  const Desc& desc, std::vector<content::ResourceKey> textures) -> Material
{
  return std::make_shared<const data::MaterialAsset>(
    data::AssetKey::FromVirtualPath(
      "/Engine/Tests/Vortex/Materials/" + std::string { name } + ".omat"),
    desc, std::vector<data::ShaderReference> {}, std::move(textures));
}

auto MaterialResidencyTest::SetUp() -> void
{
  gfx_ = std::make_shared<FakeGraphics>();
  gfx_->CreateCommandQueues(graphics::SingleQueueStrategy());
  uploader_ = std::make_unique<upload::UploadCoordinator>(
    observer_ptr { gfx_.get() }, upload::DefaultUploadPolicy());
  staging_ = std::make_shared<FakeStagingProvider>(
    upload::internal::UploaderTagFactory::Get(),
    uploader_->CreateRingBufferStaging(
      frame::SlotCount { kFramesInFlight }, kStagingAlignment));
  row_write_pass_ = std::make_unique<RowWritePass>(
    observer_ptr { gfx_.get() }, *staging_, nullptr);
  residency_ = std::make_unique<resources::MaterialResidency>(
    observer_ptr { gfx_.get() }, observer_ptr { row_write_pass_.get() },
    observer_ptr { &textures_ }, observer_ptr { &loader_ }, Limits());
  BeginFrame();
}

auto MaterialResidencyTest::TearDown() -> void
{
  residency_.reset();
  row_write_pass_.reset();
  staging_.reset();
  uploader_.reset();
}

auto MaterialResidencyTest::BeginFrame() -> void
{
  const auto tag = internal::RendererTagFactory::Get();
  const auto sequence = frame::SequenceNumber { frame_ };
  const auto slot = frame::Slot { frame_++ % kFramesInFlight };
  uploader_->OnFrameStart(tag, sequence, slot);
  staging_->NotifyFrameStart(tag, sequence, slot);
  residency_->OnFrameStart(tag, slot);
}

auto MaterialResidencyTest::Ask(const Material& material)
  -> sceneprep::MaterialHandle
{
  const auto key
    = material != nullptr ? material->GetAssetKey() : data::AssetKey {};
  return residency_->GetOrAllocate({
    .source_asset_key = key,
    .resolved_asset_key = key,
    .resolved_asset = material,
  });
}

auto MaterialResidencyTest::Contains(
  const sceneprep::MaterialHandle handle) const -> bool
{
  return residency_->Materials().Contains(handle);
}

auto MaterialResidencyTest::ShadingOf(
  const sceneprep::MaterialHandle handle) const
  -> const MaterialShadingConstants&
{
  if (!Contains(handle)) {
    throw std::out_of_range("the material has left");
  }
  return residency_->Materials().ShadingConstants()[handle.get()];
}

auto MaterialResidencyTest::GridOf(const sceneprep::MaterialHandle handle) const
  -> const ProceduralGridMaterialConstants&
{
  if (!Contains(handle)) {
    throw std::out_of_range("the material has left");
  }
  return residency_->Materials().GridConstants()[handle.get()];
}

auto MaterialResidencyTest::SendAndCount() -> std::optional<std::uint32_t>
{
  gfx_->command_lists_.clear();
  if (!residency_->SendChanges()) {
    return std::nullopt;
  }
  if (gfx_->command_lists_.empty()) {
    return 0U;
  }
  // The pass writes the description of its batches last. There is one for each
  // of the two tables, with the same rows.
  auto batch = RowWriteBatch {};
  const auto bytes = staging_->LastBytes();
  if (bytes.size() < 2U * sizeof(batch)) {
    throw std::logic_error("these are not two batches");
  }
  std::memcpy(&batch, bytes.data(), sizeof(batch));
  return batch.row_count;
}

} // namespace oxygen::vortex::testing
