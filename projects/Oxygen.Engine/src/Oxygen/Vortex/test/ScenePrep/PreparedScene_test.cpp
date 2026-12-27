//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <random>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <glm/ext/matrix_transform.hpp>
#include <glm/ext/quaternion_float.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/ResolvedView.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Graphics/Common/Queues.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/RenderablePolicies.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/RendererTag.h>
#include <Oxygen/Vortex/Resources/GeometryResidency.h>
#include <Oxygen/Vortex/Resources/MaterialResidency.h>
#include <Oxygen/Vortex/ScenePrep/PreparedScene.h>
#include <Oxygen/Vortex/ScenePrep/SceneStages.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>
#include <Oxygen/Vortex/Upload/UploadCoordinator.h>
#include <Oxygen/Vortex/Upload/UploadPolicy.h>
#include <Oxygen/Vortex/Upload/UploaderTag.h>
#include <Oxygen/Vortex/test/Fakes/AssetLoader.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>
#include <Oxygen/Vortex/test/Fakes/StagingProvider.h>
#include <Oxygen/Vortex/test/Fakes/TextureResidency.h>
#include <Oxygen/Vortex/test/ScenePrep/ScenePrepHelpers.h>

namespace oxygen::vortex::internal {
auto RendererTagFactory::Get() noexcept -> RendererTag
{
  return RendererTag {};
}
} // namespace oxygen::vortex::internal

namespace oxygen::vortex::upload::internal {
auto UploaderTagFactory::Get() noexcept -> UploaderTag
{
  return UploaderTag {};
}
} // namespace oxygen::vortex::upload::internal

namespace oxygen::vortex::sceneprep::testing {
namespace {

  using ::testing::ElementsAre;
  using ::testing::Field;
  using ::testing::IsEmpty;
  using ::testing::SizeIs;

  constexpr auto kNoTurn = glm::quat { 1.0F, 0.0F, 0.0F, 0.0F };

  //! Does with the rows what the shader does. That the shader does the same is
  //! shown by the GPU test.
  class GpuRows {
  public:
    struct Row {
      glm::mat4 world { 0.0F };
      glm::mat4 last_world { 0.0F };
      bool has_moved { false };
    };

    auto Apply(const std::vector<PlaceWrite>& writes) -> void
    {
      for (const auto& write : writes) {
        if (write.shape.get() >= rows_.size()) {
          rows_.resize(write.shape.get() + 1U);
        }
        auto& row = rows_.at(write.shape.get());
        row.has_moved = write.has_moved != 0U;
        if (write.change == PlaceChange::kKeep) {
          continue;
        }
        if (write.change != PlaceChange::kCorrect) {
          row.last_world
            = write.change == PlaceChange::kReset ? write.world : row.world;
        }
        if (write.change != PlaceChange::kRest) {
          row.world = write.world;
        }
      }
    }

    [[nodiscard]] auto At(const ShapeIndex shape) const -> const Row&
    {
      return rows_.at(shape.get());
    }

  private:
    std::vector<Row> rows_;
  };

  //! A scene with what the renderer keeps of it.
  struct DrawnScene {
    std::shared_ptr<scene::Scene> scene;
    std::unique_ptr<PreparedScene> prepared;
    GpuRows gpu;
  };

  class PreparedSceneTest : public ::testing::Test {
  protected:
    auto SetUp() -> void override
    {
      constexpr auto kAlignment = 16U;
      gfx_ = std::make_shared<vortex::testing::FakeGraphics>();
      gfx_->CreateCommandQueues(graphics::SingleQueueStrategy());
      uploader_ = std::make_unique<upload::UploadCoordinator>(
        observer_ptr { gfx_.get() }, upload::DefaultUploadPolicy());
      staging_ = std::make_shared<vortex::testing::FakeStagingProvider>(
        upload::internal::UploaderTagFactory::Get(),
        uploader_->CreateRingBufferStaging(frame::kFramesInFlight, kAlignment));
      pass_ = std::make_unique<RowWritePass>(
        observer_ptr { gfx_.get() }, *staging_, nullptr);
      meshes_ = std::make_unique<resources::GeometryResidency>(
        observer_ptr { gfx_.get() }, observer_ptr { uploader_.get() },
        observer_ptr { staging_.get() }, observer_ptr { &loader_ });
      materials_ = std::make_unique<resources::MaterialResidency>(
        observer_ptr { gfx_.get() }, observer_ptr { pass_.get() },
        observer_ptr { &textures_ }, observer_ptr { &loader_ });
      geometry_
        = MakeGeometryWithLods(1U, glm::vec3 { -1.0F }, glm::vec3 { 1.0F });
      harbour_ = MakeScene("Harbour");
      BeginFrame({ &harbour_ });
    }

    auto TearDown() -> void override
    {
      harbour_ = {};
      materials_.reset();
      meshes_.reset();
      pass_.reset();
      staging_.reset();
      uploader_.reset();
    }

    [[nodiscard]] auto MakeScene(const std::string& name) const -> DrawnScene
    {
      auto scene = std::make_shared<scene::Scene>(name);
      auto prepared
        = std::make_unique<PreparedScene>(observer_ptr { gfx_.get() }, scene,
          DrawContent {
            .meshes = observer_ptr { meshes_.get() },
            .materials = observer_ptr { materials_.get() },
          });
      return {
        .scene = std::move(scene),
        .prepared = std::move(prepared),
        .gpu = {},
      };
    }

    [[nodiscard]] auto AddCrate(DrawnScene& where, const float x) const
      -> scene::SceneNode
    {
      auto crate = where.scene->CreateNode("Crate");
      crate.GetRenderable().SetGeometry(geometry_);
      Move(crate, x);
      return crate;
    }

    static auto Move(scene::SceneNode& crate, const float x) -> void
    {
      crate.GetTransform().SetLocalPosition({ x, 0.0F, 0.0F });
    }

    [[nodiscard]] static auto CameraAt(const float x) -> ResolvedView
    {
      auto params = ResolvedView::Params {
        .camera_position = glm::vec3 { x, 0.0F, 0.0F },
      };
      params.view_config.viewport = { .width = 1000.0F, .height = 1000.0F };
      return ResolvedView { params };
    }

    auto BeginFrame(const std::vector<DrawnScene*>& scenes) -> void
    {
      ++frame_;
      const auto tag = internal::RendererTagFactory::Get();
      const auto sequence = frame::SequenceNumber { frame_ };
      const auto slot = frame::Slot { static_cast<std::uint32_t>(
        frame_ % frame::kFramesInFlight.get()) };
      uploader_->OnFrameStart(tag, sequence, slot);
      staging_->NotifyFrameStart(tag, sequence, slot);
      for (auto* const scene : scenes) {
        scene->prepared->OnFrameStart(slot);
      }
    }

    //! Updates and prepares the scene, and sends what changed.
    auto Draw(DrawnScene& what) -> bool
    {
      what.scene->Update();
      return DrawWithoutUpdate(what);
    }

    //! Something may have changed since the scene was updated.
    auto DrawWithoutUpdate(DrawnScene& what) -> bool
    {
      what.prepared->Prepare(frame::SequenceNumber { frame_ });
      staging_->ForgetUploads();
      gfx_->command_lists_.clear();
      gfx_->dispatch_log_.dispatches.clear();
      writes_.clear();
      if (!what.prepared->SendChanges(*pass_)) {
        return false;
      }
      if (!staging_->Uploads().empty()) {
        const auto bytes = staging_->Uploads().front();
        // The size of an upload is rounded up, by less than one entry.
        writes_.resize(bytes.size() / sizeof(PlaceWrite));
        std::memcpy(
          writes_.data(), bytes.data(), writes_.size() * sizeof(PlaceWrite));
      }
      what.gpu.Apply(writes_);
      return true;
    }

    auto DrawNextFrame(DrawnScene& what) -> bool
    {
      BeginFrame({ &what });
      return Draw(what);
    }

    //! The row that shaders find for the crate.
    [[nodiscard]] static auto RowOf(
      const DrawnScene& where, const scene::SceneNode& crate) -> GpuRows::Row
    {
      return where.gpu.At(where.prepared->FindShape(crate.GetHandle()));
    }

    [[nodiscard]] static auto MotionOf(
      const DrawnScene& where, const scene::SceneNode& crate) -> float
    {
      const auto row = RowOf(where, crate);
      return row.world[3].x - row.last_world[3].x;
    }

    [[nodiscard]] static auto IsChange(const PlaceChange change)
    {
      return Field(&PlaceWrite::change, change);
    }

    std::shared_ptr<vortex::testing::FakeGraphics> gfx_;
    std::unique_ptr<upload::UploadCoordinator> uploader_;
    std::shared_ptr<vortex::testing::FakeStagingProvider> staging_;
    std::unique_ptr<RowWritePass> pass_;
    vortex::testing::FakeAssetLoader loader_;
    vortex::testing::FakeTextureResidency textures_;
    std::unique_ptr<resources::GeometryResidency> meshes_;
    std::unique_ptr<resources::MaterialResidency> materials_;
    std::shared_ptr<data::GeometryAsset> geometry_;
    std::uint64_t frame_ { 0U };
    DrawnScene harbour_;
    //! What the last `Draw` sent.
    std::vector<PlaceWrite> writes_;
  };

  NOLINT_TEST_F(PreparedSceneTest, SceneThatStandsStillSendsNothing)
  {
    const auto crate = AddCrate(harbour_, 3.0F);
    ASSERT_TRUE(Draw(harbour_));
    ASSERT_THAT(writes_, SizeIs(1U));

    for (auto i = 0; i < 3; ++i) {
      ASSERT_TRUE(DrawNextFrame(harbour_));
      EXPECT_THAT(writes_, IsEmpty());
      EXPECT_THAT(gfx_->command_lists_, IsEmpty());
      EXPECT_THAT(harbour_.prepared->Changed().All(), IsEmpty());
    }
    EXPECT_EQ(RowOf(harbour_, crate).world[3].x, 3.0F);
  }

  //! What moves, grows or gets another policy is seen by the next choice.
  NOLINT_TEST_F(PreparedSceneTest, LodsFollowTheShapeAsItIsNow)
  {
    geometry_
      = MakeGeometryWithLods(2U, glm::vec3 { -1.0F }, glm::vec3 { 1.0F });
    auto crate = AddCrate(harbour_, 0.0F);
    crate.GetRenderable().SetLodPolicyOverride(scene::DistancePolicy {
      .thresholds = { 10.0F },
      .hysteresis_ratio = 0.1F,
    });
    constexpr auto kView = ViewId { 7U };
    const auto shown = [&] -> data::LodIndex {
      harbour_.prepared->PrepareView(kView, true, CameraAt(0.0F));
      return harbour_.prepared->View(kView).lods.At(
        harbour_.prepared->FindShape(crate.GetHandle()));
    };
    ASSERT_TRUE(Draw(harbour_));
    EXPECT_EQ(shown(), data::LodIndex { 0U });

    Move(crate, 100.0F);
    ASSERT_TRUE(DrawNextFrame(harbour_));
    EXPECT_EQ(shown(), data::LodIndex { 1U });

    crate.GetTransform().SetLocalScale(glm::vec3 { 20.0F });
    ASSERT_TRUE(DrawNextFrame(harbour_));
    EXPECT_EQ(shown(), data::LodIndex { 0U });

    crate.GetRenderable().SetLodPolicyOverride(
      scene::FixedPolicy { .index = data::LodIndex { 1U } });
    ASSERT_TRUE(DrawNextFrame(harbour_));
    EXPECT_EQ(shown(), data::LodIndex { 1U });

    crate.GetRenderable().SetGeometry(
      MakeGeometryWithLods(1U, glm::vec3 { -1.0F }, glm::vec3 { 1.0F }));
    ASSERT_TRUE(DrawNextFrame(harbour_));
    EXPECT_EQ(shown(), data::LodIndex { 0U });
  }

  //! Two windows on one scene, one near a crate and one far from it.
  NOLINT_TEST_F(PreparedSceneTest, EachViewHasItsOwnLodsUntilItIsGone)
  {
    geometry_
      = MakeGeometryWithLods(2U, glm::vec3 { -1.0F }, glm::vec3 { 1.0F });
    const auto policy = scene::DistancePolicy {
      .thresholds = { 10.0F },
      .hysteresis_ratio = 0.1F,
    };
    auto crate = AddCrate(harbour_, 0.0F);
    crate.GetRenderable().SetLodPolicyOverride(policy);
    ASSERT_TRUE(Draw(harbour_));
    const auto shape = harbour_.prepared->FindShape(crate.GetHandle());
    const auto radius = harbour_.prepared->Shapes().At(shape).sphere.w;
    const auto look_from
      = [&](const ViewId view, const float radii) -> data::LodIndex {
      harbour_.prepared->PrepareView(view, true, CameraAt(radii * radius));
      return harbour_.prepared->View(view).lods.At(shape);
    };
    constexpr auto kNear = ViewId { 1U };
    constexpr auto kFar = ViewId { 2U };
    EXPECT_EQ(look_from(kNear, 1.0F), data::LodIndex { 0U });
    EXPECT_EQ(look_from(kFar, 50.0F), data::LodIndex { 1U });
    EXPECT_EQ(look_from(kNear, 10.0F), data::LodIndex { 0U });
    EXPECT_EQ(look_from(kFar, 10.0F), data::LodIndex { 1U });

    harbour_.prepared->ForgetView(kFar);
    EXPECT_EQ(look_from(kFar, 10.0F), data::LodIndex { 0U });
  }

  NOLINT_TEST_F(PreparedSceneTest, OnlyWhatMovedIsSentInOneBatch)
  {
    constexpr auto kCrates = 4000U;
    auto crates = std::vector<scene::SceneNode> {};
    for (auto i = 0U; i < kCrates; ++i) {
      crates.push_back(AddCrate(harbour_, static_cast<float>(i)));
    }
    ASSERT_TRUE(Draw(harbour_));
    EXPECT_THAT(writes_, SizeIs(kCrates));

    Move(crates.at(1234U), -7.0F);
    ASSERT_TRUE(DrawNextFrame(harbour_));
    ASSERT_THAT(writes_, SizeIs(1U));
    EXPECT_EQ(writes_.front().shape,
      harbour_.prepared->FindShape(crates.at(1234U).GetHandle()));
    EXPECT_EQ(writes_.front().world[3].x, -7.0F);
    EXPECT_THAT(gfx_->dispatch_log_.dispatches, SizeIs(1U));
    ASSERT_TRUE(DrawNextFrame(harbour_));

    for (auto& crate : crates) {
      Move(crate, -1.0F);
    }
    ASSERT_TRUE(DrawNextFrame(harbour_));
    EXPECT_THAT(writes_, SizeIs(kCrates));
    EXPECT_THAT(gfx_->command_lists_, SizeIs(1U));
    EXPECT_THAT(gfx_->dispatch_log_.dispatches, SizeIs(1U));
  }

  NOLINT_TEST_F(PreparedSceneTest, MotionEndsWhenTheShapeStops)
  {
    auto crate = AddCrate(harbour_, 0.0F);
    ASSERT_TRUE(Draw(harbour_));
    EXPECT_EQ(MotionOf(harbour_, crate), 0.0F);

    Move(crate, 2.0F);
    ASSERT_TRUE(DrawNextFrame(harbour_));
    EXPECT_THAT(writes_, ElementsAre(IsChange(PlaceChange::kMove)));
    EXPECT_EQ(MotionOf(harbour_, crate), 2.0F);

    Move(crate, 5.0F);
    ASSERT_TRUE(DrawNextFrame(harbour_));
    EXPECT_THAT(writes_, ElementsAre(IsChange(PlaceChange::kMove)));
    EXPECT_EQ(MotionOf(harbour_, crate), 3.0F);

    ASSERT_TRUE(DrawNextFrame(harbour_));
    EXPECT_THAT(writes_, ElementsAre(IsChange(PlaceChange::kRest)));
    EXPECT_EQ(MotionOf(harbour_, crate), 0.0F);
    EXPECT_EQ(RowOf(harbour_, crate).world[3].x, 5.0F);

    ASSERT_TRUE(DrawNextFrame(harbour_));
    EXPECT_THAT(writes_, IsEmpty());
  }

  //! A preview shows the scene again in the frame in which its windows did.
  NOLINT_TEST_F(PreparedSceneTest, SceneDrawnTwiceInAFrameHasOneMotion)
  {
    auto crate = AddCrate(harbour_, 0.0F);
    ASSERT_TRUE(Draw(harbour_));

    Move(crate, 2.0F);
    ASSERT_TRUE(DrawNextFrame(harbour_));
    ASSERT_TRUE(Draw(harbour_));
    EXPECT_THAT(writes_, IsEmpty());
    EXPECT_EQ(MotionOf(harbour_, crate), 2.0F);

    Move(crate, 6.0F);
    ASSERT_TRUE(Draw(harbour_));
    EXPECT_THAT(writes_, ElementsAre(IsChange(PlaceChange::kCorrect)));
    EXPECT_EQ(MotionOf(harbour_, crate), 6.0F);

    ASSERT_TRUE(DrawNextFrame(harbour_));
    EXPECT_THAT(writes_, ElementsAre(IsChange(PlaceChange::kRest)));
  }

  NOLINT_TEST_F(PreparedSceneTest, NewShapeHasNoMotionInItsFirstFrame)
  {
    auto crate = AddCrate(harbour_, 0.0F);
    ASSERT_TRUE(Draw(harbour_));
    Move(crate, 4.0F);
    ASSERT_TRUE(Draw(harbour_));
    EXPECT_THAT(writes_, ElementsAre(IsChange(PlaceChange::kReset)));
    EXPECT_EQ(MotionOf(harbour_, crate), 0.0F);

    Move(crate, 5.0F);
    ASSERT_TRUE(DrawNextFrame(harbour_));
    EXPECT_EQ(MotionOf(harbour_, crate), 1.0F);
  }

  NOLINT_TEST_F(PreparedSceneTest, TeleportedShapeHasNoMotion)
  {
    auto crate = AddCrate(harbour_, 0.0F);
    ASSERT_TRUE(Draw(harbour_));

    // Also when it was moving, and when it comes to where it is.
    Move(crate, 1.0F);
    ASSERT_TRUE(DrawNextFrame(harbour_));
    for (const auto x : { 50.0F, 50.0F }) {
      crate.GetTransform().Teleport({ x, 0.0F, 0.0F }, kNoTurn);
      ASSERT_TRUE(DrawNextFrame(harbour_));
      EXPECT_THAT(writes_, ElementsAre(IsChange(PlaceChange::kReset)));
      EXPECT_EQ(RowOf(harbour_, crate).world[3].x, x);
      EXPECT_EQ(MotionOf(harbour_, crate), 0.0F);
    }
    Move(crate, 51.0F);
    ASSERT_TRUE(Draw(harbour_));
    EXPECT_EQ(MotionOf(harbour_, crate), 0.0F);
  }

  NOLINT_TEST_F(PreparedSceneTest, ShapeThatMovedWhileHiddenHasNoMotion)
  {
    auto crate = AddCrate(harbour_, 0.0F);
    ASSERT_TRUE(Draw(harbour_));
    const auto shape = harbour_.prepared->FindShape(crate.GetHandle());

    crate.GetFlags().SetLocalValue(scene::SceneNodeFlags::kVisible, false);
    ASSERT_TRUE(DrawNextFrame(harbour_));
    Move(crate, 3.0F);
    crate.GetFlags().SetLocalValue(scene::SceneNodeFlags::kVisible, true);
    ASSERT_TRUE(DrawNextFrame(harbour_));

    EXPECT_EQ(harbour_.prepared->FindShape(crate.GetHandle()), shape);
    EXPECT_EQ(RowOf(harbour_, crate).world[3].x, 3.0F);
    EXPECT_EQ(MotionOf(harbour_, crate), 0.0F);
  }

  NOLINT_TEST_F(PreparedSceneTest, SceneThatWasNotDrawnComesBackAsItIsNow)
  {
    constexpr auto kLongTime = 500;
    auto moved = AddCrate(harbour_, 0.0F);
    auto stopped = AddCrate(harbour_, 1.0F);
    auto destroyed = AddCrate(harbour_, 2.0F);
    ASSERT_TRUE(Draw(harbour_));
    Move(stopped, 9.0F);
    ASSERT_TRUE(DrawNextFrame(harbour_));

    for (auto i = 0; i < kLongTime; ++i) {
      BeginFrame({ &harbour_ });
      Move(moved, static_cast<float>(i));
      harbour_.scene->Update();
    }
    const auto destroyed_node = destroyed.GetHandle();
    ASSERT_TRUE(harbour_.scene->DestroyNode(destroyed));
    const auto added = AddCrate(harbour_, 7.0F);
    ASSERT_TRUE(Draw(harbour_));

    EXPECT_EQ(
      RowOf(harbour_, moved).world[3].x, static_cast<float>(kLongTime - 1));
    EXPECT_EQ(RowOf(harbour_, stopped).world[3].x, 9.0F);
    EXPECT_EQ(RowOf(harbour_, added).world[3].x, 7.0F);
    for (const auto& crate : { moved, stopped, added }) {
      EXPECT_EQ(MotionOf(harbour_, crate), 0.0F);
    }
    EXPECT_EQ(harbour_.prepared->FindShape(destroyed_node), kInvalidShapeIndex);
  }

  //! Whatever fails: the memory, the recording or the submission. Nothing more
  //! has to change for the next frame to be right.
  NOLINT_TEST_F(PreparedSceneTest, WhatCouldNotBeSentIsSentTheNextTime)
  {
    auto moved = AddCrate(harbour_, 0.0F);
    auto stopping = AddCrate(harbour_, 1.0F);
    ASSERT_TRUE(Draw(harbour_));

    const auto fail_in = std::vector<std::function<void(bool)>> {
      [&](const bool fails) -> void { staging_->SetFails(fails); },
      [&](const bool fails) -> void { gfx_->SetFailRecording(fails); },
      [&](const bool fails) -> void { gfx_->SetFailSubmission(fails); },
    };
    auto x = 10.0F;
    for (const auto& set_failing : fail_in) {
      Move(stopping, ++x);
      ASSERT_TRUE(DrawNextFrame(harbour_));
      const auto before = harbour_.prepared->GetShapeStats();
      Move(moved, ++x);
      const auto added = AddCrate(harbour_, x);

      set_failing(true);
      EXPECT_FALSE(DrawNextFrame(harbour_));
      const auto shape = harbour_.prepared->FindShape(added.GetHandle());
      EXPECT_FALSE(DrawNextFrame(harbour_));
      set_failing(false);
      ASSERT_TRUE(DrawNextFrame(harbour_));

      EXPECT_EQ(harbour_.prepared->FindShape(added.GetHandle()), shape);
      EXPECT_EQ(harbour_.prepared->GetShapeStats().ready, before.ready + 1U);
      EXPECT_EQ(harbour_.prepared->GetShapeStats().added, before.added + 1U);
      EXPECT_EQ(RowOf(harbour_, moved).world[3].x, x);
      EXPECT_EQ(RowOf(harbour_, added).world[3].x, x);
      EXPECT_EQ(RowOf(harbour_, stopping).world[3].x, x - 1.0F);
      for (const auto& crate : { moved, stopping, added }) {
        EXPECT_EQ(MotionOf(harbour_, crate), 0.0F);
      }
      ASSERT_TRUE(DrawNextFrame(harbour_));
      EXPECT_THAT(writes_, IsEmpty());
    }
  }

  //! Something else of the scene failed after it was prepared.
  NOLINT_TEST_F(PreparedSceneTest, SceneThatWasPreparedButNotSentIsSentLater)
  {
    auto crate = AddCrate(harbour_, 0.0F);
    ASSERT_TRUE(Draw(harbour_));

    BeginFrame({ &harbour_ });
    Move(crate, 8.0F);
    harbour_.scene->Update();
    harbour_.prepared->Prepare(frame::SequenceNumber { frame_ });

    ASSERT_TRUE(DrawNextFrame(harbour_));
    EXPECT_EQ(RowOf(harbour_, crate).world[3].x, 8.0F);
    EXPECT_EQ(MotionOf(harbour_, crate), 0.0F);
  }

  //! As from a panel, after the scene was updated and before it is drawn.
  NOLINT_TEST_F(PreparedSceneTest, ShapeAddedAfterTheUpdateWaitsForTheNextFrame)
  {
    auto moving = AddCrate(harbour_, 0.0F);
    auto empty = harbour_.scene->CreateNode("Empty");
    ASSERT_TRUE(Draw(harbour_));

    // Another one that moves has all shapes compared.
    for (const auto x : { 0.0F, 5.0F }) {
      SCOPED_TRACE(x);
      BeginFrame({ &harbour_ });
      Move(moving, x);
      harbour_.scene->Update();
      auto child = harbour_.scene->CreateChildNode(moving, "Child");
      ASSERT_HAS_VALUE(child);
      child->GetRenderable().SetGeometry(geometry_);
      empty.GetRenderable().SetGeometry(geometry_);

      ASSERT_TRUE(DrawWithoutUpdate(harbour_));
      EXPECT_EQ(
        harbour_.prepared->FindShape(child->GetHandle()), kInvalidShapeIndex);

      ASSERT_TRUE(DrawNextFrame(harbour_));
      ASSERT_NE(
        harbour_.prepared->FindShape(child->GetHandle()), kInvalidShapeIndex);
      ASSERT_NE(
        harbour_.prepared->FindShape(empty.GetHandle()), kInvalidShapeIndex);
      EXPECT_EQ(RowOf(harbour_, *child).world[3].x, x);
      EXPECT_EQ(MotionOf(harbour_, *child), 0.0F);
    }
  }

  //! Its row was not sent, and then it moves away and back, so that the update
  //! finds it where it was.
  NOLINT_TEST_F(PreparedSceneTest, UnsentShapeThatMovesAfterTheUpdateIsSent)
  {
    auto crate = AddCrate(harbour_, 1.0F);
    crate.GetFlags().SetLocalValue(scene::SceneNodeFlags::kVisible, false);
    ASSERT_TRUE(Draw(harbour_));
    Move(crate, 2.0F);
    staging_->SetFails(true);
    EXPECT_FALSE(DrawNextFrame(harbour_));
    staging_->SetFails(false);

    BeginFrame({ &harbour_ });
    harbour_.scene->Update();
    Move(crate, 3.0F);
    ASSERT_TRUE(DrawWithoutUpdate(harbour_));
    EXPECT_THAT(writes_, IsEmpty());

    Move(crate, 2.0F);
    ASSERT_TRUE(DrawNextFrame(harbour_));
    EXPECT_EQ(RowOf(harbour_, crate).world[3].x, 2.0F);
  }

  NOLINT_TEST_F(PreparedSceneTest, ScenesDrawnInTurnsAreNotSentAgain)
  {
    auto preview = MakeScene("Preview");
    const auto crate = AddCrate(harbour_, 1.0F);
    const auto crane = AddCrate(preview, 2.0F);
    ASSERT_TRUE(Draw(harbour_));
    ASSERT_TRUE(Draw(preview));

    for (auto i = 0; i < 4; ++i) {
      auto& turn = i % 2 == 0 ? harbour_ : preview;
      BeginFrame({ &harbour_, &preview });
      ASSERT_TRUE(Draw(turn));
      EXPECT_THAT(writes_, IsEmpty());
    }
    EXPECT_EQ(RowOf(harbour_, crate).world[3].x, 1.0F);
    EXPECT_EQ(RowOf(preview, crane).world[3].x, 2.0F);
  }

  NOLINT_TEST_F(PreparedSceneTest, SceneIsNotKeptAlive)
  {
    [[maybe_unused]] const auto crate = AddCrate(harbour_, 0.0F);
    ASSERT_TRUE(Draw(harbour_));
    EXPECT_EQ(harbour_.prepared->GetScene(), harbour_.scene);

    harbour_.scene.reset();
    EXPECT_EQ(harbour_.prepared->GetScene(), nullptr);
  }

  //! A node that takes the place of another one is not mistaken for it.
  NOLINT_TEST_F(PreparedSceneTest, NodeInThePlaceOfAnotherIsANewShape)
  {
    auto crate = AddCrate(harbour_, 1.0F);
    ASSERT_TRUE(Draw(harbour_));
    const auto old_node = crate.GetHandle();
    const auto old_shape = harbour_.prepared->FindShape(old_node);

    ASSERT_TRUE(harbour_.scene->DestroyNode(crate));
    const auto barrel = AddCrate(harbour_, 30.0F);
    ASSERT_TRUE(DrawNextFrame(harbour_));

    EXPECT_EQ(harbour_.prepared->FindShape(old_node), kInvalidShapeIndex);
    // Frames on their way still read the old row.
    EXPECT_NE(harbour_.prepared->FindShape(barrel.GetHandle()), old_shape);
    EXPECT_EQ(RowOf(harbour_, barrel).world[3].x, 30.0F);
    EXPECT_EQ(MotionOf(harbour_, barrel), 0.0F);
    EXPECT_EQ(harbour_.prepared->GetShapeStats().ready, 1U);
  }

  //=== What shadows get to know
  //===--------------------------------------------//

  NOLINT_TEST_F(PreparedSceneTest, ChangedShapesTellWhereTheirShadowsWere)
  {
    auto lifted = AddCrate(harbour_, 1.0F);
    auto destroyed = AddCrate(harbour_, 2.0F);
    ASSERT_TRUE(Draw(harbour_));
    for (const auto& changed : harbour_.prepared->Changed().All()) {
      EXPECT_FALSE(changed.caster_before.has_value());
      EXPECT_TRUE(changed.caster_now.has_value());
    }

    Move(lifted, 11.0F);
    ASSERT_TRUE(harbour_.scene->DestroyNode(destroyed));
    staging_->SetFails(true);
    EXPECT_FALSE(DrawNextFrame(harbour_));
    staging_->SetFails(false);
    ASSERT_TRUE(DrawNextFrame(harbour_));

    // The picture before the failure had them at these places.
    auto before = std::multiset<float> {};
    auto now = std::multiset<float> {};
    for (const auto& changed : harbour_.prepared->Changed().All()) {
      ASSERT_HAS_VALUE(changed.caster_before);
      before.insert(changed.caster_before->sphere.x);
      if (changed.caster_now) {
        now.insert(changed.caster_now->sphere.x);
      }
    }
    EXPECT_TRUE(before.contains(1.0F));
    EXPECT_TRUE(before.contains(2.0F));
    EXPECT_TRUE(now.contains(11.0F));
    EXPECT_FALSE(now.contains(2.0F));

    ASSERT_TRUE(DrawNextFrame(harbour_));
    EXPECT_THAT(harbour_.prepared->Changed().All(), IsEmpty());
  }

  NOLINT_TEST_F(PreparedSceneTest, ShapeWithoutAShadowHasNoCaster)
  {
    using enum scene::SceneNodeFlags;
    auto crate = AddCrate(harbour_, 1.0F);
    ASSERT_TRUE(Draw(harbour_));
    for (const auto flag : { kCastsShadows, kVisible }) {
      for (const auto is_on : { false, true }) {
        ASSERT_TRUE(crate.GetFlags().SetLocalValue(flag, is_on));
        ASSERT_TRUE(DrawNextFrame(harbour_));
        const auto changed = harbour_.prepared->Changed().All();
        ASSERT_EQ(changed.size(), 1U);
        EXPECT_EQ(changed.front().caster_before.has_value(), !is_on);
        EXPECT_EQ(changed.front().caster_now.has_value(), is_on);
      }
    }
  }

  //! Whatever moves its vertices, its shadow is told of it, and has room for
  //! it.
  NOLINT_TEST_F(PreparedSceneTest, DeformedShapeChangesUntilItRests)
  {
    const auto plant = AddCrate(harbour_, 1.0F);
    ASSERT_TRUE(Draw(harbour_));
    const auto size = harbour_.prepared->Shapes()
                        .At(harbour_.prepared->FindShape(plant.GetHandle()))
                        .sphere.w;
    const auto prepare
      = [&](const std::vector<DeformedShape>& deformed) -> auto {
      BeginFrame({ &harbour_ });
      harbour_.scene->Update();
      harbour_.prepared->Prepare(frame::SequenceNumber { frame_ }, deformed);
      EXPECT_TRUE(harbour_.prepared->SendChanges(*pass_));
      return std::ranges::to<std::vector>(harbour_.prepared->Changed().All());
    };
    const auto node = plant.GetHandle();

    const auto bent
      = prepare({ { .node = node, .swing = 0.5F, .moves = true } });
    ASSERT_EQ(bent.size(), 1U);
    ASSERT_HAS_VALUE(bent.front().caster_before);
    ASSERT_HAS_VALUE(bent.front().caster_now);
    EXPECT_FLOAT_EQ(bent.front().caster_before->sphere.w, size);
    EXPECT_FLOAT_EQ(bent.front().caster_now->sphere.w, size + 0.5F);
    EXPECT_FALSE(bent.front().caster_before->has_moved);
    EXPECT_TRUE(bent.front().caster_now->has_moved);

    EXPECT_THAT(
      prepare({ { .node = node, .swing = 0.5F, .moves = true } }), SizeIs(1U));
    EXPECT_THAT(prepare({ { .node = node, .swing = 0.5F } }), IsEmpty())
      << "it holds still";
    const auto rests = prepare({});
    ASSERT_EQ(rests.size(), 1U);
    ASSERT_HAS_VALUE(rests.front().caster_now);
    EXPECT_FLOAT_EQ(rests.front().caster_now->sphere.w, size);
    EXPECT_THAT(prepare({}), IsEmpty());
  }

  //! A door is a still caster until it opens, and never again after that.
  NOLINT_TEST_F(PreparedSceneTest, ShapeHasMovedFromItsFirstMoveOn)
  {
    auto door = AddCrate(harbour_, 1.0F);
    const auto wall = AddCrate(harbour_, 2.0F);
    ASSERT_TRUE(Draw(harbour_));
    ASSERT_TRUE(DrawNextFrame(harbour_));
    EXPECT_FALSE(RowOf(harbour_, door).has_moved);

    Move(door, 1.5F);
    ASSERT_TRUE(DrawNextFrame(harbour_));
    EXPECT_TRUE(RowOf(harbour_, door).has_moved);
    const auto changed = harbour_.prepared->Changed().All();
    ASSERT_EQ(changed.size(), 1U);
    ASSERT_HAS_VALUE(changed.front().caster_before);
    ASSERT_HAS_VALUE(changed.front().caster_now);
    EXPECT_FALSE(changed.front().caster_before->has_moved);
    EXPECT_TRUE(changed.front().caster_now->has_moved);

    for (auto i = 0U; i < 3U; ++i) {
      ASSERT_TRUE(DrawNextFrame(harbour_));
    }
    EXPECT_TRUE(RowOf(harbour_, door).has_moved) << "it rests";
    EXPECT_FALSE(RowOf(harbour_, wall).has_moved);
  }

  //! What it was is not forgotten when it could not be sent.
  NOLINT_TEST_F(PreparedSceneTest, FirstMoveIsNotLostWithAFailedFrame)
  {
    auto door = AddCrate(harbour_, 1.0F);
    ASSERT_TRUE(Draw(harbour_));
    Move(door, 1.5F);
    staging_->SetFails(true);
    EXPECT_FALSE(DrawNextFrame(harbour_));
    staging_->SetFails(false);
    ASSERT_TRUE(DrawNextFrame(harbour_));
    EXPECT_TRUE(RowOf(harbour_, door).has_moved);
    EXPECT_EQ(RowOf(harbour_, door).world[3].x, 1.5F);
  }

  //! After any edits, each shape has its own row with its place, and its last
  //! place is one that it really had.
  NOLINT_TEST_F(PreparedSceneTest, RowsAreRightAfterRandomEdits)
  {
    constexpr auto kSeeds = 16U;
    constexpr auto kFrames = 120U;
    constexpr auto kChancesOfFailure = 10U;

    using Places = std::unordered_map<scene::NodeHandle, glm::mat4>;

    for (auto seed = 0U; seed < kSeeds; ++seed) {
      SCOPED_TRACE(seed);
      // The same in each run.
      // NOLINTNEXTLINE(bugprone-random-generator-seed)
      auto random = std::mt19937 { seed };
      auto yard = MakeScene("Yard");
      auto crates = std::vector<scene::SceneNode> {};
      auto last_frame = Places {};
      auto now = Places {};

      const auto edit = [&]() -> void {
        const auto x = static_cast<float>(random() % 1000U);
        if (crates.empty() || random() % 6U == 0U) {
          crates.push_back(AddCrate(yard, x));
          return;
        }
        auto& crate = crates.at(random() % crates.size());
        switch (random() % 4U) {
        case 0U:
          crate.GetTransform().Teleport({ x, 0.0F, 0.0F }, kNoTurn);
          break;
        case 1U:
          crate.GetFlags().SetLocalValue(
            scene::SceneNodeFlags::kVisible, random() % 2U == 0U);
          break;
        case 2U:
          std::swap(crate, crates.back());
          ASSERT_TRUE(yard.scene->DestroyNode(crates.back()));
          crates.pop_back();
          break;
        default:
          Move(crate, x);
          break;
        }
      };
      const auto check = [&]() -> void {
        now.clear();
        auto shapes = std::set<std::uint32_t> {};
        for (const auto& crate : crates) {
          const auto node = crate.GetHandle();
          const auto shape = yard.prepared->FindShape(node);
          ASSERT_NE(shape, kInvalidShapeIndex);
          shapes.insert(shape.get());
          const auto& row = yard.gpu.At(shape);
          const auto place = crate.GetTransform().GetWorldMatrix();
          ASSERT_HAS_VALUE(place);
          EXPECT_EQ(row.world, *place);
          const auto last = last_frame.find(node);
          EXPECT_TRUE(row.last_world == row.world
            || (last != last_frame.end() && row.last_world == last->second));
          now[node] = *place;
        }
        EXPECT_EQ(shapes.size(), crates.size());
        EXPECT_EQ(yard.prepared->GetShapeStats().ready, crates.size());
      };

      for (auto i = 0U; i < kFrames && !HasFatalFailure(); ++i) {
        BeginFrame({ &yard });
        last_frame = now;
        for (auto drawn = random() % 3U; drawn > 0U; --drawn) {
          for (auto edits = random() % 5U; edits > 0U; --edits) {
            edit();
          }
          const auto fails = random() % kChancesOfFailure == 0U;
          gfx_->SetFailSubmission(fails);
          if (Draw(yard)) {
            check();
          }
        }
      }
      gfx_->SetFailSubmission(false);
    }
  }

} // namespace
} // namespace oxygen::vortex::sceneprep::testing
