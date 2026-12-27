//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <Jolt/Jolt.h> // IWYU pragma: keep (must always be first)

#include <cstdint>
#include <vector>

#include <Jolt/Math/Float3.h>
#include <Jolt/Physics/SoftBody/SoftBodySharedSettings.h>

#include <Oxygen/Physics/CollisionLayers.h>
#include <Oxygen/Physics/Handles.h>
#include <Oxygen/Physics/PhysicsError.h>
#include <Oxygen/Physics/SoftBody/SoftBodyDesc.h>
#include <Oxygen/Physics/World/WorldDesc.h>
#include <Oxygen/Physics/test/Jolt/JoltSettings.h>
#include <Oxygen/Physics/test/Jolt/Jolt_test_fixture.h>
#include <Oxygen/Physics/test/TestBlobBuilders.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::physics::test::jolt {
namespace {

  //! Each test asks one world for a soft body that it must refuse.
  class JoltSoftBodyCollisionContractTest : public JoltTestFixture {
  protected:
    auto SetUp() -> void override
    {
      JoltTestFixture::SetUp();
      AssertBackendAvailabilityContract();
      if (HasFatalFailure()) {
        return;
      }
      const auto world = System().Worlds().CreateWorld(world::WorldDesc {});
      ASSERT_HAS_VALUE(world);
      world_id_ = world.value();
    }

    auto ExpectRefusal(
      const softbody::SoftBodyDesc& desc, const PhysicsError expected) -> void
    {
      const auto created
        = System().SoftBodies().CreateSoftBody(world_id_, desc);
      ASSERT_TRUE(created.has_error());
      EXPECT_EQ(created.error(), expected);
    }

  private:
    WorldId world_id_ { kInvalidWorldId };
  };

  //! A square sheet, which has no inside.
  [[nodiscard]] auto MakeSheetSettingsBlob(
    const softbody::SoftBodyMaterialParams& params) -> std::vector<std::uint8_t>
  {
    using Settings = JPH::SoftBodySharedSettings;

    const auto settings = MakeSettings<Settings>();
    settings->mVertices = {
      Settings::Vertex { JPH::Float3 { -0.5F, -0.5F, 0.0F } },
      Settings::Vertex { JPH::Float3 { 0.5F, -0.5F, 0.0F } },
      Settings::Vertex { JPH::Float3 { 0.5F, 0.5F, 0.0F } },
      Settings::Vertex { JPH::Float3 { -0.5F, 0.5F, 0.0F } },
    };
    settings->mFaces = { { 0U, 1U, 2U }, { 0U, 2U, 3U } };

    const auto attributes = Settings::VertexAttributes { params.edge_compliance,
      params.shear_compliance, params.bend_compliance };
    settings->CreateConstraints(&attributes, 1U);
    settings->Optimize();
    return SaveSettings(*settings);
  }

} // namespace

NOLINT_TEST_F(JoltSoftBodyCollisionContractTest,
  CreateSoftBodyRejectsNonBitAddressableLayer)
{
  const auto blob = MakeSoftBodySettingsBlob();

  ExpectRefusal(
    {
      .settings_blob = blob,
      .collision_layer = CollisionLayer { 32U },
      .collision_mask = kCollisionMaskAll,
    },
    PhysicsError::kInvalidCollisionMask);
}

NOLINT_TEST_F(JoltSoftBodyCollisionContractTest,
  CreateSoftBodyRejectsVolumeComplianceBelowStabilityFloor)
{
  const auto blob = MakeSoftBodySettingsBlob({ .volume_compliance = 0.0F });
  ASSERT_FALSE(blob.empty());

  ExpectRefusal({ .settings_blob = blob }, PhysicsError::kInvalidArgument);
}

NOLINT_TEST_F(JoltSoftBodyCollisionContractTest,
  CreateSoftBodyRejectsPressureWithZeroRestVolumeSurface)
{
  constexpr auto kParams = softbody::SoftBodyMaterialParams {
    .edge_compliance = 1.0e-4F,
    .shear_compliance = 1.0e-4F,
    .bend_compliance = 1.0e-3F,
    .pressure_coefficient = 1.0F,
  };
  const auto blob = MakeSheetSettingsBlob(kParams);
  ASSERT_FALSE(blob.empty());

  ExpectRefusal({ .material_params = kParams, .settings_blob = blob },
    PhysicsError::kInvalidArgument);
}

} // namespace oxygen::physics::test::jolt
