//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#ifdef OXGN_PHYS_BACKEND_JOLT
#  include <Jolt/Jolt.h> // IWYU pragma: keep (must always be first)
#endif

#include <cstddef>
#include <cstdint>
#include <vector>

#ifdef OXGN_PHYS_BACKEND_JOLT
#  include <cmath>
#  include <initializer_list>
#  include <limits>
#  include <numbers>
#  include <ranges>
#  include <utility>

#  include <Jolt/Core/Core.h>
#  include <Jolt/Core/Memory.h>
#  include <Jolt/Core/Reference.h>
#  include <Jolt/Math/Float3.h>
#  include <Jolt/Physics/SoftBody/SoftBodySharedSettings.h>
#  include <Jolt/Physics/Vehicle/TrackedVehicleController.h>
#  include <Jolt/Physics/Vehicle/VehicleConstraint.h>
#  include <Jolt/Physics/Vehicle/VehicleController.h>
#  include <Jolt/Physics/Vehicle/VehicleDifferential.h>
#  include <Jolt/Physics/Vehicle/VehicleTrack.h>
#  include <Jolt/Physics/Vehicle/WheeledVehicleController.h>

#  include <Oxygen/Core/Constants.h>
#  include <Oxygen/Physics/Jolt/Converters.h>
#  include <Oxygen/Physics/test/Jolt/JoltSettings.h>
#endif

#include <Oxygen/Physics/SoftBody/SoftBodyDesc.h>
#include <Oxygen/Physics/test/TestBlobBuilders.h>

namespace oxygen::physics::test {

#ifdef OXGN_PHYS_BACKEND_JOLT

namespace {

  using SoftBodySettings = JPH::SoftBodySharedSettings;

  //! A vehicle that stands and drives along the axes of the engine.
  template <typename WheelSettings>
  auto MakeVehicle(const std::size_t wheel_count,
    const JPH::Ref<JPH::VehicleControllerSettings>& controller)
    -> std::vector<std::uint8_t>
  {
    auto vehicle = JPH::VehicleConstraintSettings {};
    vehicle.mUp = physics::jolt::ToJoltVec3(space::move::Up);
    vehicle.mForward = physics::jolt::ToJoltVec3(space::move::Forward);
    vehicle.mController = controller;
    for ([[maybe_unused]] const auto wheel :
      std::views::iota(std::size_t { 0U }, wheel_count)) {
      vehicle.mWheels.emplace_back(new WheelSettings {});
    }
    return jolt::SaveSettings(vehicle);
  }

} // namespace

auto MakeSoftBodySettingsBlob(const SoftCube& cube) -> std::vector<std::uint8_t>
{
  constexpr auto kSide = 0.25F;
  JPH::RegisterDefaultAllocator();
  const auto settings = SoftBodySettings::sCreateCube(
    cube.points_per_side, kSide / static_cast<float>(cube.points_per_side));

  const auto stiff_edges = SoftBodySettings::VertexAttributes { 0.0F, 0.0F,
    std::numeric_limits<float>::max() };
  settings->CreateConstraints(&stiff_edges, 1U);
  for (auto& volume : settings->mVolumeConstraints) {
    volume.mCompliance = cube.volume_compliance;
  }
  settings->CalculateVolumeConstraintVolumes();
  settings->Optimize();
  return jolt::SaveSettings(*settings);
}

auto MakeSoftBallSettingsBlob(const softbody::SoftBodyMaterialParams& params)
  -> std::vector<std::uint8_t>
{
  using std::views::cartesian_product;
  using std::views::iota;

  constexpr auto kPi = std::numbers::pi_v<float>;
  constexpr auto kRadius = 0.5F;
  constexpr auto kRings = 10U;
  constexpr auto kSegments = 20U;
  // The last point of a ring is at the place of the first one.
  constexpr auto kPointsPerRing = kSegments + 1U;

  const auto settings = jolt::MakeSettings<SoftBodySettings>();
  for (const auto [ring, segment] :
    cartesian_product(iota(0U, kRings + 1U), iota(0U, kPointsPerRing))) {
    const auto from_pole
      = kPi * static_cast<float>(ring) / static_cast<float>(kRings);
    const auto around = 2.0F * kPi * static_cast<float>(segment)
      / static_cast<float>(kSegments);
    settings->mVertices.emplace_back(
      JPH::Float3 { kRadius * std::sin(from_pole) * std::cos(around),
        kRadius * std::sin(from_pole) * std::sin(around),
        kRadius * std::cos(from_pole) });
  }
  for (const auto [ring, segment] :
    cartesian_product(iota(0U, kRings), iota(0U, kSegments))) {
    const auto upper = (ring * kPointsPerRing) + segment;
    const auto lower = upper + kPointsPerRing;
    // All points of the first and of the last ring are at a pole, so there a
    // cell is one triangle and not two.
    if (ring > 0U) {
      settings->mFaces.emplace_back(upper, lower, upper + 1U);
    }
    if (ring + 1U < kRings) {
      settings->mFaces.emplace_back(upper + 1U, lower, lower + 1U);
    }
  }

  const auto attributes
    = SoftBodySettings::VertexAttributes { params.edge_compliance,
        params.shear_compliance, params.bend_compliance };
  settings->CreateConstraints(&attributes, 1U);
  settings->Optimize();
  return jolt::SaveSettings(*settings);
}

auto MakeVehicleConstraintSettingsBlob(const std::size_t wheel_count)
  -> std::vector<std::uint8_t>
{
  const auto controller
    = jolt::MakeSettings<JPH::WheeledVehicleControllerSettings>();
  if (wheel_count >= 2U) {
    auto& differential = controller->mDifferentials.emplace_back();
    differential.mLeftWheel = 0;
    differential.mRightWheel = 1;
  }
  return MakeVehicle<JPH::WheelSettingsWV>(wheel_count, controller.GetPtr());
}

auto MakeTrackedVehicleConstraintSettingsBlob(const std::size_t wheel_count)
  -> std::vector<std::uint8_t>
{
  const auto controller
    = jolt::MakeSettings<JPH::TrackedVehicleControllerSettings>();
  for (const auto side : { JPH::ETrackSide::Left, JPH::ETrackSide::Right }) {
    const auto first = std::to_underlying(side);
    auto& track = controller->mTracks[first];
    track.mDrivenWheel = first;
    for (const auto wheel :
      std::views::iota(first, static_cast<JPH::uint>(wheel_count))
        | std::views::stride(2)) {
      track.mWheels.push_back(wheel);
    }
  }
  return MakeVehicle<JPH::WheelSettingsTV>(wheel_count, controller.GetPtr());
}

#else

auto MakeSoftBodySettingsBlob(const SoftCube& /*cube*/)
  -> std::vector<std::uint8_t>
{
  return { 0x1U };
}

auto MakeSoftBallSettingsBlob(
  const softbody::SoftBodyMaterialParams& /*params*/)
  -> std::vector<std::uint8_t>
{
  return { 0x1U };
}

auto MakeVehicleConstraintSettingsBlob(const std::size_t /*wheel_count*/)
  -> std::vector<std::uint8_t>
{
  return { 0x1U };
}

auto MakeTrackedVehicleConstraintSettingsBlob(const std::size_t /*wheel_count*/)
  -> std::vector<std::uint8_t>
{
  return { 0x1U };
}

#endif

} // namespace oxygen::physics::test
