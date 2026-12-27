//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <ranges>
#include <unordered_map>
#include <vector>

#include <glm/geometric.hpp>
#include <glm/vec3.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/SceneSync/RuntimeMotionProducerModule.h>
#include <Oxygen/Vortex/Internal/DeformationHistoryCache.h>
#include <Oxygen/Vortex/ScenePrep/SceneStages.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/InitViews/MaterialMotion.h>
#include <Oxygen/Vortex/Types/VelocityPublications.h>

namespace oxygen::vortex {

namespace {

  auto ResolveMotionPublicationCapabilities(
    const scenesync::MaterialMotionCapabilityFlags& capabilities,
    const bool has_runtime_payload) -> std::uint32_t
  {
    std::uint32_t flags = 0U;
    if (capabilities.uses_world_position_offset) {
      flags |= static_cast<std::uint32_t>(
        MotionPublicationCapabilityBits::kUsesWorldPositionOffset);
    }
    if (capabilities.uses_motion_vector_world_offset) {
      flags |= static_cast<std::uint32_t>(
        MotionPublicationCapabilityBits::kUsesMotionVectorWorldOffset);
    }
    if (capabilities.uses_temporal_responsiveness) {
      flags |= static_cast<std::uint32_t>(
        MotionPublicationCapabilityBits::kUsesTemporalResponsiveness);
    }
    if (capabilities.has_pixel_animation) {
      flags |= static_cast<std::uint32_t>(
        MotionPublicationCapabilityBits::kHasPixelAnimation);
    }
    if (has_runtime_payload) {
      flags |= static_cast<std::uint32_t>(
        MotionPublicationCapabilityBits::kHasRuntimePayload);
    }
    return flags;
  }

  auto BuildMaterialWpoPublication(
    const scenesync::PublishedRuntimeMaterialMotionState& state)
    -> MaterialWpoPublication
  {
    auto publication = MaterialWpoPublication {
      .contract_hash = state.contract_hash,
      .capability_flags = ResolveMotionPublicationCapabilities(
        state.capabilities, state.has_runtime_wpo_input),
    };
    publication.parameter_block0 = state.wpo_parameter_block0;
    return publication;
  }

  auto BuildMotionVectorStatusPublication(
    const scenesync::PublishedRuntimeMaterialMotionState& state)
    -> MotionVectorStatusPublication
  {
    auto publication = MotionVectorStatusPublication {
      .contract_hash = state.contract_hash,
      .capability_flags = ResolveMotionPublicationCapabilities(
        state.capabilities, state.has_runtime_motion_vector_input),
    };
    publication.parameter_block0 = state.motion_vector_parameter_block0;
    return publication;
  }

  auto MotionKey(const scenesync::RuntimeMaterialMotionKey& part,
    const VelocityProducerFamily family, const std::uint64_t contract_hash)
    -> internal::RenderMotionIdentityKey
  {
    return {
      .node_handle = part.node_handle,
      .geometry_asset_key = part.geometry_asset_key,
      .lod_index = part.lod_index,
      .submesh_index = part.submesh_index,
      .producer_family = family,
      .contract_hash = contract_hash,
    };
  }

  auto FlagsOf(
    const std::initializer_list<VelocityDrawPublicationFlagBits> bits)
    -> std::uint32_t
  {
    auto flags = 0U;
    for (const auto bit : bits) {
      flags |= static_cast<std::uint32_t>(bit);
    }
    return flags;
  }

} // namespace

auto CollectMaterialMotion(
  const observer_ptr<const scenesync::PublishedRuntimeMotionSnapshot> snapshot,
  internal::DeformationHistoryCache& history) -> MaterialMotion
{
  using enum VelocityDrawPublicationFlagBits;

  auto motion = MaterialMotion {};
  if (snapshot == nullptr) {
    return motion;
  }
  for (const auto& state : snapshot->material_motion_states) {
    const auto moves_vertices = state.capabilities.uses_world_position_offset
      && state.has_runtime_wpo_input;
    const auto moves_motion_vectors
      = state.capabilities.uses_motion_vector_world_offset
      && state.has_runtime_motion_vector_input;
    if (!moves_vertices && !moves_motion_vectors) {
      continue;
    }
    const auto offset = BuildMaterialWpoPublication(state);
    const auto offsets = history.TouchCurrentMaterialWpo(
      MotionKey(
        state.key, VelocityProducerFamily::kMaterialWpo, offset.contract_hash),
      offset);
    const auto motion_vector = BuildMotionVectorStatusPublication(state);
    const auto motion_vectors = history.TouchCurrentMotionVectorStatus(
      MotionKey(state.key, VelocityProducerFamily::kMotionVectorStatus,
        motion_vector.contract_hash),
      motion_vector);

    const auto index = static_cast<std::uint32_t>(motion.parts.size());
    auto flags = FlagsOf({
      kCurrentMaterialWpoValid,
      kPreviousMaterialWpoValid,
      kCurrentMotionVectorStatusValid,
      kPreviousMotionVectorStatusValid,
    });
    if (offsets.previous_valid) {
      flags |= FlagsOf({ kMaterialWpoHistoryValid });
    }
    if (motion_vectors.previous_valid) {
      flags |= FlagsOf({ kMotionVectorStatusHistoryValid });
    }
    motion.parts.push_back({
      .key = state.key,
      .publications = {
        .current_material_wpo_index = index,
        .previous_material_wpo_index = index,
        .current_motion_vector_status_index = index,
        .previous_motion_vector_status_index = index,
        .publication_flags = flags,
      },
      .has_motion_vector_offset = moves_motion_vectors,
    });
    motion.current_offsets.push_back(offsets.current);
    motion.previous_offsets.push_back(offsets.previous);
    motion.current_motion_vectors.push_back(motion_vectors.current);
    motion.previous_motion_vectors.push_back(motion_vectors.previous);
  }
  return motion;
}

auto FindDeformedShapes(const MaterialMotion& motion)
  -> std::vector<sceneprep::DeformedShape>
{
  constexpr auto kMovesVertices
    = static_cast<std::uint32_t>(
        MotionPublicationCapabilityBits::kUsesWorldPositionOffset)
    | static_cast<std::uint32_t>(
      MotionPublicationCapabilityBits::kHasRuntimePayload);
  constexpr auto kHasLastOffset = static_cast<std::uint32_t>(
    VelocityDrawPublicationFlagBits::kMaterialWpoHistoryValid);
  const auto offset_of = [](const MaterialWpoPublication& part) -> glm::vec3 {
    const auto& [x, y, z, _] = part.parameter_block0;
    return { x, y, z };
  };

  auto deformed = std::vector<sceneprep::DeformedShape> {};
  auto places = std::unordered_map<scene::NodeHandle, std::size_t> {};
  for (const auto& [part, now, last] : std::views::zip(
         motion.parts, motion.current_offsets, motion.previous_offsets)) {
    if ((now.capability_flags & kMovesVertices) != kMovesVertices) {
      continue;
    }
    const auto [place, is_new]
      = places.try_emplace(part.key.node_handle, deformed.size());
    if (is_new) {
      deformed.push_back({ .node = part.key.node_handle });
    }
    const auto offset = offset_of(now);
    auto& shape = deformed.at(place->second);
    shape.swing = (std::max)(shape.swing, glm::length(offset));
    shape.moves = shape.moves || offset != offset_of(last)
      || (part.publications.publication_flags & kHasLastOffset) == 0U;
  }
  return deformed;
}

} // namespace oxygen::vortex
