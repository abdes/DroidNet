//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <memory>
#include <optional>

#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Lighting/Internal/SceneLocalLights.h>
#include <Oxygen/Vortex/Lighting/Types/ForwardLocalLightRecord.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/Types/LocalLight.h>
#include <Oxygen/Vortex/Upload/UploadCoordinator.h>
#include <Oxygen/Vortex/test/Fakes/GpuRows.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>
#include <Oxygen/Vortex/test/Fakes/StagingProvider.h>
#include <Oxygen/Vortex/test/Fixtures/LitScene.h>

namespace oxygen::vortex::testing {

//! A scene of local lights, and what is kept of them from frame to frame.
/*!
 After each frame, it looks whether the CPU and the GPU have the local lights
 that the scene has now, found without anything that was kept.
*/
class SceneLocalLightsTest : public ::testing::Test {
protected:
  using SceneLocalLights = lighting::internal::SceneLocalLights;

  auto SetUp() -> void override;
  auto TearDown() -> void override;

  //! Starts the next frame.
  auto StartFrame() -> void;
  //! Updates the scene, prepares its local lights, and sends them. Checks the
  //! outcome when they could be sent.
  auto Light() -> bool;
  auto LightNextFrame() -> bool
  {
    StartFrame();
    return Light();
  }

  [[nodiscard]] auto Scene() -> LitScene& { return scene_; }
  [[nodiscard]] auto Kept() -> SceneLocalLights& { return *lights_; }
  [[nodiscard]] auto Gfx() const -> FakeGraphics& { return *gfx_; }

  //! Another keeper, for a scene that this fixture does not check.
  [[nodiscard]] auto KeeperOf(const LitScene& scene) const
    -> std::unique_ptr<SceneLocalLights>;
  [[nodiscard]] auto Send(SceneLocalLights& lights) const -> bool
  {
    return lights.SendChanges(*pass_);
  }

  //! None when the local light does not shine.
  [[nodiscard]] auto IndexOf(const scene::SceneNode& light_node) const
    -> std::optional<LocalLightIndex>;
  //! As the CPU and the GPU have it.
  [[nodiscard]] auto LightOf(const scene::SceneNode& light_node) const
    -> const LocalLight&;
  [[nodiscard]] auto RecordOf(const scene::SceneNode& light_node) const
    -> ForwardLocalLightRecord;

  //! Records of lights, and entries of the list, that the last frame wrote.
  [[nodiscard]] auto WrittenRecords() const -> std::uint32_t
  {
    return written_records_;
  }
  [[nodiscard]] auto WrittenEntries() const -> std::uint32_t
  {
    return written_entries_;
  }

private:
  auto CheckLights() -> void;

  std::shared_ptr<FakeGraphics> gfx_;
  std::unique_ptr<upload::UploadCoordinator> uploader_;
  std::shared_ptr<FakeStagingProvider> staging_;
  std::unique_ptr<RowWritePass> pass_;
  LitScene scene_;
  std::unique_ptr<SceneLocalLights> lights_;
  GpuRows gpu_;
  std::uint32_t written_records_ { 0U };
  std::uint32_t written_entries_ { 0U };
  std::uint32_t frame_ { 0U };
};

} // namespace oxygen::vortex::testing
