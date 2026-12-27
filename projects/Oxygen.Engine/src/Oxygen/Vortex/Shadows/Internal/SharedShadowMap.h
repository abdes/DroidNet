//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at <https://opensource.org/licenses/BSD-3-Clause>.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Graphics/Common/RecordingUseBatch.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Nexus/IndexReuse.h>
#include <Oxygen/Nexus/RetirementState.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowProjection.h>
#include <Oxygen/Vortex/Shadows/Types/ShadowUseError.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::graphics {
class CommandRecorder;
class ResourceRegistry;
}
namespace oxygen::vortex::shadows::internal {
class ShadowUseUnavailable final : public std::exception {
public:
  explicit ShadowUseUnavailable(ShadowUseError error) noexcept
    : error_(error)
  {
  }
  [[nodiscard]] auto Error() const noexcept -> ShadowUseError { return error_; }
  [[nodiscard]] auto what() const noexcept -> const char* override
  {
    return "Shadow use is unavailable";
  }

private:
  ShadowUseError error_;
};
struct ShadowSlotCore;
//! Stable physical-index target. No callback retains the allocator or renderer.
struct ShadowSlotPool final {
  std::mutex mutex;
  nexus::IndexReuse<ShadowSlotIndex> reuse;
  std::vector<std::weak_ptr<ShadowSlotCore>> slots;
  std::vector<ShadowSlotIndex> free;
  std::size_t free_count { 0 };
  bool closed { false };
};
//! Who reads the maps of a texture.
/*!
 A texture is copied from or written, but not both at once. So maps that are
 copied are not in one texture with those that they are copied to.
*/
enum class MapPurpose : std::uint8_t {
  kForViews,
  kStill, //!< It has only the still casters, and is copied.
};
enum class ShadowUseMode : uint8_t { kRead, kWrite, kReadback };
struct SharedShadowBacking final {
  struct QueueUse {
    graphics::QueueIdentity queue { 0 };
    size_t pending_reads { 0 };
    size_t pending_exclusive { 0 };
    size_t submitted { 0 };
    std::optional<graphics::CompletionReceipt> latest;
  };
  mutable std::mutex mutex;
  std::shared_ptr<graphics::Texture> texture;
  graphics::RegistrationOwner registration;
  ShaderVisibleIndex srv { kInvalidShaderVisibleIndex };
  //! All layers, to draw into the maps of many lights at once.
  graphics::NativeView all_layers_dsv;
  //! The layers of each map, to clear all of it.
  std::vector<graphics::NativeView> map_dsvs;
  //! Each layer by itself, to clear one side of a map.
  std::vector<graphics::NativeView> layer_dsvs;
  std::vector<QueueUse> queues;
  std::optional<graphics::CompletionReceipt> latest_exclusive;
  //! The recording that has the pending exclusive uses. It can write several
  //! maps of this backing; no other can use it until then.
  const graphics::CommandRecorder* exclusive_recording { nullptr };
  uint32_t resolution { 0 };
  uint32_t map_capacity { 0 };
  bool cube { false };
  MapPurpose purpose { MapPurpose::kForViews };
  bool has_submission { false };
  bool quarantined { false };
};
//! Allocation ownership and recording/GPU pins are deliberately separate.
struct ShadowSlotCore final {
  std::weak_ptr<ShadowSlotPool> pool;
  std::shared_ptr<SharedShadowBacking> backing;
  nexus::VersionedIndex<ShadowSlotIndex> handle;
  uint32_t offset { 0 };
  mutable std::mutex mutex;
  nexus::RetirementState<ShadowSlotIndex> retirement;
  ShadowSlotCore() = default;
  ~ShadowSlotCore();
  OXYGEN_MAKE_NON_COPYABLE(ShadowSlotCore)
  OXYGEN_MAKE_NON_MOVABLE(ShadowSlotCore)
  auto AddOwner() -> void;
  auto ReleaseOwner() noexcept -> void;
  auto AddUse() -> void;
  auto ReleaseUse() noexcept -> void;

private:
  auto RetireAndFinalize() noexcept -> void;
};
struct ShadowMapVersion final {
  enum class State : std::uint8_t {
    kRecording,
    kSubmitted,
    kInvalid,
    kQuarantined,
  };
  struct UseContext {
    ShadowMapVersion* version { nullptr };
    ShadowUseMode mode { ShadowUseMode::kRead };
    //! Set when the use is attached.
    const graphics::CommandRecorder* recording { nullptr };
  };
  explicit ShadowMapVersion(
    std::shared_ptr<ShadowSlotCore> allocation, LocalShadowDepth depth);
  ~ShadowMapVersion() = default;
  OXYGEN_MAKE_NON_COPYABLE(ShadowMapVersion)
  OXYGEN_MAKE_NON_MOVABLE(ShadowMapVersion)
  std::shared_ptr<ShadowSlotCore> slot;
  const LocalShadowDepth depth;
  State state { State::kRecording }; // protected by backing.mutex
  bool accepting { true };
  size_t read_capabilities { 0 };
  std::optional<graphics::CompletionReceipt> producer;
  std::array<UseContext, 3> use_contexts;
};
struct ShadowMapOwner final {
  explicit ShadowMapOwner(std::shared_ptr<ShadowMapVersion> map);
  ~ShadowMapOwner();
  OXYGEN_MAKE_NON_COPYABLE(ShadowMapOwner)
  OXYGEN_MAKE_NON_MOVABLE(ShadowMapOwner)
  const std::shared_ptr<ShadowMapVersion> version;
};
//! A permission to attach a future reader; prevents overwriting this version.
class ShadowReadCapability final {
public:
  ShadowReadCapability() = default;
  explicit ShadowReadCapability(std::shared_ptr<ShadowMapOwner> owner);
  ~ShadowReadCapability();
  ShadowReadCapability(const ShadowReadCapability& other);
  ShadowReadCapability(ShadowReadCapability&&) noexcept = default;
  auto operator=(const ShadowReadCapability& other) -> ShadowReadCapability&;
  auto operator=(ShadowReadCapability&& other) noexcept
    -> ShadowReadCapability&;
  [[nodiscard]] auto Owner() const -> const std::shared_ptr<ShadowMapOwner>&
  {
    return owner_;
  }

private:
  std::shared_ptr<ShadowMapOwner> owner_;
};
//! Attaches one version; batch deduplication makes repeated stage attachment
//! cheap.
OXGN_VRTX_API auto AttachShadowUse(
  const std::shared_ptr<ShadowMapVersion>& version, ShadowUseMode mode,
  graphics::CommandRecorder& recorder, graphics::ResourceRegistry& registry)
  -> void;
[[nodiscard]] auto CanWriteBacking(const SharedShadowBacking& backing) -> bool;
//! Whether views can read it, and all before them can be waited for.
[[nodiscard]] auto CanReadVersion(const ShadowMapVersion& version) -> bool;
[[nodiscard]] auto CanReplaceVersion(const ShadowMapVersion& version) -> bool;
} // namespace oxygen::vortex::shadows::internal
