//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause.
//===----------------------------------------------------------------------===//

#pragma once
#pragma managed(push, off)

#include <concepts>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>

#include <Commands/IComponentPropertyApplier.h>
#include <Commands/PropertyKeys.h>
#include <Commands/SchemaEnums.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Light/SpotLight.h>
#include <Oxygen/Scene/SceneNode.h>

namespace oxygen::interop::module {

  template <typename T>
  concept LocalLight
    = std::same_as<T, scene::PointLight> || std::same_as<T, scene::SpotLight>;

  //! Applies one complete point/spot candidate; validation rejects it whole.
  template <LocalLight T>
  class LocalLightPropertyApplier final : public IComponentPropertyApplier {
  public:
    [[nodiscard]] auto GetComponentId() const noexcept -> ComponentId override
    {
      return std::same_as<T, scene::SpotLight> ? ComponentId::kSpotLight
                                               : ComponentId::kPointLight;
    }

    void Apply(scene::SceneNode& node,
      std::span<const PropertyEntry> entries) override
    {
      const auto current = node.GetLightAs<T>();
      if (!current) {
        throw std::invalid_argument("The node has no light of this type");
      }
      auto light = current->get().GetSettings();
      for (const auto& entry : entries) {
        if (!ApplyEntry(light, entry)) {
          throw std::invalid_argument(
            std::to_string(entry.field) + ": Invalid light property encoding");
        }
      }
      scene::EditError error;
      if (!node.GetLight<T>().Set(light, &error)) {
        throw std::invalid_argument(error.field + ": " + error.message);
      }
    }

  private:
    static auto ApplyEntry(
      typename T::Settings& light, const PropertyEntry& entry) -> bool
    {
      if (!IsInRange(entry)) {
        return false;
      }
      const auto field = static_cast<LocalLightField>(entry.field);
      auto& common = light.common;
      switch (field) {
      case LocalLightField::kAffectsWorld:
        common.affects_world = entry.Bool();
        return true;
      case LocalLightField::kCastsShadows:
        common.casts_shadows = entry.Bool();
        return true;
      case LocalLightField::kContactShadows:
        common.shadow.contact_shadows = entry.Bool();
        return true;
      case LocalLightField::kShadowResolutionHint:
        common.shadow.resolution_hint
          = ValidatedMember(ToShadowResolutionHint(entry.Int32()));
        return true;
      default:
        break;
      }
      const float value = entry.Float();
      switch (field) {
      case LocalLightField::kColorR:
        common.color_rgb.x = value;
        return true;
      case LocalLightField::kColorG:
        common.color_rgb.y = value;
        return true;
      case LocalLightField::kColorB:
        common.color_rgb.z = value;
        return true;
      case LocalLightField::kShadowBias:
        common.shadow.bias = value;
        return true;
      case LocalLightField::kShadowNormalBias:
        common.shadow.normal_bias = value;
        return true;
      case LocalLightField::kExposureCompensation:
        common.exposure_compensation_ev = value;
        return true;
      case LocalLightField::kLuminousFluxLm:
        light.luminous_flux_lm = value;
        return true;
      case LocalLightField::kRange:
        light.range = value;
        return true;
      case LocalLightField::kSourceRadius:
        light.source_radius = value;
        return true;
      default:
        break;
      }
      // The schema declares the cone fields for SpotLight only, so
      // `IsInRange` already refused them for a point light.
      if constexpr (std::same_as<T, scene::SpotLight>) {
        switch (field) {
        case LocalLightField::kInnerConeAngleRadians:
          light.inner_cone_angle_radians = value;
          return true;
        case LocalLightField::kOuterConeAngleRadians:
          light.outer_cone_angle_radians = value;
          return true;
        default:
          break;
        }
      }
      return false;
    }
  };

} // namespace oxygen::interop::module

#pragma managed(pop)
