//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include <glm/vec2.hpp>

#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Vortex/SceneRenderer/SceneTextures.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::vortex {

enum class SceneTextureQueueAffinity : std::uint8_t {
  kGraphicsOnly = 0,
  kAsyncCompute = 1,
};

struct SceneTextureLeaseKey {
  glm::uvec2 extent { 0, 0 };
  std::uint32_t render_scale_milli { 1000U };
  Format scene_color_format { Format::kRGBA16Float };
  Format scene_depth_stencil_format { Format::kDepth32Stencil8 };
  Format partial_depth_format { Format::kR32Float };
  std::uint32_t gbuffer_count { 4U };
  bool enable_velocity { true };
  bool enable_custom_depth { false };
  std::uint32_t msaa_sample_count { 1U };
  std::uint32_t editor_primitive_sample_count { 1U };
  bool require_editor_primitive_attachments { false };
  bool reverse_z { true };
  bool hdr_output { true };
  bool require_debug_attachment { false };
  SceneTextureQueueAffinity queue_affinity {
    SceneTextureQueueAffinity::kGraphicsOnly,
  };

  [[nodiscard]] OXGN_VRTX_API static auto FromConfig(
    const SceneTexturesConfig& config) -> SceneTextureLeaseKey;

  [[nodiscard]] friend auto operator==(const SceneTextureLeaseKey& lhs,
    const SceneTextureLeaseKey& rhs) noexcept -> bool = default;
};

class SceneTextureLeasePool;
struct SceneTextureLeaseStorage;

class SceneTextureLease {
public:
  OXGN_VRTX_API SceneTextureLease() noexcept = default;
  OXGN_VRTX_API ~SceneTextureLease();

  SceneTextureLease(const SceneTextureLease&) = delete;
  auto operator=(const SceneTextureLease&) -> SceneTextureLease& = delete;
  OXGN_VRTX_API SceneTextureLease(SceneTextureLease&& other) noexcept;
  OXGN_VRTX_API auto operator=(SceneTextureLease&& other) noexcept
    -> SceneTextureLease&;

  [[nodiscard]] OXGN_VRTX_API auto IsValid() const noexcept -> bool;
  [[nodiscard]] OXGN_VRTX_API auto GetSceneTextures() -> SceneTextures&;
  [[nodiscard]] OXGN_VRTX_API auto GetSceneTextures() const
    -> const SceneTextures&;
  [[nodiscard]] OXGN_VRTX_API auto GetKey() const
    -> const SceneTextureLeaseKey&;
  [[nodiscard]] OXGN_VRTX_API auto GetLeaseId() const noexcept -> std::uint64_t;
  OXGN_VRTX_API void Release() noexcept;
  //! Prevent attachment reuse until the submitted frame's fence retires.
  OXGN_VRTX_API void Retire(Graphics& gfx);

private:
  friend class SceneTextureLeasePool;

  explicit SceneTextureLease(
    std::shared_ptr<SceneTextureLeaseStorage> storage) noexcept;
  std::shared_ptr<SceneTextureLeaseStorage> storage_;
};

//! Hands out the scene textures that a view renders into, and takes them back
//! when the GPU has finished with them.
/*!
 A family of textures is used again for any view with the same key. One that
 nobody has used for `kMaxIdleFrames` is released, so that a window size that is
 gone does not keep its memory.

 The number of live leases of a key is limited, because a lease that never comes
 back is a fault and must not eat up the memory. The limit follows the views:
 each frame in flight may hold as many as it announced with `ExpectLeases`.
*/
class SceneTextureLeasePool {
public:
  //! A family rests while the GPU finishes its frame, and comes back into use
  //! after the frames in flight. Twice that is a family nobody needs.
  static constexpr frame::Count kMaxIdleFrames {
    std::uint64_t { 2U } * frame::kFramesInFlight.get(),
  };

  //! `min_lease_limit` is allowed for each key without an announcement.
  OXGN_VRTX_API explicit SceneTextureLeasePool(Graphics& gfx,
    SceneTexturesConfig base_config, std::size_t min_lease_limit = 16U);
  OXGN_VRTX_API ~SceneTextureLeasePool();

  SceneTextureLeasePool(const SceneTextureLeasePool&) = delete;
  auto operator=(const SceneTextureLeasePool&)
    -> SceneTextureLeasePool& = delete;
  SceneTextureLeasePool(SceneTextureLeasePool&&) = delete;
  auto operator=(SceneTextureLeasePool&&) -> SceneTextureLeasePool& = delete;

  //! Begins a frame: releases the families that have been idle too long.
  OXGN_VRTX_API auto OnFrameStart(frame::SequenceNumber sequence) -> void;
  //! Announces `count` more leases in this frame.
  OXGN_VRTX_API auto ExpectLeases(std::size_t count) noexcept -> void;

  [[nodiscard]] OXGN_VRTX_API auto Acquire(const SceneTextureLeaseKey& key,
    std::shared_ptr<graphics::Texture> leased_color = {}) -> SceneTextureLease;
  [[nodiscard]] OXGN_VRTX_API auto GetAllocationCount() const noexcept
    -> std::size_t;
  [[nodiscard]] OXGN_VRTX_API auto GetLiveLeaseCount() const noexcept
    -> std::size_t;
  [[nodiscard]] OXGN_VRTX_API auto GetLeaseCountForKey(
    const SceneTextureLeaseKey& key) const noexcept -> std::size_t;
  //! How many leases of one key may be live now.
  [[nodiscard]] OXGN_VRTX_API auto GetLeaseLimit() const noexcept
    -> std::size_t;
  //! Whether `textures` belong to this pool; false once they are released.
  [[nodiscard]] OXGN_VRTX_API auto Holds(
    const SceneTextures& textures) const noexcept -> bool;

private:
  friend class SceneTextureLease;

  [[nodiscard]] OXGN_VRTX_API auto BuildConfig(
    const SceneTextureLeaseKey& key) const -> SceneTexturesConfig;
  [[nodiscard]] OXGN_VRTX_API auto CountLiveLeasesForKey(
    const SceneTextureLeaseKey& key) const noexcept -> std::size_t;

  Graphics& gfx_;
  SceneTexturesConfig base_config_;
  std::size_t min_lease_limit_ { 16U };
  frame::SequenceNumber sequence_ { 0U };
  //! The leases announced in this frame, and in those the GPU may still draw.
  std::array<std::size_t, frame::kFramesInFlight.get() + 1U>
    expected_leases_ {};
  std::vector<std::shared_ptr<SceneTextureLeaseStorage>> entries_;
  std::size_t allocation_count_ { 0U };
  std::uint64_t next_lease_id_ { 1U };
};

} // namespace oxygen::vortex
