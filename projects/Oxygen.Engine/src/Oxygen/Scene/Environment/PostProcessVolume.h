//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Core/Types/PostProcess.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Environment/EnvironmentSystem.h>
#include <Oxygen/Scene/ExposureSettings.h>
#include <Oxygen/Scene/api_export.h>

namespace oxygen::scene::environment {

struct PostProcessVolumeSettings {
  bool enabled = true;
  engine::ToneMapper tone_mapper = engine::ToneMapper::kAcesFitted;
  ExposureSettings exposure;
  float bloom_intensity = 0.0F;
  //! Linear HDR.
  float bloom_threshold = 1.0F;
  float saturation = 1.0F;
  float contrast = 1.0F;
  //! From 0 to 1.
  float vignette_intensity = 0.0F;
  //! Applied after the tone mapping.
  float display_gamma = 2.2F;

  auto operator==(const PostProcessVolumeSettings&) const -> bool = default;
};

OXGN_SCN_NDAPI auto ValidateSettings(const PostProcessVolumeSettings& settings)
  -> std::optional<EditError>;

//! What is done with the picture in the end: exposure, tone mapping, color.
/*!
 The settings of the exposure are checked together, so they are also set
 together. Whether the gain is possible with the camera of a view is not known
 here, and is for the renderer to say.
*/
class PostProcessVolume final
  : public EnvironmentSystem<PostProcessVolume, PostProcessVolumeSettings> {
  OXYGEN_COMPONENT(PostProcessVolume)

public:
  PostProcessVolume() = default;
  explicit PostProcessVolume(const PostProcessVolumeSettings& settings)
    : EnvironmentSystem(settings)
  {
  }

  ~PostProcessVolume() override = default;

  OXYGEN_MAKE_NON_COPYABLE(PostProcessVolume)
  OXYGEN_MAKE_NON_MOVABLE(PostProcessVolume)

  [[nodiscard]] auto GetToneMapper() const noexcept -> engine::ToneMapper
  {
    return GetSettings().tone_mapper;
  }

  [[nodiscard]] auto GetExposureSettings() const noexcept
    -> const ExposureSettings&
  {
    return GetSettings().exposure;
  }

  [[nodiscard]] auto GetBloomIntensity() const noexcept -> float
  {
    return GetSettings().bloom_intensity;
  }

  [[nodiscard]] auto GetBloomThreshold() const noexcept -> float
  {
    return GetSettings().bloom_threshold;
  }

  [[nodiscard]] auto GetSaturation() const noexcept -> float
  {
    return GetSettings().saturation;
  }

  [[nodiscard]] auto GetContrast() const noexcept -> float
  {
    return GetSettings().contrast;
  }

  [[nodiscard]] auto GetVignetteIntensity() const noexcept -> float
  {
    return GetSettings().vignette_intensity;
  }

  [[nodiscard]] auto GetDisplayGamma() const noexcept -> float
  {
    return GetSettings().display_gamma;
  }

  [[nodiscard]] auto GetExposureMode() const noexcept -> engine::ExposureMode
  {
    return GetSettings().exposure.mode;
  }

  [[nodiscard]] auto GetExposureEnabled() const noexcept -> bool
  {
    return GetSettings().exposure.enabled;
  }

  [[nodiscard]] auto GetExposureCompensationEv() const noexcept -> float
  {
    return GetSettings().exposure.compensation_ev;
  }

  [[nodiscard]] auto GetExposureKey() const noexcept -> float
  {
    return GetSettings().exposure.key;
  }

  [[nodiscard]] auto GetManualExposureEv() const noexcept -> float
  {
    return GetSettings().exposure.manual_ev;
  }

  [[nodiscard]] auto GetAutoExposureMinEv() const noexcept -> float
  {
    return GetSettings().exposure.min_ev;
  }

  [[nodiscard]] auto GetAutoExposureMaxEv() const noexcept -> float
  {
    return GetSettings().exposure.max_ev;
  }

  [[nodiscard]] auto GetAutoExposureSpeedUp() const noexcept -> float
  {
    return GetSettings().exposure.speed_up;
  }

  [[nodiscard]] auto GetAutoExposureSpeedDown() const noexcept -> float
  {
    return GetSettings().exposure.speed_down;
  }

  [[nodiscard]] auto GetAutoExposureMeteringMode() const noexcept
    -> engine::MeteringMode
  {
    return GetSettings().exposure.metering_mode;
  }

  [[nodiscard]] auto GetAutoExposureLowPercentile() const noexcept -> float
  {
    return GetSettings().exposure.low_percentile;
  }

  [[nodiscard]] auto GetAutoExposureHighPercentile() const noexcept -> float
  {
    return GetSettings().exposure.high_percentile;
  }

  [[nodiscard]] auto GetAutoExposureMinLogLuminance() const noexcept -> float
  {
    return GetSettings().exposure.min_log_luminance;
  }

  [[nodiscard]] auto GetAutoExposureLogLuminanceRange() const noexcept -> float
  {
    return GetSettings().exposure.log_luminance_range;
  }

  [[nodiscard]] auto GetAutoExposureTargetLuminance() const noexcept -> float
  {
    return GetSettings().exposure.target_luminance;
  }

  [[nodiscard]] auto GetAutoExposureSpotMeterRadius() const noexcept -> float
  {
    return GetSettings().exposure.spot_meter_radius;
  }
};

} // namespace oxygen::scene::environment
