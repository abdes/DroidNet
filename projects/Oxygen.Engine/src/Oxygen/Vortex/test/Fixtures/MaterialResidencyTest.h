//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/MaterialTextureSlot.h>
#include <Oxygen/Data/PakFormat_render.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/Resources/MaterialResidency.h>
#include <Oxygen/Vortex/ScenePrep/Handles.h>
#include <Oxygen/Vortex/Types/MaterialShadingConstants.h>
#include <Oxygen/Vortex/Types/ProceduralGridMaterialConstants.h>
#include <Oxygen/Vortex/Upload/UploadCoordinator.h>
#include <Oxygen/Vortex/test/Fakes/AssetLoader.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>
#include <Oxygen/Vortex/test/Fakes/StagingProvider.h>
#include <Oxygen/Vortex/test/Fakes/TextureResidency.h>

namespace oxygen::vortex::testing {

class MaterialResidencyTest : public ::testing::Test {
protected:
  using Desc = data::pak::render::MaterialAssetDesc;
  using Material = std::shared_ptr<const data::MaterialAsset>;

  //! `textures` are those of the first slots.
  [[nodiscard]] static auto MakeMaterial(std::string_view name,
    const Desc& desc = {}, std::vector<content::ResourceKey> textures = {})
    -> Material;

  auto SetUp() -> void override;
  auto TearDown() -> void override;

  [[nodiscard]] virtual auto Limits() const
    -> resources::MaterialResidency::Limits
  {
    return {};
  }

  //! Starts the next frame. The GPU has completed all frames but the last.
  auto BeginFrame() -> void;

  auto Ask(const Material& material) -> sceneprep::MaterialHandle;

  [[nodiscard]] auto Contains(sceneprep::MaterialHandle handle) const -> bool;
  [[nodiscard]] auto ShadingOf(sceneprep::MaterialHandle handle) const
    -> const MaterialShadingConstants&;
  [[nodiscard]] auto GridOf(sceneprep::MaterialHandle handle) const
    -> const ProceduralGridMaterialConstants&;

  //! Sends the materials that changed, and gives how many that were. None when
  //! they could not be sent.
  auto SendAndCount() -> std::optional<std::uint32_t>;

  [[nodiscard]] auto Residency() const -> resources::MaterialResidency&
  {
    return *residency_;
  }
  [[nodiscard]] auto Textures() -> FakeTextureResidency& { return textures_; }
  [[nodiscard]] auto Loader() -> FakeAssetLoader& { return loader_; }
  [[nodiscard]] auto Staging() const -> FakeStagingProvider&
  {
    return *staging_;
  }
  [[nodiscard]] auto Gfx() const -> FakeGraphics& { return *gfx_; }

private:
  std::shared_ptr<FakeGraphics> gfx_;
  std::unique_ptr<upload::UploadCoordinator> uploader_;
  std::shared_ptr<FakeStagingProvider> staging_;
  std::unique_ptr<RowWritePass> row_write_pass_;
  FakeAssetLoader loader_;
  FakeTextureResidency textures_;
  std::unique_ptr<resources::MaterialResidency> residency_;
  std::uint32_t frame_ { 0U };
};

} // namespace oxygen::vortex::testing
