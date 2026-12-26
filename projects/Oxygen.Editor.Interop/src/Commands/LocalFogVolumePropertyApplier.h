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

#include <Commands/EditRefusal.h>
#include <Commands/IComponentPropertyApplier.h>
#include <Commands/PropertyKeys.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Environment/LocalFogVolume.h>
#include <Oxygen/Scene/SceneNode.h>

namespace oxygen::interop::module {

  //! Applies one complete local fog volume candidate; an invalid entry rejects
  //! the whole edit and leaves the component unchanged.
  class LocalFogVolumePropertyApplier final : public IComponentPropertyApplier {
  public:
    [[nodiscard]] auto GetComponentId() const noexcept -> ComponentId override
    {
      return ComponentId::kLocalFogVolume;
    }

    void Apply(scene::SceneNode& node,
      std::span<const PropertyEntry> entries) override
    {
      using scene::environment::LocalFogVolume;
      auto impl = node.GetImpl();
      if (!impl || !impl->get().HasComponent<LocalFogVolume>()) {
        throw std::invalid_argument("Node has no local fog volume");
      }
      auto candidate = impl->get().GetComponent<LocalFogVolume>().GetSettings();
      for (const auto& entry : entries) {
        if (!ApplyEntry(candidate, entry)) {
          throw std::invalid_argument(std::to_string(entry.field)
            + ": Invalid local fog volume property encoding");
        }
      }
      scene::EditError error;
      if (!node.GetLocalFog().Set(candidate, &error)) {
        ThrowRefused(error);
      }
    }

  private:
    static auto ApplyEntry(scene::environment::LocalFogVolumeSettings& volume,
      const PropertyEntry& entry) -> bool
    {
      if (!IsInRange(entry)) {
        return false;
      }
      switch (static_cast<LocalFogVolumeField>(entry.field)) {
      case LocalFogVolumeField::kEnabled:
        volume.enabled = entry.Bool();
        return true;
      case LocalFogVolumeField::kSortPriority:
        volume.sort_priority = entry.Int32();
        return true;
      default:
        break;
      }
      const float value = entry.Float();
      auto& albedo = volume.fog_albedo;
      auto& emissive = volume.fog_emissive;
      switch (static_cast<LocalFogVolumeField>(entry.field)) {
      case LocalFogVolumeField::kRadialFogExtinction:
        volume.radial_fog_extinction = value;
        return true;
      case LocalFogVolumeField::kHeightFogExtinction:
        volume.height_fog_extinction = value;
        return true;
      case LocalFogVolumeField::kHeightFogFalloff:
        volume.height_fog_falloff = value;
        return true;
      case LocalFogVolumeField::kHeightFogOffset:
        volume.height_fog_offset = value;
        return true;
      case LocalFogVolumeField::kFogPhaseG:
        volume.fog_phase_g = value;
        return true;
      case LocalFogVolumeField::kFogAlbedoR:
        albedo.x = value;
        return true;
      case LocalFogVolumeField::kFogAlbedoG:
        albedo.y = value;
        return true;
      case LocalFogVolumeField::kFogAlbedoB:
        albedo.z = value;
        return true;
      case LocalFogVolumeField::kFogEmissiveR:
        emissive.x = value;
        return true;
      case LocalFogVolumeField::kFogEmissiveG:
        emissive.y = value;
        return true;
      case LocalFogVolumeField::kFogEmissiveB:
        emissive.z = value;
        return true;
      default:
        return false;
      }
    }
  };

} // namespace oxygen::interop::module

#pragma managed(pop)
