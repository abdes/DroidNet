//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>
#include <utility>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_video.h>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/Types/Geometry.h>
#include <Oxygen/Composition/Component.h>
#include <Oxygen/Composition/ComponentMacros.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Nursery.h>
#include <Oxygen/OxCo/ParkingLot.h>
#include <Oxygen/OxCo/Value.h>
#include <Oxygen/Platform/Detail/Window_ManagerInterface.h>
#include <Oxygen/Platform/SDL/Wrapper.h>
#include <Oxygen/Platform/Types.h>
#include <Oxygen/Platform/Window.h>

using oxygen::platform::Window;

namespace {

auto CheckNotInFullScreenMode(const Window& window,
  [[maybe_unused]] const std::string_view operation) -> bool
{
  if (window.FullScreen()) {
    DLOG_F(WARNING,
      "Window [{}] is in full-screen mode and cannot be {}d. Call "
      "`FullScreen(off)` first.",
      window.Id(), operation);
    return false;
  }
  return true;
}

auto CheckNotMinimized(const Window& window,
  [[maybe_unused]] const std::string_view operation) -> bool
{
  if (window.Minimized()) {
    DLOG_F(WARNING,
      "Window [{}] is minimized and cannot be {}d. Call `Restore()` first.",
      window.Id(), operation);
    return false;
  }
  return true;
}

} // namespace

class Window::Data final : public Component {
  OXYGEN_COMPONENT(Data)
public:
  using NativeWindow
    = std::unique_ptr<SDL_Window, decltype(&sdl::DestroyWindow)>;

  explicit Data(NativeWindow window)
    : sdl_window_(std::move(window))
    , id_(sdl::GetWindowId(sdl_window_.get()))
  {
  }
  ~Data() override
  {
    if (sdl_window_ != nullptr) {
      LOG_F(2, "SDL3 Window[{}] destroyed", id_);
    }
  }

  OXYGEN_MAKE_NON_COPYABLE(Data)
  OXYGEN_MAKE_NON_MOVABLE(Data)

  NativeWindow sdl_window_;
  WindowIdType id_ { kInvalidWindowId };
  mutable bool should_close_ { false };
  mutable bool forced_close_ { false };
  mutable bool pending_close_ { false };
};

class Window::ManagerInterfaceImpl final : public Component,
                                           public window::ManagerInterface {
  OXYGEN_COMPONENT(ManagerInterfaceImpl)
  OXYGEN_COMPONENT_REQUIRES(Window::Data)
public:
  explicit ManagerInterfaceImpl(Data& data)
    : data_(&data)
  {
  }

  [[nodiscard]] auto Events() const -> co::Value<window::Event>&
  {
    return events_;
  }

  [[nodiscard]] auto CloseRequested() -> co::ParkingLot::Awaiter
  {
    return close_vote_aw_.Park();
  }

  auto DoRestore() const -> void override;
  auto DoMaximize() const -> void override;
  auto DoResize(const window::ExtentT& extent) const -> void override;
  auto DoPosition(const window::PositionT& position) const -> void override;
  auto DispatchEvent(const window::Event event) const -> void override
  {
    events_.Set(event);
  }
  auto InitiateClose(co::Nursery& n) -> void override;
  auto IsPendingClose() const -> bool override;
  auto DestroyNativeWindow() -> void override;
  auto DoClose() const -> void;
  auto RecordVote() const -> void
  {
    close_vote_count_.Set(close_vote_count_.Get() - 1);
  }

private:
  auto CollectCloseVotes() -> co::Co<>;

  Data* data_ { nullptr };
  bool vote_in_progress_ { false };
  mutable co::Value<size_t> close_vote_count_ { 0 };
  co::ParkingLot close_vote_aw_;

  mutable co::Value<window::Event> events_ { window::Event::kUnknown };
};

auto Window::ManagerInterfaceImpl::DoRestore() const -> void
{
  sdl::RestoreWindow(data_->sdl_window_.get());
}

auto Window::ManagerInterfaceImpl::DoMaximize() const -> void
{
  sdl::MaximizeWindow(data_->sdl_window_.get());
}

auto Window::ManagerInterfaceImpl::DoResize(const window::ExtentT& extent) const
  -> void
{
  sdl::SetWindowSize(data_->sdl_window_.get(), extent.width, extent.height);
}

auto Window::ManagerInterfaceImpl::DoPosition(
  const window::PositionT& position) const -> void
{
  sdl::SetWindowPosition(data_->sdl_window_.get(), position.x, position.y);
}

auto Window::ManagerInterfaceImpl::InitiateClose(co::Nursery& n) -> void
{
  if (vote_in_progress_) {
    LOG_F(INFO, "Window [id = {}] close vote already in progress", data_->id_);
    return;
  }
  vote_in_progress_ = true;
  if (data_->forced_close_) {
    LOG_F(INFO, "Window [id = {}] requested to force close", data_->id_);
    DoClose();
    return;
  }

  data_->should_close_ = true;
  n.Start(&ManagerInterfaceImpl::CollectCloseVotes, this);
}

auto Window::ManagerInterfaceImpl::CollectCloseVotes() -> co::Co<>
{
  if (const auto voters_count = close_vote_aw_.ParkedCount();
    voters_count != 0) {
    close_vote_count_.Set(voters_count);
    close_vote_aw_.UnParkAll();
    co_await close_vote_count_.UntilEquals(0);
    vote_in_progress_ = false;
    DLOG_F(INFO, "Window [id = {}] vote complete -> {}", data_->id_,
      data_->should_close_);
  }
  if (data_->should_close_) {
    DoClose();
  }
}

auto Window::ManagerInterfaceImpl::DoClose() const -> void
{
  LOG_F(
    INFO, "SDL3 Window[{}] marked for closing at next frame start", data_->id_);
  data_->pending_close_ = true;
}

auto Window::ManagerInterfaceImpl::IsPendingClose() const -> bool
{
  return data_->pending_close_;
}

auto Window::ManagerInterfaceImpl::DestroyNativeWindow() -> void
{
  if (data_->sdl_window_ != nullptr) {
    LOG_F(INFO, "SDL3 Window[{}] native window being destroyed", data_->id_);
    data_->sdl_window_.reset();
  }
}

Window::Window(const window::Properties& props)
{
  auto initial_flags = props.flags;
  if (props.framebuffer_extent && props.flags.full_screen) {
    // Select the requested mode before entering fullscreen, rather than
    // briefly entering the desktop mode and resizing after surface creation.
    initial_flags.full_screen = false;
  }
  // This will throw if the window creation failed
  auto native = Data::NativeWindow(
    sdl::MakeWindow(props.title.c_str(),
      props.position ? props.position->x : SDL_WINDOWPOS_CENTERED,
      props.position ? props.position->y : SDL_WINDOWPOS_CENTERED,
      props.extent ? props.extent->width : SDL_WINDOWPOS_CENTERED,
      props.extent ? props.extent->height : SDL_WINDOWPOS_CENTERED,
      initial_flags),
    sdl::DestroyWindow);

  if (props.framebuffer_extent) {
    sdl::SetWindowFramebufferExtent(
      native.get(), *props.framebuffer_extent, props.flags.full_screen);
  }

  // Compose the window
  auto& data = AddComponent<Data>(std::move(native));
  AddComponent<ManagerInterfaceImpl>(data);

  LOG_F(INFO, "SDL3 Window[{}] created", Id());
}

Window::~Window() = default;

auto Window::Id() const -> WindowIdType { return GetComponent<Data>().id_; }

auto Window::Native() const -> window::NativeHandles
{
  return sdl::GetNativeWindow(GetComponent<Data>().sdl_window_.get());
}
auto Window::Valid() const -> bool { return Id() != kInvalidWindowId; }

auto Window::Size() const -> window::ExtentT
{
  window::ExtentT extent {};
  sdl::GetWindowSize(
    GetComponent<Data>().sdl_window_.get(), &extent.width, &extent.height);
  return extent;
}

auto Window::FrameBufferSize() const -> window::ExtentT
{
  window::ExtentT extent {};
  sdl::GetWindowSizeInPixels(
    GetComponent<Data>().sdl_window_.get(), &extent.width, &extent.height);
  return extent;
}

auto Window::DisplayScale() const -> float
{
  return sdl::GetWindowDisplayScale(GetComponent<Data>().sdl_window_.get());
}

auto Window::HasInputFocus() const -> bool
{
  const auto flag = sdl::GetWindowFlags(GetComponent<Data>().sdl_window_.get());
  return (flag & SDL_WINDOW_INPUT_FOCUS) != 0U;
}

auto Window::FullScreen() const -> bool
{
  const auto flag = sdl::GetWindowFlags(GetComponent<Data>().sdl_window_.get());
  return (flag & SDL_WINDOW_FULLSCREEN) != 0U;
}

auto Window::Maximized() const -> bool
{
  const auto flag = sdl::GetWindowFlags(GetComponent<Data>().sdl_window_.get());
  return (flag & SDL_WINDOW_MAXIMIZED) != 0U;
}

auto Window::Minimized() const -> bool
{
  const auto flag = sdl::GetWindowFlags(GetComponent<Data>().sdl_window_.get());
  return (flag & SDL_WINDOW_MINIMIZED) != 0U;
}

auto Window::Resizable() const -> bool
{
  const auto flag = sdl::GetWindowFlags(GetComponent<Data>().sdl_window_.get());
  return (flag & SDL_WINDOW_RESIZABLE) != 0U;
}

auto Window::BorderLess() const -> bool
{
  const auto flag = sdl::GetWindowFlags(GetComponent<Data>().sdl_window_.get());
  return (flag & SDL_WINDOW_BORDERLESS) != 0U;
}

auto Window::Position() const -> window::PositionT
{
  window::PositionT position {};
  sdl::GetWindowPosition(
    GetComponent<Data>().sdl_window_.get(), &position.x, &position.y);
  return position;
}

auto Window::MousePosition() const -> SubPixelPosition
{
  const auto corner = Position();
  auto mouse = SubPixelPosition {};
  sdl::GetGlobalMousePosition(&mouse.x, &mouse.y);
  // The corner is negative on a display to the left of the first one.
  return SubPixelPosition {
    .x = mouse.x - static_cast<float>(static_cast<std::int32_t>(corner.x)),
    .y = mouse.y - static_cast<float>(static_cast<std::int32_t>(corner.y)),
  };
}

auto Window::PlaceMouse(const SubPixelPosition& position) const -> void
{
  sdl::WarpMouseInWindow(
    GetComponent<Data>().sdl_window_.get(), position.x, position.y);
}

auto Window::Title() const -> std::string
{
  return sdl::GetWindowTitle(GetComponent<Data>().sdl_window_.get());
}

auto Window::Show() const -> void
{
  sdl::ShowWindow(GetComponent<Data>().sdl_window_.get());
}

auto Window::Hide() const -> void
{
  sdl::HideWindow(GetComponent<Data>().sdl_window_.get());
}

auto Window::EnterFullScreen() const -> void
{
  sdl::SetWindowFullScreen(GetComponent<Data>().sdl_window_.get(), true);
}

auto Window::EnterBorderlessFullScreen() const -> void
{
  sdl::SetWindowBorderlessFullScreen(GetComponent<Data>().sdl_window_.get());
}

auto Window::ExitFullScreen() const -> void
{
  sdl::SetWindowFullScreen(GetComponent<Data>().sdl_window_.get(), false);
}

auto Window::Minimize() const -> void
{
  sdl::MinimizeWindow(GetComponent<Data>().sdl_window_.get());
}

auto Window::Maximize() const -> void
{
  if (CheckNotInFullScreenMode(*this, "maximize")) {
    GetComponent<ManagerInterfaceImpl>().DoMaximize();
  }
}

auto Window::Restore() const -> void
{
  if (CheckNotInFullScreenMode(*this, "restore")) {
    GetComponent<ManagerInterfaceImpl>().DoRestore();
  }
}

auto Window::SetMinimumSize(const window::ExtentT& extent) const -> void
{
  sdl::SetWindowMinimumSize(
    GetComponent<Data>().sdl_window_.get(), extent.width, extent.height);
}

auto Window::SetMaximumSize(const window::ExtentT& extent) const -> void
{
  sdl::SetWindowMaximumSize(
    GetComponent<Data>().sdl_window_.get(), extent.width, extent.height);
}

auto Window::EnableResizing() const -> void
{
  // SDL behavior is inconsistent with OS interactive behavior on most
  // platforms. Therefore, we only allow a window to be resizable if it is not
  // a borderless window.
  DCHECK_F(!BorderLess());
  if (BorderLess()) {
    DLOG_F(WARNING, "Window [{}] is borderless and should not be be resizable",
      Id());
    return;
  }
  sdl::SetWindowResizable(GetComponent<Data>().sdl_window_.get(), true);
}

auto Window::DisableResizing() const -> void
{
  sdl::SetWindowResizable(GetComponent<Data>().sdl_window_.get(), false);
}

auto Window::Resize(const window::ExtentT& extent) const -> void
{
  if (CheckNotInFullScreenMode(*this, "resize")
    && CheckNotMinimized(*this, "resize")) {
    GetComponent<ManagerInterfaceImpl>().DoResize(extent);
  }
}

auto Window::ResizeFramebuffer(const window::ExtentT& extent) const -> void
{
  if (CheckNotInFullScreenMode(*this, "resize")
    && CheckNotMinimized(*this, "resize")) {
    sdl::SetWindowFramebufferExtent(
      GetComponent<Data>().sdl_window_.get(), extent, false);
  }
}

auto Window::MoveTo(const window::PositionT& position) const -> void
{
  if (CheckNotInFullScreenMode(*this, "re-position")
    && CheckNotMinimized(*this, "resize")) {
    if (Maximized()) {
      GetComponent<ManagerInterfaceImpl>().DoRestore();
    }
    GetComponent<ManagerInterfaceImpl>().DoPosition(position);
  }
}

auto Window::SetTitle(const std::string& title) const -> void
{
  sdl::SetWindowTitle(GetComponent<Data>().sdl_window_.get(), title);
}

auto Window::Activate() const -> void
{
  sdl::RaiseWindow(GetComponent<Data>().sdl_window_.get());
}

auto Window::KeepAlwaysOnTop(const bool always_on_top) const -> void
{
  sdl::SetWindowAlwaysOnTop(
    GetComponent<Data>().sdl_window_.get(), always_on_top);
}

auto Window::RequestClose(const bool force) const -> void
{
  if (GetComponent<Data>().should_close_) {
    LOG_F(
      INFO, "Ongoing request to close the window exists, ignoring new request");
    return;
  }
  LOG_F(INFO, "Window [id = {}] requested to close(force={}) from code", Id(),
    force);

  // Set the forced_close flag when force=true to bypass voting mechanism
  GetComponent<Data>().forced_close_ = force;

  SDL_Event event {
    .window {
      .type = SDL_EVENT_WINDOW_CLOSE_REQUESTED,
      .reserved = 0,
      .timestamp = SDL_GetTicksNS(),
      .windowID = Id(),
      .data1 = 0,
      .data2 = 0,
    },
  };
  sdl::PushEvent(&event);
}

auto Window::VoteToClose() const -> void
{
  GetComponent<ManagerInterfaceImpl>().RecordVote();
}

auto Window::VoteNotToClose() const -> void
{
  GetComponent<ManagerInterfaceImpl>().RecordVote();
  const auto& data = GetComponent<Data>();
  DCHECK_F(!data.forced_close_,
    "window is being force closed, but RequestNotToClose() was called");
  if (data.forced_close_ || !data.should_close_) {
    return;
  }
  LOG_F(INFO, "Window [id = {}] requested not to close", Id());
  data.should_close_ = false;
}

auto Window::Events() const -> co::Value<window::Event>&
{
  return GetComponent<ManagerInterfaceImpl>().Events();
}

auto Window::CloseRequested() -> co::ParkingLot::Awaiter
{
  return GetComponent<ManagerInterfaceImpl>().CloseRequested();
}

auto Window::GetManagerInterface() const -> const window::ManagerInterface&
{
  return GetComponent<ManagerInterfaceImpl>();
}

auto Window::GetManagerInterface() -> window::ManagerInterface&
{
  return GetComponent<ManagerInterfaceImpl>();
}
