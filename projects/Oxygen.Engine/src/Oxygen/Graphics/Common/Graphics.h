// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Composition/Composition.h>
#include <Oxygen/Composition/ObjectMetadata.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Graphics/Common/BackendLifetime.h>
#include <Oxygen/Graphics/Common/CommandRecording.h>
#include <Oxygen/Graphics/Common/Detail/DeferredReclaimer.h>
#include <Oxygen/Graphics/Common/GraphicsCapabilities.h>
#include <Oxygen/Graphics/Common/NativeObject.h>
#include <Oxygen/Graphics/Common/Queues.h>
#include <Oxygen/Graphics/Common/Shaders.h>
#include <Oxygen/Graphics/Common/Types/QueueRole.h>
#include <Oxygen/Graphics/Common/Types/ResourceStates.h>
#include <Oxygen/Graphics/Common/api_export.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/LiveObject.h>
#include <Oxygen/OxCo/Nursery.h>

namespace oxygen {
namespace console {
  class Console;
} // namespace console
namespace commands {
  class CommandRegistry;
} // namespace commands

class Platform;
namespace platform {
  class Window;
} // namespace platform

namespace graphics {
  class DescriptorAllocator;
  struct BufferDesc;
  class Buffer;
  class CommandList;
  class CommandQueue;
  class CommandRecorder;
  class FrameCaptureController;
  class IGpuProfileCollector;
  struct FramebufferDesc;
  class Framebuffer;
  class IShaderByteCode;
  class ReadbackManager;
  class QueuesStrategy;
  class ResourceRegistry;
  class Surface;
  class TimestampQueryProvider;
  struct TextureDesc;
  class Texture;
  namespace imgui {
    class ImGuiGraphicsBackend;
  } // namespace imgui

  namespace detail {
    class DeferredReclaimer; // TODO: this needs to become public
  } // namespace detail
} // namespace graphics

//! Backend-agnostic graphics device and frame orchestrator.
/*!
 The Graphics class represents the engine's device-level entry point for the
 graphics subsystem. It owns global, device-scoped facilities (command queues,
 bindless allocator/registry, command list pool) and orchestrates renderer
 lifecycles and frame execution using coroutines.

 ### Key Features

 - Device-scoped ownership of global bindless state (descriptor allocator and
   resource registry) with backend-provided installation.
 - Command queue creation via a configurable graphics::QueuesStrategy and pooled
   command list acquisition per queue role.
 - Coroutine-driven activation and run loop (see co::LiveObject), with a
   per-frame parking lot to start rendering cycles.

 ### Usage Patterns

 - Applications instantiate a backend-derived Graphics (e.g., D3D12, Vulkan),
   then call ActivateAsync() and Run() on a separate thread.

 ### Architecture Notes

 - Graphics is a Composition root; it provides access to ObjectMetadata and
   installs a backend-agnostic Bindless component at the device level. The
   descriptor allocator is late-installed via a single-assignment setter to
   avoid virtual work in constructors and to keep backend concerns out of base
   construction.
 - Global accessors GetDescriptorAllocator() and GetResourceRegistry() expose
   device-level bindless facilities to renderers and resources.

 @warning The descriptor allocator must be installed exactly once by the backend
 after device creation; accessing bindless facilities before that is a contract
 violation and triggers debug assertions.
 @see graphics::Surface, graphics::QueuesStrategy,
      graphics::DescriptorAllocator, graphics::ResourceRegistry, co::LiveObject
*/
class Graphics : public Composition,
                 public co::LiveObject,
                 public std::enable_shared_from_this<Graphics> {
public:
  OXGN_GFX_API explicit Graphics(std::string_view name);
  OXGN_GFX_API ~Graphics() override;

  OXYGEN_MAKE_NON_COPYABLE(Graphics)
  OXYGEN_MAKE_NON_MOVABLE(Graphics)

  [[nodiscard]] auto GetName() const noexcept -> std::string_view
  {
    return GetComponent<ObjectMetadata>().GetName();
  }

  //=== Async operations ===--------------------------------------------------//

  OXGN_GFX_NDAPI auto ActivateAsync(co::TaskStarted<> started)
    -> co::Co<> override;

  OXGN_GFX_API auto Run() -> void override;

  OXGN_GFX_NDAPI auto IsRunning() const -> bool override;

  OXGN_GFX_API auto Stop() -> void override;
  OXGN_GFX_API auto Flush() -> void;
  //! Owner-thread collection, also supported outside the frame loop.
  OXGN_GFX_API auto PollCompletedUses() -> void;
  //! Drain and reconcile a submission fault; closes the backend on failed
  //! proof.
  OXGN_GFX_NDAPI auto RecoverSubmissionFault() -> bool;

  //! Stop admission and drain on the owner thread, even without an async
  //! nursery.
  OXGN_GFX_API auto Close() noexcept -> void;
  OXGN_GFX_API auto InstallBackendOwner(std::weak_ptr<Graphics> owner,
    graphics::BackendIncarnationId id, std::shared_ptr<void> module) -> void;
  OXGN_GFX_NDAPI auto RetainBackendOwner() -> std::shared_ptr<Graphics>;
  [[nodiscard]] auto GetBackendLifetime() const noexcept
    -> const std::shared_ptr<graphics::BackendLifetime>&
  {
    return backend_lifetime_;
  }
  [[nodiscard]] auto GetNativeLifetimeToken() const noexcept
    -> std::shared_ptr<void>
  {
    return native_lifetime_ ? native_lifetime_ : backend_lifetime_;
  }

  //=== Engine frame loop interface ===---------------------------------------//

  OXGN_GFX_API auto BeginFrame(
    frame::SequenceNumber frame_number, frame::Slot frame_slot) -> void;

  OXGN_GFX_API auto EndFrame(
    frame::SequenceNumber frame_number, frame::Slot frame_slot) -> void;

  OXGN_GFX_API auto PresentSurfaces(
    const std::vector<observer_ptr<graphics::Surface>>& surfaces) const -> void;

  //! Apply runtime VSync mode for the active backend.
  /*!
   Default implementation is a no-op for backends that do not expose runtime
   VSync toggling.
  */
  OXGN_GFX_API virtual auto SetVSyncEnabled(bool enabled) -> void;
  OXGN_GFX_NDAPI virtual auto IsVSyncEnabled() const noexcept -> bool;

  //! The capabilities of the device the backend runs on.
  OXGN_GFX_NDAPI virtual auto GetCapabilities() const noexcept
    -> graphics::GraphicsCapabilities = 0;
  OXGN_GFX_API auto RegisterConsoleBindings(
    observer_ptr<console::Console> console) const noexcept -> void;
  //! A backend that has commands of its own registers these too.
  OXGN_GFX_API virtual auto RegisterCommands(
    observer_ptr<commands::CommandRegistry> registry) noexcept -> void;
  OXGN_GFX_API auto ApplyConsoleCVars(const console::Console& console) -> void;

  //=== Global & pooled objects ===-----------------------------------------//

  OXGN_GFX_NDAPI virtual auto CreateSurface(
    std::weak_ptr<platform::Window> window_weak,
    observer_ptr<graphics::CommandQueue> command_queue) const
    -> std::unique_ptr<graphics::Surface> = 0;

  OXGN_GFX_NDAPI virtual auto CreateSurfaceFromNative(
    void* native_handle, observer_ptr<graphics::CommandQueue> command_queue)
    -> std::shared_ptr<graphics::Surface> = 0;

  //! Initialize command queues using the provided queue management strategy.
  /*!
  @param queue_strategy The strategy for initializing command queues.
  */
  OXGN_GFX_API virtual auto CreateCommandQueues(
    const graphics::QueuesStrategy& queue_strategy) -> void;

  OXGN_GFX_API virtual auto QueueKeyFor(graphics::QueueRole role) const
    -> graphics::QueueKey;

  OXGN_GFX_NDAPI virtual auto GetCommandQueue(
    const graphics::QueueKey& key) const
    -> observer_ptr<graphics::CommandQueue>;

  OXGN_GFX_NDAPI virtual auto GetCommandQueue(graphics::QueueRole role) const
    -> observer_ptr<graphics::CommandQueue>;

  OXGN_GFX_API virtual auto FlushCommandQueues() -> void;

  //! Return the agreed resource state across all queues that track it.
  /*! No state is returned when no queue tracks the resource, a tracked state
      is unknown, or queues disagree. Includes queues available only by name.
      Call after completion when using the result to recycle a resource. */
  OXGN_GFX_NDAPI auto TryGetKnownResourceState(
    const graphics::NativeResource& resource) const
    -> std::optional<graphics::ResourceStates>;

  //! Times every graphics-queue command list acquired from now on.
  /*!
   The collector sees one `graphics::kCommandListScopeLabel` scope per list,
   named by the list, from acquisition until the recording ends, so time with
   no list running can be told from work no pass scope covers. Null stops it.
   The collector must outlive the lists it times.
  */
  auto SetCommandListTimingCollector(
    observer_ptr<graphics::IGpuProfileCollector> collector) noexcept -> void
  {
    command_list_timing_collector_.store(collector.get());
  }

  //! Begins an owned recording; ordinary scope exit submits by default.
  [[nodiscard]] auto AcquireCommandRecorder(const graphics::QueueKey& queue_key,
    std::string_view command_list_name) -> graphics::CommandRecording
  {
    return AcquireCommandRecorder(
      queue_key, command_list_name, graphics::SubmissionPolicy::kOnScopeExit);
  }
  OXGN_GFX_NDAPI virtual auto AcquireCommandRecorder(
    const graphics::QueueKey& queue_key, std::string_view command_list_name,
    graphics::SubmissionPolicy policy) -> graphics::CommandRecording;

  OXGN_GFX_NDAPI auto AcquireCommandList(
    graphics::QueueRole queue_role, std::string_view command_list_name)
    -> std::shared_ptr<graphics::CommandList>;

  OXGN_GFX_NDAPI virtual auto GetShader(
    const graphics::ShaderRequest& request) const
    -> std::shared_ptr<graphics::IShaderByteCode> = 0;

  // Bindless global accessors (device-owned)
  virtual auto GetDescriptorAllocator() const
    -> const graphics::DescriptorAllocator& = 0;
  virtual auto GetDescriptorAllocator() -> graphics::DescriptorAllocator& = 0;

  OXGN_GFX_NDAPI auto GetResourceRegistry() const
    -> const graphics::ResourceRegistry&;
  OXGN_GFX_NDAPI auto GetResourceRegistry() -> graphics::ResourceRegistry&;

  OXGN_GFX_NDAPI auto GetDeferredReclaimer()
    -> graphics::detail::DeferredReclaimer&;

  OXGN_GFX_NDAPI virtual auto GetReadbackManager() const
    -> observer_ptr<graphics::ReadbackManager>;

  OXGN_GFX_NDAPI virtual auto GetTimestampQueryProvider() const
    -> observer_ptr<graphics::TimestampQueryProvider>;

  OXGN_GFX_NDAPI virtual auto GetFrameCaptureController() const
    -> observer_ptr<graphics::FrameCaptureController>;

  OXGN_GFX_NDAPI virtual auto CreateImGuiGraphicsBackend() const
    -> std::unique_ptr<graphics::imgui::ImGuiGraphicsBackend>;

  //! Register a surface for deferred release so the final release occurs
  //! inside the engine's render/frame timeline via DeferredReclaimer.
  OXGN_GFX_API auto RegisterDeferredRelease(
    std::shared_ptr<graphics::Surface> surface) -> void;

  template <typename T>
  auto RegisterDeferredRelease(std::shared_ptr<T> resource) -> void
  {
    if (!resource) {
      return;
    }
    GetDeferredReclaimer().RegisterDeferredRelease(std::move(resource));
  }

  OXGN_GFX_API auto ForgetKnownResourceState(
    const graphics::NativeResource& resource) -> void;

  //! Release a resource that shaders may have read through its bindless
  //! views.
  /*!
   One deferred action in the current frame slot forgets the resource's
   tracked state, unregisters its views (returning their descriptors to the
   allocator) and drops the resource, after every queue has completed the
   frames that could read it. Use this instead of unregistering immediately:
   an immediately freed descriptor can be reused while in-flight work reads it.

   On success `resource` is reset. If preparing the action fails, the
   exception propagates and `resource` still owns the resource, so the caller
   can retry.
  */
  OXGN_GFX_API auto RetireResource(std::shared_ptr<graphics::Texture>& resource)
    -> void;
  OXGN_GFX_API auto RetireResource(std::shared_ptr<graphics::Buffer>& resource)
    -> void;

  template <typename T> auto ForgetKnownResourceState(const T& resource) -> void
  {
    ForgetKnownResourceState(resource.GetNativeResource());
  }

  //=== Rendering Resources factories ===-----------------------------------//

  OXGN_GFX_NDAPI auto CreateFramebuffer(const graphics::FramebufferDesc& desc)
    -> std::shared_ptr<graphics::Framebuffer>;

  [[nodiscard]] virtual auto CreateTexture(
    const graphics::TextureDesc& desc) const
    -> std::shared_ptr<graphics::Texture> = 0;

  [[nodiscard]] virtual auto CreateTextureFromNativeObject(
    const graphics::TextureDesc& desc,
    const graphics::NativeResource& native) const
    -> std::shared_ptr<graphics::Texture> = 0;

  [[nodiscard]] virtual auto CreateBuffer(
    const graphics::BufferDesc& desc) const
    -> std::shared_ptr<graphics::Buffer> = 0;

protected:
  OXGN_GFX_API auto SetNativeLifetimeToken(std::shared_ptr<void> lifetime)
    -> void;
  //! Create a command queue for the given role and allocation preference.
  /*!
   Backend hook to construct an API-specific command queue mapped from the
   engine role and allocation preference.

  @param queue_name Debug name for the queue.
  @param role Engine queue role (graphics, compute, copy, etc.).
  @return Shared pointer to the created command queue.
  @throw std::runtime_error If the command queue cannot be created.

   Note: Typical callers use CreateCommandQueues() and GetCommandQueue(); this
   method is for backend implementations.
  */
  [[nodiscard]] virtual auto CreateCommandQueue(
    const graphics::QueueKey& queue_name, graphics::QueueRole role)
    -> std::shared_ptr<graphics::CommandQueue> = 0;

  //! Create a new command list for the given queue role (pool support).
  /*!
   Internal factory used by the command list pool. The returned command list
   must be compatible with the specified queue role.

  @param role Queue role this command list will execute on.
  @param command_list_name Debug name for the command list.
  @return Newly created command list.
  */
  [[nodiscard]] virtual auto CreateCommandListImpl(
    graphics::QueueRole role, std::string_view command_list_name)
    -> std::unique_ptr<graphics::CommandList> = 0;

  [[nodiscard]] virtual auto CreateCommandRecorder(
    std::shared_ptr<graphics::CommandList> command_list,
    observer_ptr<graphics::CommandQueue> target_queue)
    -> std::unique_ptr<graphics::CommandRecorder> = 0;

  [[nodiscard]] auto Nursery() const -> co::Nursery&
  {
    DCHECK_NOTNULL_F(nursery_);
    return *nursery_;
  }

private:
  // Declared first so native/module ownership outlasts other base members.
  std::shared_ptr<graphics::BackendLifetime> backend_lifetime_;
  std::atomic<graphics::IGpuProfileCollector*> command_list_timing_collector_ {
    nullptr
  };
  std::shared_ptr<void> native_lifetime_;
  std::weak_ptr<Graphics> canonical_owner_;
  //! The platform abstraction layer. Provided by the upper layers (e.g., the
  //! application layer).
  std::shared_ptr<Platform> platform_;

  //! The nursery for running graphics related coroutines.
  co::Nursery* nursery_ { nullptr };
};

} // namespace oxygen
