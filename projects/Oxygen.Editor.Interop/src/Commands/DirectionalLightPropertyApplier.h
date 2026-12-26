//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause.
//===----------------------------------------------------------------------===//

#pragma once
#pragma managed(push, off)

#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>

#include <Commands/IComponentPropertyApplier.h>
#include <Commands/PropertyKeys.h>
#include <Commands/SchemaEnums.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/SceneNode.h>

namespace oxygen::interop::module {

  //! Applies one complete, validated light candidate without clamping or partial writes.
  class DirectionalLightPropertyApplier final : public IComponentPropertyApplier {
  public:
    [[nodiscard]] auto GetComponentId() const noexcept -> ComponentId override
    { return ComponentId::kDirectionalLight; }

    void Apply(scene::SceneNode& node, std::span<const PropertyEntry> entries) override
    {
      const auto current = node.GetLightAs<scene::DirectionalLight>();
      if (!current) throw std::invalid_argument("The node has no light of this type");
      auto light = current->get().GetSettings();
      auto& common = light.common;
      auto& csm = light.cascaded_shadows;
      auto& disk = light.atmosphere_disk_luminance_scale;
      for (const auto& entry : entries) {
        const auto field = static_cast<DirectionalLightField>(entry.field);
        if (!IsInRange(entry)) {
          throw std::invalid_argument(std::to_string(entry.field) + ": Property value is not valid for its field");
        }
        switch (field) {
        case DirectionalLightField::kColorR: common.color_rgb.x = entry.Float(); break;
        case DirectionalLightField::kColorG: common.color_rgb.y = entry.Float(); break;
        case DirectionalLightField::kColorB: common.color_rgb.z = entry.Float(); break;
        case DirectionalLightField::kAffectsWorld: common.affects_world = entry.Bool(); break;
        case DirectionalLightField::kCastsShadows: common.casts_shadows = entry.Bool(); break;
        case DirectionalLightField::kShadowBias: common.shadow.bias = entry.Float(); break;
        case DirectionalLightField::kShadowNormalBias: common.shadow.normal_bias = entry.Float(); break;
        case DirectionalLightField::kContactShadows: common.shadow.contact_shadows = entry.Bool(); break;
        case DirectionalLightField::kShadowResolutionHint: common.shadow.resolution_hint = ValidatedMember(ToShadowResolutionHint(entry.Int32())); break;
        case DirectionalLightField::kExposureCompensation: common.exposure_compensation_ev = entry.Float(); break;
        case DirectionalLightField::kIntensityLux: light.intensity_lux = entry.Float(); break;
        case DirectionalLightField::kAngularSizeRadians: light.angular_size_radians = entry.Float(); break;
        case DirectionalLightField::kCascadeCount: csm.cascade_count = static_cast<std::uint32_t>(entry.Int32()); break;
        case DirectionalLightField::kSplitMode: csm.split_mode = ValidatedMember(ToDirectionalCsmSplitMode(entry.Int32())); break;
        case DirectionalLightField::kMaxShadowDistance: csm.max_shadow_distance = entry.Float(); break;
        case DirectionalLightField::kCascadeDistance0: csm.cascade_distances[0] = entry.Float(); break;
        case DirectionalLightField::kCascadeDistance1: csm.cascade_distances[1] = entry.Float(); break;
        case DirectionalLightField::kCascadeDistance2: csm.cascade_distances[2] = entry.Float(); break;
        case DirectionalLightField::kCascadeDistance3: csm.cascade_distances[3] = entry.Float(); break;
        case DirectionalLightField::kDistributionExponent: csm.distribution_exponent = entry.Float(); break;
        case DirectionalLightField::kTransitionFraction: csm.transition_fraction = entry.Float(); break;
        case DirectionalLightField::kDistanceFadeoutFraction: csm.distance_fadeout_fraction = entry.Float(); break;
        case DirectionalLightField::kAtmosphereLightSlot: light.atmosphere_light_slot = ValidatedMember(ToAtmosphereLightSlot(entry.Int32())); break;
        case DirectionalLightField::kUsePerPixelAtmosphereTransmittance: light.use_per_pixel_atmosphere_transmittance = entry.Bool(); break;
        case DirectionalLightField::kDiskScaleR: disk.x = entry.Float(); break;
        case DirectionalLightField::kDiskScaleG: disk.y = entry.Float(); break;
        case DirectionalLightField::kDiskScaleB: disk.z = entry.Float(); break;
        default:
          throw std::invalid_argument(std::to_string(entry.field) + ": Unknown or removed light property");
        }
      }
      scene::EditError error;
      if (!node.GetLight<scene::DirectionalLight>().Set(light, &error)) throw std::invalid_argument(error.field + ": " + error.message);
    }
  };
} // namespace oxygen::interop::module

#pragma managed(pop)
