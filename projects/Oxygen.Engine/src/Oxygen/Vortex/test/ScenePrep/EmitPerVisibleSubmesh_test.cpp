//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/Resources/GeometryResidency.h>
#include <Oxygen/Vortex/Resources/MaterialResidency.h>
#include <Oxygen/Vortex/Resources/TextureResidency.h>
#include <Oxygen/Vortex/Resources/TransformUploader.h>
#include <Oxygen/Vortex/ScenePrep/Extractors.h>
#include <Oxygen/Vortex/ScenePrep/RenderItemProto.h>
#include <Oxygen/Vortex/ScenePrep/ScenePrepState.h>
#include <Oxygen/Vortex/Upload/InlineTransfersCoordinator.h>
#include <Oxygen/Vortex/Upload/UploadCoordinator.h>
#include <Oxygen/Vortex/Upload/UploaderTag.h>
#include <Oxygen/Vortex/test/Fakes/AssetLoader.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>
#include <Oxygen/Vortex/test/Fixtures/ScenePrepTestFixture.h>
#include <Oxygen/Vortex/test/ScenePrep/ScenePrepHelpers.h>

namespace oxygen::vortex::upload::internal {
auto UploaderTagFactory::Get() noexcept -> UploaderTag
{
  return UploaderTag {};
}
} // namespace oxygen::vortex::upload::internal

using oxygen::observer_ptr;
using oxygen::data::GeometryAsset;
using oxygen::scene::Scene;
using oxygen::vortex::sceneprep::EmitPerVisibleSubmesh;
using oxygen::vortex::sceneprep::MeshResolver;
using oxygen::vortex::sceneprep::RenderItemProto;
using oxygen::vortex::sceneprep::ScenePrepState;
using oxygen::vortex::upload::StagingProvider;

using oxygen::vortex::sceneprep::testing::MakeGeometryWithLods;
using oxygen::vortex::sceneprep::testing::MakeGeometryWithLODSubmeshes;
using oxygen::vortex::sceneprep::testing::ScenePrepTestFixture;

namespace oxygen::content {
class AssetLoader;
}

namespace {

class EmitPerVisibleSubmeshTest : public ScenePrepTestFixture {
protected:
  // Override factory to create resource-backed ScenePrepState while ensuring
  // auxiliary objects outlive the state (gfx_, uploader_, staging_provider_)
  auto CreateScenePrepState() -> std::unique_ptr<ScenePrepState> override
  {
    // Initialize fake graphics and upload coordinator for resource managers
    gfx_ = std::make_shared<oxygen::vortex::testing::FakeGraphics>();
    gfx_->CreateCommandQueues(oxygen::graphics::SingleQueueStrategy());
    uploader_ = std::make_unique<oxygen::vortex::upload::UploadCoordinator>(
      observer_ptr {
        gfx_.get(),
      });
    staging_provider_ = uploader_->CreateRingBufferStaging(
      oxygen::frame::SlotCount {
        1,
      },
      4, 0.5F);

    // Extractors rely on a material residency.
    geometry_loader_
      = std::make_unique<oxygen::vortex::testing::FakeAssetLoader>();
    geometry_ = std::make_unique<oxygen::vortex::resources::GeometryResidency>(
      observer_ptr {
        gfx_.get(),
      },
      observer_ptr {
        uploader_.get(),
      },
      observer_ptr {
        staging_provider_.get(),
      },
      observer_ptr {
        geometry_loader_.get(),
      });
    // We need an InlineTransfersCoordinator instance for the TransformUploader
    // API; the uploader expects an observer_ptr to the inline transfers
    // coordinator.
    inline_transfers_
      = std::make_unique<oxygen::vortex::upload::InlineTransfersCoordinator>(
        observer_ptr {
          gfx_.get(),
        });

    auto transform_uploader
      = std::make_unique<oxygen::vortex::resources::TransformUploader>(
        observer_ptr {
          gfx_.get(),
        },
        observer_ptr {
          staging_provider_.get(),
        },
        observer_ptr {
          inline_transfers_.get(),
        });
    texture_loader_
      = std::make_unique<oxygen::vortex::testing::FakeAssetLoader>();
    textures_ = std::make_unique<oxygen::vortex::resources::TextureResidency>(
      observer_ptr {
        gfx_.get(),
      },
      observer_ptr {
        staging_provider_.get(),
      },
      observer_ptr {
        uploader_.get(),
      },
      observer_ptr {
        texture_loader_.get(),
      });
    row_write_pass_ = std::make_unique<oxygen::vortex::RowWritePass>(
      observer_ptr {
        gfx_.get(),
      },
      *staging_provider_,
      observer_ptr {
        inline_transfers_.get(),
      });
    materials_ = std::make_unique<oxygen::vortex::resources::MaterialResidency>(
      observer_ptr {
        gfx_.get(),
      },
      observer_ptr {
        row_write_pass_.get(),
      },
      observer_ptr {
        textures_.get(),
      },
      observer_ptr {
        texture_loader_.get(),
      });

    return std::make_unique<ScenePrepState>(observer_ptr { geometry_.get() },
      std::move(transform_uploader), observer_ptr { materials_.get() });
  }

  auto TearDown() -> void override
  {
    ScenePrepTestFixture::TearDown();
    materials_.reset();
    geometry_.reset();
    textures_.reset();
    texture_loader_.reset();
  }

  // Keep auxiliary objects as protected members so they outlive the returned
  // ScenePrepState (fixture owns them).
  std::shared_ptr<oxygen::vortex::testing::FakeGraphics> gfx_;
  std::unique_ptr<oxygen::vortex::upload::UploadCoordinator> uploader_;
  std::shared_ptr<StagingProvider> staging_provider_;
  std::unique_ptr<oxygen::vortex::upload::InlineTransfersCoordinator>
    inline_transfers_;
  std::unique_ptr<oxygen::vortex::RowWritePass> row_write_pass_;
  std::unique_ptr<oxygen::vortex::resources::TextureResidency> textures_;
  std::unique_ptr<oxygen::vortex::testing::FakeAssetLoader> texture_loader_;
  std::unique_ptr<oxygen::vortex::testing::FakeAssetLoader> geometry_loader_;
  std::unique_ptr<oxygen::vortex::resources::GeometryResidency> geometry_;
  std::unique_ptr<oxygen::vortex::resources::MaterialResidency> materials_;
};
// Death: dropped item
NOLINT_TEST_F(EmitPerVisibleSubmeshTest, DroppedItem_Death)
{
  EmplaceContextWithView();
  Proto().MarkDropped();
  NOLINT_EXPECT_DEATH(
    EmitPerVisibleSubmesh(Context(), State(), Proto()), "IsDropped");
}

// Death: no resolved mesh
NOLINT_TEST_F(EmitPerVisibleSubmeshTest, NoResolvedMesh_Death)
{
  // Reach the resolved-mesh guard with a valid context and geometry.
  EmplaceContextWithView();
  SetGeometry(MakeGeometryWithLods(1,
    {
      -1,
      -1,
      -1,
    },
    {
      1,
      1,
      1,
    }));
  SeedVisibilityAndTransform();
  ASSERT_NE(Proto().Geometry(), nullptr);
  ASSERT_EQ(Proto().ResolvedMesh(), nullptr);
  NOLINT_EXPECT_DEATH(
    EmitPerVisibleSubmesh(Context(), State(), Proto()), "ResolvedMesh");
}

// Empty visible list -> emits nothing
NOLINT_TEST_F(EmitPerVisibleSubmeshTest, EmptyVisibleList_NoEmission)
{
  // Arrange: resolve mesh but clear visible list
  const auto geom = MakeGeometryWithLods(2,
    {
      -1,
      -1,
      -1,
    },
    {
      1,
      1,
      1,
    });
  SetGeometry(geom);
  SeedVisibilityAndTransform();
  // Ensure a valid view/context is available for MeshResolver
  ConfigurePerspectiveView(glm::vec3(0, 0, 5), glm::vec3(0, 0, 0));
  EmplaceContextWithView();
  MeshResolver(Context(), State(), Proto());
  // Do not run visibility filter; set empty list directly
  Proto().SetVisibleSubmeshes({});

  // Act
  EmitPerVisibleSubmesh(Context(), State(), Proto());

  // Assert
  EXPECT_TRUE(State().CollectedItems().empty());
}

//! An emitted item casts shadows only when its surface does.
NOLINT_TEST_F(EmitPerVisibleSubmeshTest, SurfaceCastsShadowsGatesEachItem)
{
  // Arrange: one LOD with two submeshes, each its own surface
  const auto geom = MakeGeometryWithLODSubmeshes({
    2,
  });
  SetGeometry(geom);
  SeedVisibilityAndTransform();
  ConfigurePerspectiveView(glm::vec3(0, 0, 5), glm::vec3(0, 0, 0));
  EmplaceContextWithView();
  MeshResolver(Context(), State(), Proto());
  const auto lod = Proto().ResolvedMeshIndex();
  const auto surface = geom->MeshAt(lod)->SubMeshes()[1].SurfaceIdentity();
  ASSERT_TRUE(Node().GetRenderable().SetCastsShadowsOverride(surface, false));
  Proto().SetCastShadows(true);
  Proto().SetVisibleSubmeshes(
    { oxygen::data::SubmeshIndex { 0U }, oxygen::data::SubmeshIndex { 1U } });

  // Act
  EmitPerVisibleSubmesh(Context(), State(), Proto());

  // Assert
  const auto& items = State().CollectedItems();
  ASSERT_EQ(items.size(), 2U);
  EXPECT_TRUE(items[0].cast_shadows);
  EXPECT_FALSE(items[1].cast_shadows);
}

NOLINT_TEST_F(EmitPerVisibleSubmeshTest,
  ReverseWindingUsesInheritedWorldTransformAndCancelsTwoReflections)
{
  const auto geometry = MakeGeometryWithLods(1,
    {
      -1,
      -1,
      -1,
    },
    {
      1,
      1,
      1,
    });
  SetGeometry(geometry);
  auto child = scene_->CreateChildNode(Node(), "MirroredChild");
  if (!child.has_value()) {
    FAIL() << "Expected child to have a value";
  }
  child->GetRenderable().SetGeometry(geometry);
  EmplaceContextWithView();

  struct TransformCase {
    glm::vec3 parent_scale;
    glm::vec3 child_scale;
    bool reverse_winding;
  };
  const auto cases = std::vector<TransformCase> {
    {
      .parent_scale = { -2.0F, 1.0F, 1.0F },
      .child_scale = { 1.0F, 1.0F, 1.0F },
      .reverse_winding = true,
    },
    {
      .parent_scale = { -2.0F, 1.0F, 1.0F },
      .child_scale = { -1.0F, 1.0F, 1.0F },
      .reverse_winding = false,
    },
    {
      .parent_scale = { 2.0F, 1.0F, 1.0F },
      .child_scale = { -1.0F, 1.0F, 1.0F },
      .reverse_winding = true,
    },
    {
      .parent_scale = { -2.0F, -1.0F, 1.0F },
      .child_scale = { 1.0F, 1.0F, 1.0F },
      .reverse_winding = false,
    },
  };
  for (const auto& test_case : cases) {
    Node().GetTransform().SetLocalTransform(glm::vec3(0.0F),
      glm::quat(1.0F, 0.0F, 0.0F, 0.0F), test_case.parent_scale);
    child->GetTransform().SetLocalTransform(glm::vec3(0.0F),
      glm::quat(1.0F, 0.0F, 0.0F, 0.0F), test_case.child_scale);
    UpdateScene();
    const auto child_impl = child->GetImpl();
    if (!child_impl.has_value()) {
      FAIL() << "Expected child_impl to have a value";
    }
    auto item = RenderItemProto(child_impl->get());
    oxygen::vortex::sceneprep::ExtractionPreFilter(Context(), State(), item);
    ASSERT_FALSE(item.IsDropped());
    item.ResolveMesh(
      geometry->MeshAt(oxygen::data::LodIndex {}), oxygen::data::LodIndex {});
    item.SetVisibleSubmeshes({ oxygen::data::SubmeshIndex {} });
    const auto before = State().CollectedCount();
    EmitPerVisibleSubmesh(Context(), State(), item);
    ASSERT_EQ(State().CollectedCount(), before + 1U);
    EXPECT_EQ(State().CollectedItems().back().reverse_winding,
      test_case.reverse_winding);
  }
}

} // namespace
