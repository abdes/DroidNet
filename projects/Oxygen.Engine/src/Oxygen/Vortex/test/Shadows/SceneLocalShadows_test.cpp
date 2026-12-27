//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <span>
#include <stdexcept>
#include <tuple>
#include <utility>
#include <vector>

#include <glm/ext/matrix_transform.hpp>
#include <glm/ext/scalar_constants.hpp>
#include <glm/geometric.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Config/RendererConfig.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/ByteUnits.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/ResolvedView.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Core/Types/ViewHelpers.h>
#include <Oxygen/Graphics/Common/AllocationBudget.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Graphics/Common/Queues.h>
#include <Oxygen/Graphics/Common/Types/QueueRole.h>
#include <Oxygen/Scene/Light/LightCommon.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/PreparedSceneFrame.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/RendererCapability.h>
#include <Oxygen/Vortex/RendererTag.h>
#include <Oxygen/Vortex/ScenePrep/ShapeRows.h>
#include <Oxygen/Vortex/Shadows/Internal/ConventionalShadowTargetAllocator.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowMaps.h>
#include <Oxygen/Vortex/Shadows/Internal/SceneLocalShadows.h>
#include <Oxygen/Vortex/Shadows/Internal/SharedShadowMap.h>
#include <Oxygen/Vortex/Shadows/Passes/ShadowSidesPass.h>
#include <Oxygen/Vortex/Shadows/Types/FrameShadowInputs.h>
#include <Oxygen/Vortex/Shadows/Types/Generated.ShadowContracts.h>
#include <Oxygen/Vortex/Shadows/Types/LocalShadowSettings.h>
#include <Oxygen/Vortex/Types/DrawRun.h>
#include <Oxygen/Vortex/Types/LightFlags.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/Types/LocalLight.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>
#include <Oxygen/Vortex/Upload/UploadCoordinator.h>
#include <Oxygen/Vortex/Upload/UploadPolicy.h>
#include <Oxygen/Vortex/Upload/UploaderTag.h>
#include <Oxygen/Vortex/test/Fakes/GpuRows.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>
#include <Oxygen/Vortex/test/Fakes/StagingProvider.h>
#include <Oxygen/Vortex/test/Fixtures/CasterScene.h>
#include <Oxygen/Vortex/test/Fixtures/TestLights.h>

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

namespace oxygen::vortex::shadows::internal::testing {
namespace {

  using vortex::testing::CasterScene;
  using vortex::testing::FakeGraphics;
  using vortex::testing::FakeStagingProvider;
  using vortex::testing::GpuRows;
  using vortex::testing::TestLights;

  constexpr auto kPane = ViewId { 1U };
  constexpr auto kOtherPane = ViewId { 2U };
  constexpr auto kSlotCount = frame::kFramesInFlight.get();

  auto MakeLight(const glm::vec3 position, const float range = 5.0F)
    -> LocalLight
  {
    return {
      .source_node = {},
      .position = position,
      .range = range,
      .luminous_flux_lm = 100.0F,
      .flags = kLocalLightFlagCastsShadows,
      .shadow_resolution_hint = scene::ShadowResolutionHint::kLow,
    };
  }

  //! Looks down on the lights from this height, and sees all of them.
  auto LookFrom(const float height) -> ResolvedView
  {
    constexpr auto kExtent = 256.0F;
    auto params = ResolvedView::Params {};
    params.view_config.viewport = { .width = kExtent, .height = kExtent };
    params.view_config.reverse_z = true;
    params.near_plane = 0.1F;
    params.far_plane = 1000.0F;
    params.proj_matrix = MakeReversedZPerspectiveProjectionRH_ZO(
      glm::pi<float>() / 1.5F, 1.0F, params.near_plane, params.far_plane);
    params.view_matrix
      = glm::translate(glm::mat4 { 1.0F }, glm::vec3 { 0.0F, 0.0F, -height });
    params.camera_position = glm::vec3 { 0.0F, 0.0F, height };
    return ResolvedView { params };
  }

  //! Two panes look at a harbour with lights and crates.
  class SceneLocalShadowsTest : public ::testing::Test {
  protected:
    auto SetUp() -> void override
    {
      gfx_ = std::make_shared<FakeGraphics>();
      gfx_->CreateCommandQueues(graphics::SingleQueueStrategy {});
      auto config = RendererConfig {};
      config.upload_queue_key
        = gfx_->QueueKeyFor(graphics::QueueRole::kGraphics).get();
      renderer_ = std::make_unique<Renderer>(std::weak_ptr<Graphics> { gfx_ },
        std::move(config), RendererCapabilityFamily::kScenePreparation);
      const auto gfx = observer_ptr<Graphics> { gfx_.get() };
      uploader_ = std::make_unique<upload::UploadCoordinator>(
        gfx, upload::DefaultUploadPolicy());
      constexpr auto kAlignment = 256U;
      staging_ = std::make_shared<FakeStagingProvider>(
        upload::internal::UploaderTagFactory::Get(),
        uploader_->CreateRingBufferStaging(
          frame::SlotCount { kSlotCount }, kAlignment));
      row_write_pass_ = std::make_unique<RowWritePass>(gfx, *staging_, nullptr);
      allocator_
        = std::make_unique<ConventionalShadowTargetAllocator>(*renderer_);
      sides_pass_ = std::make_unique<ShadowSidesPass>(*renderer_);
      shadows_ = std::make_unique<SceneLocalShadows>(gfx, harbour_.Get());
      runs_ = { { .list = ShaderVisibleIndex { 1U }, .count = 1U } };
      frame_data_.opaque_runs = runs_;
      for (auto& view : views_) {
        view.prepared_scene = observer_ptr { &frame_data_ };
        view.resolved_view = observer_ptr { &camera_ };
        view.draw_frame_slot = ShaderVisibleIndex { 41U };
      }
      views_.front().view_id = kPane;
      views_.back().view_id = kOtherPane;
    }

    auto TearDown() -> void override
    {
      shadows_.reset();
      sides_pass_.reset();
      allocator_.reset();
      row_write_pass_.reset();
      staging_.reset();
      uploader_.reset();
      renderer_->OnShutdown();
      renderer_.reset();
      gfx_->Flush();
      gfx_->GetDeferredReclaimer().OnRendererShutdown();
    }

    auto StartFrame() -> void
    {
      ++number_;
      const auto tag = vortex::internal::RendererTagFactory::Get();
      const auto sequence = frame::SequenceNumber { number_ };
      const auto slot = frame::Slot { number_ % kSlotCount };
      gfx_->PollCompletedUses();
      gfx_->GetDeferredReclaimer().OnBeginFrame(slot);
      uploader_->OnFrameStart(tag, sequence, slot);
      staging_->NotifyFrameStart(tag, sequence, slot);
      allocator_->OnFrameStart(sequence, slot);
      sides_pass_->OnFrameStart(sequence, slot);
      sides_left_ = settings_.refined_sides_per_frame;
      drawn_sides_ = {};
    }

    //! Prepares both panes, or only the first `count`.
    auto Prepare(const std::size_t count = 2U) -> void
    {
      shadows_->Prepare(
        harbour_.MakeInputs(lights_, std::span { views_ }.first(count)),
        frame::SequenceNumber { number_ }, settings_, sides_left_);
      harbour_.SkipFrame();
    }

    //! \return How many maps were drawn.
    auto Draw(const PreparedViewShadowInput& view) -> std::uint32_t
    {
      staging_->ForgetUploads();
      const auto drawn = shadows_->Draw(view,
        {
          .allocator = observer_ptr { allocator_.get() },
          .sides_pass = observer_ptr { sides_pass_.get() },
          .row_write_pass = observer_ptr { row_write_pass_.get() },
          .point_pcf_samples = 1U,
          .has_still_maps = settings_.has_still_maps,
        });
      drawn_sides_.all += drawn.side_count;
      drawn_sides_.copied += drawn.copied_side_count;
      drawn_sides_.still += drawn.still_side_count;
      written_references_ = 0U;
      written_records_ = 0U;
      for (const auto& batch : gpu_.Write(staging_->Uploads())) {
        const auto row_size = batch.row_words * sizeof(std::uint32_t);
        (row_size == sizeof(LightShadowReference) ? written_references_
                                                  : written_records_)
          += batch.row_count;
        rows_uavs_[row_size] = batch.rows_uav;
      }
      return drawn.point_maps + drawn.spot_maps;
    }

    //! \return Whether all of its maps could be drawn.
    auto TryToDraw(const PreparedViewShadowInput& view) -> bool
    {
      try {
        Draw(view);
        return true;
      } catch (const std::runtime_error&) {
        return false;
      }
    }

    //! Draws both panes in the next frame.
    /*!
     \return How many maps were drawn for both.
    */
    auto DrawNextFrame() -> std::uint32_t
    {
      StartFrame();
      Prepare();
      return Draw(views_.front()) + Draw(views_.back());
    }

    [[nodiscard]] auto ShadowOf(const ViewId view,
      const std::size_t light) const -> const ViewLocalShadow&
    {
      return shadows_->FindView(view)->lights.at(light);
    }
    [[nodiscard]] auto ShareMap(const std::size_t light) const -> bool
    {
      return ShadowOf(kPane, light).map == ShadowOf(kOtherPane, light).map;
    }

    //! Sides that were drawn in the last frame, for both panes.
    struct Sides {
      std::uint32_t all { 0U }; //!< Of maps that are read.
      std::uint32_t copied { 0U };
      std::uint32_t still { 0U };

      auto operator==(const Sides&) const -> bool = default;
    };
    auto SidesOfNextFrame() -> Sides
    {
      DrawNextFrame();
      return drawn_sides_;
    }

    std::shared_ptr<FakeGraphics> gfx_;
    std::unique_ptr<Renderer> renderer_;
    std::unique_ptr<upload::UploadCoordinator> uploader_;
    std::shared_ptr<FakeStagingProvider> staging_;
    std::unique_ptr<RowWritePass> row_write_pass_;
    std::unique_ptr<ConventionalShadowTargetAllocator> allocator_;
    std::unique_ptr<ShadowSidesPass> sides_pass_;
    CasterScene harbour_;
    std::unique_ptr<SceneLocalShadows> shadows_;
    TestLights lights_;
    ResolvedView camera_ = LookFrom(10.0F);
    std::vector<DrawRun> runs_;
    PreparedSceneFrame frame_data_;
    std::array<PreparedViewShadowInput, 2U> views_;
    GpuRows gpu_;
    std::uint32_t number_ { 0U };
    LocalShadowSettings settings_;
    std::uint32_t sides_left_ { 0U };
    Sides drawn_sides_;
    std::uint32_t written_references_ { 0U };
    std::uint32_t written_records_ { 0U };
    //! Where the last rows of this size were written.
    std::map<std::size_t, ShaderVisibleIndex> rows_uavs_;
  };

  //=== Which maps are drawn again
  //===------------------------------------------//

  constexpr auto kBeside = glm::vec4 { 1.0F, 0.0F, 0.0F, 0.5F };
  constexpr auto kAway = glm::vec4 { 50.0F, 0.0F, 0.0F, 0.5F };

  NOLINT_TEST_F(
    SceneLocalShadowsTest, MapIsDrawnOnceForBothViewsWhenACasterIsNear)
  {
    lights_.local_lights = { MakeLight({ 0.0F, 0.0F, 0.0F }) };
    const auto crate = harbour_.Add(kAway);
    EXPECT_EQ(DrawNextFrame(), 1U);
    EXPECT_TRUE(ShareMap(0U));
    EXPECT_EQ(DrawNextFrame(), 0U) << "nothing changed";

    harbour_.MoveTo(crate, kAway + glm::vec4 { 5.0F, 0.0F, 0.0F, 0.0F });
    EXPECT_EQ(DrawNextFrame(), 0U) << "it is out of reach";
    harbour_.MoveTo(crate, kBeside);
    EXPECT_EQ(DrawNextFrame(), 1U) << "it came";
    harbour_.Repaint(crate);
    EXPECT_EQ(DrawNextFrame(), 1U) << "it looks different";
    harbour_.MoveTo(crate, kAway);
    EXPECT_EQ(DrawNextFrame(), 1U) << "it left";
    EXPECT_EQ(DrawNextFrame(), 0U);

    harbour_.MoveTo(crate, kBeside);
    EXPECT_EQ(DrawNextFrame(), 1U);
    harbour_.Remove(crate);
    EXPECT_EQ(DrawNextFrame(), 1U) << "it is gone";
    EXPECT_EQ(DrawNextFrame(), 0U);
    EXPECT_TRUE(ShareMap(0U));
  }

  //! A torch that flickers keeps its map.
  NOLINT_TEST_F(
    SceneLocalShadowsTest, OnlyWhatShapesTheShadowOfALightHasItDrawn)
  {
    auto spot = MakeLight({ 3.0F, 0.0F, 0.0F });
    spot.kind = LocalLightKind::kSpot;
    lights_.local_lights = { MakeLight({ 0.0F, 0.0F, 0.0F }), spot };
    EXPECT_EQ(DrawNextFrame(), 2U);

    const auto after = [&](auto edit) -> std::uint32_t {
      std::ranges::for_each(lights_.local_lights, edit);
      return DrawNextFrame();
    };
    EXPECT_EQ(after([](LocalLight& light) -> void {
      light.luminous_flux_lm *= 2.0F;
      light.color = { 1.0F, 0.5F, 0.0F };
    }),
      0U);
    EXPECT_EQ(written_records_, 0U);
    EXPECT_EQ(
      after([](LocalLight& light) -> void { light.shadow_normal_bias = 0.1F; }),
      0U);
    // The bias of a spot light is drawn into its map.
    EXPECT_EQ(
      after([](LocalLight& light) -> void { light.shadow_bias = 0.5F; }), 1U);
    EXPECT_EQ(after([](LocalLight& light) -> void { light.range = 4.0F; }), 2U);
    EXPECT_EQ(
      after([](LocalLight& light) -> void { light.position.z = 1.0F; }), 2U);
    EXPECT_EQ(after([](LocalLight& light) -> void {
      light.outer_cone_half_angle_radians = 0.3F;
    }),
      1U);
  }

  NOLINT_TEST_F(SceneLocalShadowsTest, LightThatIsOffLosesItsMapAndGetsANewOne)
  {
    lights_.local_lights = { MakeLight({ 0.0F, 0.0F, 0.0F }) };
    EXPECT_EQ(DrawNextFrame(), 1U);
    lights_.local_lights.front().flags = 0U;
    EXPECT_EQ(DrawNextFrame(), 0U);
    EXPECT_EQ(shadows_->MapUseCount(), 0U);
    EXPECT_EQ(ShadowOf(kPane, 0U).coverage, kShadowCoverageNoRequest);
    lights_.local_lights.front().flags = kLocalLightFlagCastsShadows;
    EXPECT_EQ(DrawNextFrame(), 1U);
  }

  //! The changes of a frame that nobody read are gone, so all maps could be
  //! outdated.
  NOLINT_TEST_F(SceneLocalShadowsTest, MissedChangesHaveAllMapsDrawnOnce)
  {
    lights_.local_lights
      = { MakeLight({ 0.0F, 0.0F, 0.0F }), MakeLight({ 0.0F, 8.0F, 0.0F }) };
    const auto crate = harbour_.Add(kBeside);
    EXPECT_EQ(DrawNextFrame(), 2U);
    harbour_.SkipFrame();
    EXPECT_EQ(DrawNextFrame(), 0U) << "nothing was missed";
    harbour_.MoveTo(crate, kAway);
    harbour_.SkipFrame();
    EXPECT_EQ(DrawNextFrame(), 2U);
    EXPECT_EQ(DrawNextFrame(), 0U);
  }

  //! The crate leaves while the maps cannot be drawn, and is not forgotten.
  NOLINT_TEST_F(SceneLocalShadowsTest, MapThatCouldNotBeDrawnIsStillOutdated)
  {
    lights_.local_lights = { MakeLight({ 0.0F, 0.0F, 0.0F }) };
    const auto crate = harbour_.Add(kBeside);
    EXPECT_EQ(DrawNextFrame(), 1U);
    harbour_.MoveTo(crate, kAway);
    gfx_->SetFailSubmission(true);
    EXPECT_THROW(DrawNextFrame(), std::runtime_error);
    gfx_->SetFailSubmission(false);
    EXPECT_EQ(DrawNextFrame(), 1U);
    EXPECT_EQ(DrawNextFrame(), 0U);
  }

  //! What happened meanwhile is seen when the view is drawn again.
  NOLINT_TEST_F(
    SceneLocalShadowsTest, ViewThatIsNotDrawnDoesNotHoldBackTheOther)
  {
    lights_.local_lights = { MakeLight({ 0.0F, 0.0F, 0.0F }) };
    const auto crate = harbour_.Add(kBeside);
    EXPECT_EQ(DrawNextFrame(), 1U);
    harbour_.Repaint(crate);
    StartFrame();
    Prepare(1U);
    EXPECT_EQ(Draw(views_.front()), 1U);
    EXPECT_EQ(DrawNextFrame(), 0U);
    EXPECT_TRUE(ShareMap(0U));
  }

  //=== Which sides are drawn, and how
  //===--------------------------------------//

  constexpr auto kAllSides = kCubeLocalShadowFaceCount;
  // Each is on one side of a light in the middle.
  constexpr auto kLeft = glm::vec4 { -3.0F, 0.0F, 0.0F, 0.5F };
  constexpr auto kRight = glm::vec4 { 3.0F, 0.0F, 0.0F, 0.5F };
  constexpr auto kFurtherRight = glm::vec4 { 3.5F, 0.0F, 0.0F, 0.5F };

  NOLINT_TEST_F(SceneLocalShadowsTest, NoSideIsDrawnWhenOnlyTheCameraMoves)
  {
    lights_.local_lights = { MakeLight({ 0.0F, 0.0F, 0.0F }) };
    const auto crate = harbour_.Add(kLeft);
    DrawNextFrame();
    harbour_.MoveTo(crate, kRight);
    DrawNextFrame();
    for (const auto height : { 10.1F, 10.2F, 9.9F }) {
      camera_ = LookFrom(height);
      EXPECT_EQ(SidesOfNextFrame(), Sides {});
    }
  }

  //! Only the sides that the crate leaves and comes to, and only the crate.
  NOLINT_TEST_F(SceneLocalShadowsTest, OnlySidesThatACrateTouchesAreDrawn)
  {
    lights_.local_lights = { MakeLight({ 0.0F, 0.0F, 0.0F }) };
    const auto crate = harbour_.Add(kRight);
    EXPECT_EQ(SidesOfNextFrame(), (Sides { .all = kAllSides }));

    harbour_.MoveTo(crate, kFurtherRight);
    EXPECT_EQ(
      SidesOfNextFrame(), (Sides { .all = 1U, .copied = 1U, .still = 1U }));
    harbour_.MoveTo(crate, kRight);
    EXPECT_EQ(SidesOfNextFrame(), (Sides { .all = 1U, .copied = 1U }))
      << "what stands still is there already";
    harbour_.MoveTo(crate, kLeft);
    EXPECT_EQ(
      SidesOfNextFrame(), (Sides { .all = 2U, .copied = 2U, .still = 1U }));
    EXPECT_EQ(SidesOfNextFrame(), Sides {});
  }

  //! It opens, rests, and closes again.
  NOLINT_TEST_F(SceneLocalShadowsTest, DoorHasTheStillMapDrawnOnce)
  {
    lights_.local_lights = { MakeLight({ 0.0F, 0.0F, 0.0F }) };
    const auto door = harbour_.Add(kRight);
    DrawNextFrame();
    harbour_.MoveTo(door, kFurtherRight);
    EXPECT_EQ(SidesOfNextFrame().still, 1U);
    for (auto i = 0U; i < 3U; ++i) {
      EXPECT_EQ(SidesOfNextFrame(), Sides {});
    }
    harbour_.MoveTo(door, kRight);
    EXPECT_EQ(SidesOfNextFrame(), (Sides { .all = 1U, .copied = 1U }));
  }

  //! What never moved is part of the still map, so this side of it is outdated.
  NOLINT_TEST_F(SceneLocalShadowsTest, StillCasterThatComesOutdatesTheStillMap)
  {
    lights_.local_lights = { MakeLight({ 0.0F, 0.0F, 0.0F }) };
    const auto crate = harbour_.Add(kRight);
    DrawNextFrame();
    harbour_.MoveTo(crate, kFurtherRight);
    DrawNextFrame();

    harbour_.Add(kRight);
    EXPECT_EQ(SidesOfNextFrame(), (Sides { .all = 1U }));
    harbour_.MoveTo(crate, kRight);
    EXPECT_EQ(
      SidesOfNextFrame(), (Sides { .all = 1U, .copied = 1U, .still = 1U }));
    harbour_.MoveTo(crate, kFurtherRight);
    EXPECT_EQ(SidesOfNextFrame(), (Sides { .all = 1U, .copied = 1U }));
  }

  //! All of its sides are others, so there is nothing to copy.
  NOLINT_TEST_F(SceneLocalShadowsTest, LightThatSwingsIsDrawnWithoutCopies)
  {
    lights_.local_lights = { MakeLight({ 0.0F, 0.0F, 0.0F }) };
    const auto crate = harbour_.Add(kRight);
    DrawNextFrame();
    harbour_.MoveTo(crate, kFurtherRight);
    DrawNextFrame();
    for (auto i = 1U; i < 4U; ++i) {
      lights_.local_lights.front().position.y = 0.1F * static_cast<float>(i);
      harbour_.MoveTo(crate, i % 2U == 0U ? kRight : kFurtherRight);
      EXPECT_EQ(SidesOfNextFrame(), (Sides { .all = kAllSides }));
    }
    harbour_.MoveTo(crate, kRight);
    EXPECT_EQ(
      SidesOfNextFrame(), (Sides { .all = 1U, .copied = 1U, .still = 1U }))
      << "it hangs still again";
  }

  NOLINT_TEST_F(SceneLocalShadowsTest, JobThatIsLostIsDoneWithTheNextOne)
  {
    lights_.local_lights = { MakeLight({ 0.0F, 0.0F, 0.0F }) };
    const auto crate = harbour_.Add(kRight);
    DrawNextFrame();
    harbour_.MoveTo(crate, kFurtherRight);
    gfx_->SetFailSubmission(true);
    EXPECT_THROW(DrawNextFrame(), std::runtime_error);
    gfx_->SetFailSubmission(false);
    harbour_.MoveTo(crate, kLeft);
    EXPECT_EQ(
      SidesOfNextFrame(), (Sides { .all = 2U, .copied = 2U, .still = 2U }));
  }

  //! Without still maps, the same sides get all casters.
  NOLINT_TEST_F(SceneLocalShadowsTest, StillMapsGoWhenNobodyWantsThem)
  {
    lights_.local_lights = { MakeLight({ 0.0F, 0.0F, 0.0F }) };
    const auto crate = harbour_.Add(kRight);
    DrawNextFrame();
    harbour_.MoveTo(crate, kFurtherRight);
    DrawNextFrame();
    EXPECT_TRUE(shadows_->DropStillMaps());
    EXPECT_FALSE(shadows_->DropStillMaps());
    settings_.has_still_maps = false;
    harbour_.MoveTo(crate, kRight);
    EXPECT_EQ(SidesOfNextFrame(), (Sides { .all = 1U }));
    settings_.has_still_maps = true;
    harbour_.MoveTo(crate, kFurtherRight);
    EXPECT_EQ(
      SidesOfNextFrame(), (Sides { .all = 1U, .copied = 1U, .still = 1U }));
  }

  //! A shadow that somebody sees is worth more than one that saves time.
  NOLINT_TEST_F(SceneLocalShadowsTest, NoStillMapIsMadeWhenMemoryIsShort)
  {
    lights_.local_lights = { MakeLight({ 0.0F, 0.0F, 0.0F }) };
    const auto crate = harbour_.Add(kRight);
    DrawNextFrame();
    auto& memory = *renderer_->GetLightingAllocationBudget();
    const auto limit = memory.Snapshot().limits.total;
    memory.SetTotalLimit(SizeBytes { 1U });
    harbour_.MoveTo(crate, kFurtherRight);
    EXPECT_EQ(SidesOfNextFrame(), (Sides { .all = 1U }));
    memory.SetTotalLimit(limit);
    harbour_.MoveTo(crate, kRight);
    EXPECT_EQ(
      SidesOfNextFrame(), (Sides { .all = 1U, .copied = 1U, .still = 1U }));
  }

  //=== Which map a view reads
  //===----------------------------------------------//

  //! A shape at another LOD is no shadow at a wrong place.
  NOLINT_TEST_F(SceneLocalShadowsTest, AnotherLodWaitsForItsTurn)
  {
    lights_.local_lights = { MakeLight({ 0.0F, 0.0F, 0.0F }) };
    const auto crate = harbour_.Add(kRight);
    DrawNextFrame();
    const auto map = ShadowOf(kPane, 0U).map;

    settings_.refined_sides_per_frame = 0U;
    harbour_.ShowLod(kPane, crate, 1U);
    harbour_.ShowLod(kOtherPane, crate, 1U);
    EXPECT_EQ(SidesOfNextFrame(), Sides {});
    EXPECT_EQ(ShadowOf(kPane, 0U).map, map);
    harbour_.MoveTo(crate, kFurtherRight);
    EXPECT_EQ(SidesOfNextFrame().all, 1U) << "a wrong place cannot wait";

    settings_.refined_sides_per_frame = kAllSides;
    EXPECT_EQ(SidesOfNextFrame().all, kAllSides);
    EXPECT_TRUE(ShareMap(0U));
    EXPECT_EQ(SidesOfNextFrame(), Sides {});
  }

  //! The map cannot have the crate at both LODs.
  NOLINT_TEST_F(SceneLocalShadowsTest, ViewDoesNotWaitWhereAnotherOneDraws)
  {
    lights_.local_lights = { MakeLight({ 0.0F, 0.0F, 0.0F }) };
    const auto crate = harbour_.Add(kRight);
    DrawNextFrame();
    settings_.refined_sides_per_frame = 0U;
    harbour_.ShowLod(kOtherPane, crate, 1U);
    EXPECT_EQ(SidesOfNextFrame(), Sides {});
    EXPECT_TRUE(ShareMap(0U));

    harbour_.MoveTo(crate, kFurtherRight);
    EXPECT_EQ(SidesOfNextFrame().all, 1U + kAllSides);
    EXPECT_FALSE(ShareMap(0U));
  }

  //! Two lights, and a crate beside the first one.
  NOLINT_TEST_F(SceneLocalShadowsTest, ViewsShareOnlyWhereTheyShowTheSameLods)
  {
    lights_.local_lights
      = { MakeLight({ 0.0F, 0.0F, 0.0F }), MakeLight({ 0.0F, 12.0F, 0.0F }) };
    const auto crate = harbour_.Add(kBeside);
    EXPECT_EQ(DrawNextFrame(), 2U);

    harbour_.ShowLod(kOtherPane, crate, 1U);
    EXPECT_EQ(DrawNextFrame(), 1U);
    EXPECT_FALSE(ShareMap(0U));
    EXPECT_TRUE(ShareMap(1U));
    EXPECT_EQ(DrawNextFrame(), 0U);

    // Now it is beside the other light. Nobody shares that map any more,
    // and both show the first one without a crate.
    harbour_.MoveTo(crate, { 1.0F, 12.0F, 0.0F, 0.5F });
    EXPECT_EQ(DrawNextFrame(), 3U);
    EXPECT_TRUE(ShareMap(0U));
    EXPECT_FALSE(ShareMap(1U));

    harbour_.ShowLod(kPane, crate, 1U);
    EXPECT_EQ(DrawNextFrame(), 0U) << "the other pane has that map";
    EXPECT_TRUE(ShareMap(1U));
  }

  NOLINT_TEST_F(SceneLocalShadowsTest, ViewsWithOtherResolutionsHaveTwoMaps)
  {
    const auto far_camera = LookFrom(17.0F);
    views_.back().resolved_view = observer_ptr { &far_camera };
    lights_.local_lights = { MakeLight({ 0.0F, 0.0F, 0.0F }) };
    const auto crate = harbour_.Add(kBeside);
    EXPECT_EQ(DrawNextFrame(), 2U);
    EXPECT_GT(ShadowOf(kPane, 0U).map->resolution,
      ShadowOf(kOtherPane, 0U).map->resolution);
    harbour_.Repaint(crate);
    EXPECT_EQ(DrawNextFrame(), 2U);
    EXPECT_EQ(DrawNextFrame(), 0U);
  }

  //=== What is sent
  //===--------------------------------------------------------//

  NOLINT_TEST_F(SceneLocalShadowsTest, OnlyWhatChangedOfOneLightIsSent)
  {
    constexpr auto kLights = 50U;
    constexpr auto kInRow = 10U;
    for (auto i = 0U; i < kLights; ++i) {
      const auto row = i / kInRow;
      lights_.local_lights.push_back(MakeLight(
        { static_cast<float>(i % kInRow), static_cast<float>(row), 0.0F }));
    }
    EXPECT_EQ(DrawNextFrame(), kLights);
    EXPECT_EQ(written_references_, kLights);
    EXPECT_EQ(written_records_, kLights);

    gfx_->command_lists_.clear();
    EXPECT_EQ(DrawNextFrame(), 0U);
    EXPECT_EQ(written_references_, 0U);
    EXPECT_EQ(written_records_, 0U);
    EXPECT_TRUE(gfx_->command_lists_.empty());

    // It is drawn again in the same place, so only its record is another one.
    lights_.local_lights.at(20U).position.z = 0.5F;
    EXPECT_EQ(DrawNextFrame(), 1U);
    EXPECT_EQ(written_references_, 0U);
    EXPECT_EQ(written_records_, 1U);

    lights_.local_lights.at(20U).flags = 0U;
    EXPECT_EQ(DrawNextFrame(), 0U);
    EXPECT_EQ(written_references_, 1U);
    EXPECT_EQ(written_records_, 0U);
  }

  NOLINT_TEST_F(SceneLocalShadowsTest, GpuHasTheRecordOfEachLightAtItsIndex)
  {
    auto spot = MakeLight({ 3.0F, 0.0F, 0.0F });
    spot.kind = LocalLightKind::kSpot;
    auto dark = MakeLight({ 6.0F, 0.0F, 0.0F });
    dark.flags = 0U;
    lights_.local_lights = { spot, dark, MakeLight({ 0.0F, 0.0F, 0.0F }) };
    EXPECT_EQ(DrawNextFrame(), 2U);

    const auto reference = [&](const std::size_t light) -> ShadowRecordIndex {
      return gpu_
        .Read<LightShadowReference>(
          rows_uavs_.at(sizeof(LightShadowReference)), light)
        .record_index;
    };
    EXPECT_EQ(reference(0U), ShadowRecordIndex { 0U });
    EXPECT_EQ(reference(1U), kInvalidShadowRecordIndex);
    EXPECT_EQ(reference(2U), ShadowRecordIndex { 2U });
    const auto spot_record = gpu_.Read<ProjectedLocalShadowRecord>(
      rows_uavs_.at(sizeof(ProjectedLocalShadowRecord)), 0U);
    EXPECT_EQ(spot_record.light_index, LocalLightIndex { 0U });
    EXPECT_EQ(spot_record.shadow_origin_ws, spot.position);
    const auto point_record = gpu_.Read<CubeLocalShadowRecord>(
      rows_uavs_.at(sizeof(CubeLocalShadowRecord)), 2U);
    EXPECT_EQ(point_record.light_index, LocalLightIndex { 2U });
    EXPECT_TRUE(point_record.surface_srv.IsValid());
  }

  //=== The life of a scene
  //===-------------------------------------------------//

  //! The player enters a cave, and turns around at once.
  NOLINT_TEST_F(SceneLocalShadowsTest, MapsStayWhileTheirSceneIsNotDrawn)
  {
    lights_.local_lights = { MakeLight({ 0.0F, 0.0F, 0.0F }) };
    const auto crate = harbour_.Add(kBeside);
    EXPECT_EQ(DrawNextFrame(), 1U);
    for (auto i = 0U; i < 5U; ++i) {
      StartFrame();
    }
    EXPECT_EQ(DrawNextFrame(), 0U);

    harbour_.Repaint(crate);
    EXPECT_EQ(DrawNextFrame(), 1U);
    EXPECT_TRUE(shadows_->HasScene());
    harbour_.End();
    EXPECT_FALSE(shadows_->HasScene());
  }

  NOLINT_TEST_F(SceneLocalShadowsTest, OnlyASceneThatIsNotDrawnMakesRoom)
  {
    lights_.local_lights = { MakeLight({ 0.0F, 0.0F, 0.0F }) };
    EXPECT_EQ(DrawNextFrame(), 1U);
    EXPECT_FALSE(shadows_->MakeRoom(frame::SequenceNumber { number_ }));
    StartFrame();
    EXPECT_TRUE(shadows_->MakeRoom(frame::SequenceNumber { number_ }));
    EXPECT_FALSE(shadows_->MakeRoom(frame::SequenceNumber { number_ }));
    EXPECT_EQ(DrawNextFrame(), 1U);
  }

  NOLINT_TEST_F(
    SceneLocalShadowsTest, ViewThatIsNotDrawnWithItsSceneLosesItsMaps)
  {
    lights_.local_lights = { MakeLight({ 0.0F, 0.0F, 0.0F }) };
    EXPECT_EQ(DrawNextFrame(), 1U);
    for (auto i = 0U; i < 2U; ++i) {
      StartFrame();
      Prepare(1U);
      EXPECT_EQ(Draw(views_.front()), 0U);
    }
    EXPECT_EQ(shadows_->FindView(kOtherPane), nullptr);
  }

  //=== Anything
  //===------------------------------------------------------------//

  //! After any edits, each view reads maps that were drawn as things are now.
  class RandomShadowsTest : public SceneLocalShadowsTest {
  protected:
    //! All that a map shows: its light, and the shapes that it reaches, with
    //! how often each was changed, and its LOD.
    struct Content {
      std::tuple<float, float, float, float> light;
      std::set<std::tuple<std::uint32_t, std::uint32_t, std::uint32_t>> shapes;

      auto operator==(const Content&) const -> bool = default;
    };

    [[nodiscard]] auto ContentNow(
      const ViewId view, const std::size_t index) const -> Content
    {
      const auto& light = lights_.local_lights.at(index);
      auto content = Content {
        .light
        = { light.position.x, light.position.y, light.position.z, light.range },
        .shapes = {},
      };
      const auto shapes = harbour_.Shapes();
      for (auto i = 0U; i < shapes.size(); ++i) {
        const auto caster = sceneprep::CasterOf(shapes[i]);
        if (caster
          && glm::distance(glm::vec3 { caster->sphere }, light.position)
            <= caster->sphere.w + light.range) {
          content.shapes.insert(
            { i, edits_.at(i), harbour_.LodOf(view, ShapeIndex { i }) });
        }
      }
      return content;
    }

    //! Draws a pane, and looks at all maps that it reads.
    auto DrawAndCheck(const PreparedViewShadowInput& view) -> void
    {
      Draw(view);
      for (auto i = std::size_t { 0U }; i < lights_.local_lights.size(); ++i) {
        const auto& shadow = ShadowOf(view.view_id, i);
        if (shadow.coverage != kShadowCoverageComplete) {
          continue;
        }
        const auto now = ContentNow(view.view_id, i);
        const auto [drawn, is_new]
          = drawn_.try_emplace(shadow.map->drawn->version, now);
        EXPECT_EQ(drawn->second, now) << "light " << i;
      }
    }

    std::vector<std::uint32_t> edits_; //!< Of each shape.
    //! What was there when a map was drawn.
    std::map<std::weak_ptr<ShadowMapVersion>, Content, std::owner_less<>>
      drawn_;
  };

  NOLINT_TEST_F(RandomShadowsTest, MapsShowThingsAsTheyAreAfterAnyEdits)
  {
    constexpr auto kSeeds = 16U;
    constexpr auto kFrames = 60U;
    constexpr auto kLights = 12U;
    constexpr auto kShapes = 30U;
    constexpr auto kChancesOfFailure = 12U;

    // Nobody waits, so each map shows what its view shows.
    settings_.refined_sides_per_frame = kLights * kAllSides * 2U;
    const auto far_camera = LookFrom(17.0F);
    for (auto seed = 0U; seed < kSeeds; ++seed) {
      SCOPED_TRACE(seed);
      // The same in each run.
      // NOLINTNEXTLINE(bugprone-random-generator-seed)
      auto random = std::mt19937 { seed };
      const auto pick = [&](const std::uint32_t count) -> std::uint32_t {
        return static_cast<std::uint32_t>(random() % count);
      };
      const auto place = [&] -> glm::vec3 {
        const auto along = [&] -> float {
          return (static_cast<float>(pick(400U)) * 0.1F) - 20.0F;
        };
        return { along(), along(), along() * 0.1F };
      };
      shadows_.reset();
      harbour_ = CasterScene {};
      shadows_ = std::make_unique<SceneLocalShadows>(
        observer_ptr<Graphics> { gfx_.get() }, harbour_.Get());
      lights_.local_lights.clear();
      for (auto i = 0U; i < kLights; ++i) {
        lights_.local_lights.push_back(
          MakeLight(place(), 1.0F + static_cast<float>(pick(8U))));
      }
      edits_.assign(kShapes, 0U);
      for (auto i = 0U; i < kShapes; ++i) {
        harbour_.Add(glm::vec4 { place(), 0.5F });
      }

      for (auto frame = 0U; frame < kFrames; ++frame) {
        SCOPED_TRACE(frame);
        for (auto i = pick(6U); i > 0U; --i) {
          const auto shape = ShapeIndex { pick(kShapes) };
          switch (pick(6U)) {
          case 0U:
          case 1U:
            ++edits_.at(shape.get());
            harbour_.MoveTo(shape, glm::vec4 { place(), 0.5F });
            break;
          case 2U:
            ++edits_.at(shape.get());
            harbour_.Repaint(shape);
            break;
          case 3U:
            harbour_.ShowLod(pick(2U) == 0U ? kPane : kOtherPane, shape,
              static_cast<std::uint8_t>(pick(2U)));
            break;
          case 4U:
            lights_.local_lights.at(pick(kLights)).position = place();
            break;
          default:
            lights_.local_lights.at(pick(kLights)).flags
              ^= kLocalLightFlagCastsShadows;
            break;
          }
        }
        // The maps of the other pane get coarser and finer.
        views_.back().resolved_view = observer_ptr {
          pick(4U) == 0U ? &far_camera : &camera_,
        };
        if (pick(10U) == 0U) {
          harbour_.SkipFrame();
        }

        StartFrame();
        // Now and then, only one of them is drawn.
        const auto count = std::size_t { pick(5U) == 0U ? 1U : 2U };
        Prepare(count);
        if (pick(kChancesOfFailure) == 0U) {
          gfx_->SetFailSubmission(true);
          // The next frame has to notice what is not drawn.
          std::ignore = TryToDraw(views_.front());
          gfx_->SetFailSubmission(false);
          continue;
        }
        for (const auto& view : std::span { views_ }.first(count)) {
          DrawAndCheck(view);
        }
        std::erase_if(drawn_,
          [](const auto& entry) -> bool { return entry.first.expired(); });
      }
    }
  }

} // namespace
} // namespace oxygen::vortex::shadows::internal::testing
