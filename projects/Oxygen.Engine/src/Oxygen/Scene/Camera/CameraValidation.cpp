//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <optional>
#include <string>
#include <string_view>

#include <Oxygen/Data/Schema/Generated.SceneComponents.h>
#include <Oxygen/Data/Schema/PropertyRange.h>
#include <Oxygen/Scene/Camera/Orthographic.h>
#include <Oxygen/Scene/Camera/Perspective.h>
#include <Oxygen/Scene/EditError.h>

namespace oxygen::scene {
namespace {

  namespace perspective = data::schema::perspective_camera;
  namespace orthographic = data::schema::orthographic_camera;

  auto Reject(const std::string_view field, const std::string_view message)
    -> std::optional<EditError>
  {
    return EditError {
      .field = std::string(field),
      .message = std::string(message),
    };
  }

  //! The ranges of what both kinds of camera have.
  struct CommonRanges {
    data::schema::PropertyRange<float> near_plane;
    data::schema::PropertyRange<float> far_plane;
    data::schema::PropertyRange<float> aperture_f;
    data::schema::PropertyRange<float> shutter_rate;
    data::schema::PropertyRange<float> iso;
  };
  constexpr auto kPerspectiveRanges = CommonRanges {
    .near_plane = perspective::kNearPlaneRange,
    .far_plane = perspective::kFarPlaneRange,
    .aperture_f = perspective::kApertureFRange,
    .shutter_rate = perspective::kShutterRateRange,
    .iso = perspective::kIsoRange,
  };
  constexpr auto kOrthographicRanges = CommonRanges {
    .near_plane = orthographic::kNearPlaneRange,
    .far_plane = orthographic::kFarPlaneRange,
    .aperture_f = orthographic::kApertureFRange,
    .shutter_rate = orthographic::kShutterRateRange,
    .iso = orthographic::kIsoRange,
  };

  template <typename Settings>
  auto ValidateCommon(const Settings& camera, const CommonRanges& ranges)
    -> std::optional<EditError>
  {
    if (!ranges.near_plane.Contains(camera.near_plane)) {
      return Reject("near_plane", "The near plane must be before the camera");
    }
    if (!ranges.far_plane.Contains(camera.far_plane)
      || camera.far_plane <= camera.near_plane) {
      return Reject("far_plane", "The far plane must be beyond the near plane");
    }
    const bool aperture_ok
      = ranges.aperture_f.Contains(camera.exposure.aperture_f);
    const bool shutter_ok
      = ranges.shutter_rate.Contains(camera.exposure.shutter_rate);
    const bool iso_ok = ranges.iso.Contains(camera.exposure.iso);
    if (!aperture_ok || !shutter_ok || !iso_ok) {
      return Reject("exposure", "Aperture, shutter and ISO must be above zero");
    }
    return {};
  }

} // namespace

auto ValidateSettings(const PerspectiveCameraSettings& settings)
  -> std::optional<EditError>
{
  if (!perspective::kFieldOfViewYRadiansRange.Contains(settings.fov_y)) {
    return Reject("fov_y", "The field of view must be from 1 to 179 degrees");
  }
  if (!perspective::kAspectRatioRange.Contains(settings.aspect_ratio)) {
    return Reject("aspect_ratio", "The aspect ratio must be above zero");
  }
  return ValidateCommon(settings, kPerspectiveRanges);
}

auto ValidateSettings(const OrthographicCameraSettings& settings)
  -> std::optional<EditError>
{
  // Halved before subtracting: the half extents of finite bounds are finite.
  const auto half_height = (0.5F * settings.top) - (0.5F * settings.bottom);
  const auto half_width = (0.5F * settings.right) - (0.5F * settings.left);
  if (!orthographic::kOrthographicSizeRange.Contains(half_height)
    || !orthographic::kAspectRatioRange.Contains(half_width / half_height)) {
    return Reject("extents", "The box must have a width and a height");
  }
  return ValidateCommon(settings, kOrthographicRanges);
}

} // namespace oxygen::scene
