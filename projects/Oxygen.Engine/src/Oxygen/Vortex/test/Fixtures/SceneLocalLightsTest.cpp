//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Graphics/Common/Queues.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Lighting/Internal/LightEvaluationRecords.h>
#include <Oxygen/Vortex/Lighting/Internal/SceneLocalLights.h>
#include <Oxygen/Vortex/Lighting/Types/ForwardLocalLightRecord.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/RendererTag.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/Types/LocalLight.h>
#include <Oxygen/Vortex/Upload/UploadCoordinator.h>
#include <Oxygen/Vortex/Upload/UploadPolicy.h>
#include <Oxygen/Vortex/Upload/UploaderTag.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>
#include <Oxygen/Vortex/test/Fakes/StagingProvider.h>
#include <Oxygen/Vortex/test/Fixtures/LitScene.h>
#include <Oxygen/Vortex/test/Fixtures/SceneLocalLightsTest.h>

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
  constexpr auto kSlotCount = 2U;
} // namespace

auto SceneLocalLightsTest::SetUp() -> void
{
  constexpr auto kAlignment = 16U;
  gfx_ = std::make_shared<FakeGraphics>();
  gfx_->CreateCommandQueues(graphics::SingleQueueStrategy());
  const auto gfx = observer_ptr<Graphics> { gfx_.get() };
  uploader_ = std::make_unique<upload::UploadCoordinator>(
    gfx, upload::DefaultUploadPolicy());
  staging_ = std::make_shared<FakeStagingProvider>(
    upload::internal::UploaderTagFactory::Get(),
    uploader_->CreateRingBufferStaging(
      frame::SlotCount { kSlotCount }, kAlignment));
  pass_ = std::make_unique<RowWritePass>(gfx, *staging_, nullptr);
  lights_ = KeeperOf(scene_);
  StartFrame();
}

auto SceneLocalLightsTest::TearDown() -> void
{
  // It retires its buffers, which the graphics has to let go.
  lights_.reset();
  pass_.reset();
  staging_.reset();
  uploader_.reset();
  gfx_->Flush();
  gfx_->GetDeferredReclaimer().OnRendererShutdown();
}

auto SceneLocalLightsTest::KeeperOf(const LitScene& scene) const
  -> std::unique_ptr<SceneLocalLights>
{
  auto lights = std::make_unique<SceneLocalLights>(
    observer_ptr<Graphics> { gfx_.get() }, scene.Get().weak_from_this());
  lights->OnFrameStart(frame::Slot { frame_ % kSlotCount });
  return lights;
}

auto SceneLocalLightsTest::StartFrame() -> void
{
  ++frame_;
  const auto tag = internal::RendererTagFactory::Get();
  const auto sequence = frame::SequenceNumber { frame_ };
  const auto slot = frame::Slot { frame_ % kSlotCount };
  uploader_->OnFrameStart(tag, sequence, slot);
  staging_->NotifyFrameStart(tag, sequence, slot);
  lights_->OnFrameStart(slot);
}

auto SceneLocalLightsTest::Light() -> bool
{
  scene_.Get().Update();
  lights_->Prepare();

  written_records_ = 0U;
  written_entries_ = 0U;
  staging_->ForgetUploads();
  const auto& records = lights_->Rows().OnGpu();
  const auto& active = lights_->Active().OnGpu();
  const auto records_before = records.GetUav();
  const auto active_before = active.GetUav();
  if (!Send(*lights_)) {
    return false;
  }
  gpu_.Move(records_before, records.GetUav());
  gpu_.Move(active_before, active.GetUav());
  for (const auto& batch : gpu_.Write(staging_->Uploads())) {
    if (batch.rows_uav == records.GetUav()) {
      written_records_ += batch.row_count;
    } else {
      written_entries_ += batch.row_count;
    }
  }
  CheckLights();
  return true;
}

auto SceneLocalLightsTest::IndexOf(const scene::SceneNode& light_node) const
  -> std::optional<LocalLightIndex>
{
  const auto lights = lights_->Lights();
  const auto found = std::ranges::find(lights.active, light_node.GetHandle(),
    [&](const LocalLightIndex light) -> scene::NodeHandle {
      return lights.At(light).source_node;
    });
  return found != lights.active.end() ? std::optional { *found } : std::nullopt;
}

auto SceneLocalLightsTest::LightOf(const scene::SceneNode& light_node) const
  -> const LocalLight&
{
  const auto index = IndexOf(light_node);
  if (!index) {
    throw std::out_of_range("the light does not shine");
  }
  return lights_->Lights().At(*index);
}

auto SceneLocalLightsTest::RecordOf(const scene::SceneNode& light_node) const
  -> ForwardLocalLightRecord
{
  const auto index = IndexOf(light_node);
  if (!index) {
    throw std::out_of_range("the light does not shine");
  }
  return gpu_.Read<ForwardLocalLightRecord>(
    lights_->Rows().OnGpu().GetUav(), index->get());
}

//! Each local light that shines is in the list once, with the values of the
//! scene, and the GPU has the same list.
auto SceneLocalLightsTest::CheckLights() -> void
{
  const auto anew = KeeperOf(scene_);
  anew->Prepare();
  const auto expected = anew->Lights();
  const auto kept = lights_->Lights();
  EXPECT_EQ(kept.active.size(), expected.active.size());

  auto seen = std::set<LocalLightIndex> {};
  for (const auto light : kept.active) {
    EXPECT_TRUE(seen.insert(light).second) << "it is in two places";
    const auto& source = kept.At(light);
    const auto same = std::ranges::find(expected.active, source.source_node,
      [&](const LocalLightIndex other) -> scene::NodeHandle {
        return expected.At(other).source_node;
      });
    if (same == expected.active.end()) {
      ADD_FAILURE() << "a light that the scene does not have";
      continue;
    }
    EXPECT_EQ(source, expected.At(*same));
    if (const auto record
      = lighting::internal::ResolveLocalLightRecord(source, light)) {
      const auto on_gpu = gpu_.Read<ForwardLocalLightRecord>(
        lights_->Rows().OnGpu().GetUav(), light.get());
      EXPECT_TRUE(on_gpu == *record)
        << "the GPU has another one at " << light.get();
    }
  }
  if (!kept.active.empty()) {
    EXPECT_THAT(gpu_.ReadFirst<LocalLightIndex>(
                  lights_->Active().OnGpu().GetUav(), kept.active.size()),
      ::testing::ElementsAreArray(kept.active));
  }
}

} // namespace oxygen::vortex::testing
