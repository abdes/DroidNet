//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <Windows.h> // IWYU pragma: keep

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cwctype>
#include <filesystem>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include <fmt/format.h>
#include <libloaderapi.h>
#include <minwindef.h>
#include <strsafe.h>
#include <windef.h>
#include <winnt.h>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Config/GraphicsConfig.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Graphics/Common/FrameCaptureController.h>
#include <Oxygen/Graphics/Common/Surface.h>
#include <Oxygen/Graphics/Direct3D12/PixFrameCaptureController.h>

#if defined(USE_PIX) && __has_include(<pix3.h>)
#  include <pix3.h>
#endif

namespace {

auto InitModeText(const oxygen::FrameCaptureInitMode init_mode)
  -> std::string_view
{
  switch (init_mode) {
  case oxygen::FrameCaptureInitMode::kDisabled:
    return "disabled";
  case oxygen::FrameCaptureInitMode::kAttachedOnly:
    return "attached";
  case oxygen::FrameCaptureInitMode::kSearchPath:
    return "search";
  case oxygen::FrameCaptureInitMode::kExplicitPath:
    return "path";
  }
  return "disabled";
}

constexpr auto* kPixGpuCapturerModuleName = L"WinPixGpuCapturer.dll";

constexpr auto kPixSupportedFeatures
  = oxygen::graphics::FrameCaptureFeature::kTriggerNextFrame
  | oxygen::graphics::FrameCaptureFeature::kManualCapture
  | oxygen::graphics::FrameCaptureFeature::kCaptureFileTemplate;

constexpr auto IsPixMarkersBuildAvailable() noexcept -> bool
{
#if defined(USE_PIX) && __has_include(<pix3.h>)
  return true;
#else
  return false;
#endif
}

constexpr auto IsPixGpuCaptureDiscoveryAvailable() noexcept -> bool
{
#ifdef OXYGEN_PIX_GPU_CAPTURE_AVAILABLE
  return true;
#else
  return false;
#endif
}

constexpr auto IsPixTimingCaptureDiscoveryAvailable() noexcept -> bool
{
#ifdef OXYGEN_PIX_TIMING_CAPTURE_AVAILABLE
  return true;
#else
  return false;
#endif
}

constexpr auto IsPixUiAvailable() noexcept -> bool
{
#ifdef OXYGEN_PIX_UI_AVAILABLE
  return true;
#else
  return false;
#endif
}

auto PixInstallRoot() -> std::string_view
{
#ifdef OXYGEN_PIX_INSTALL_ROOT_PATH
  return OXYGEN_PIX_INSTALL_ROOT_PATH;
#else
  return {};
#endif
}

auto HResultMessage(const std::string_view action, const HRESULT hr)
  -> std::string
{
  return fmt::format(
    "{} failed (hr=0x{:08X})", action, static_cast<unsigned int>(hr));
}

auto NarrowPath(const std::filesystem::path& path) -> std::string
{
  return path.generic_string();
}

auto NormalizePathForComparison(std::filesystem::path path) -> std::wstring
{
  std::error_code error {};
  path = std::filesystem::absolute(path, error);
  if (error) {
    error.clear();
  }
  path = path.lexically_normal();
  auto normalized = path.native();
  std::ranges::transform(
    normalized, normalized.begin(), [](const wchar_t ch) -> wchar_t {
      return static_cast<wchar_t>(std::towlower(ch));
    });
  return normalized;
}

auto PathsEquivalent(
  const std::filesystem::path& lhs, const std::filesystem::path& rhs) -> bool
{
  if (lhs.empty() || rhs.empty()) {
    return false;
  }
  return NormalizePathForComparison(lhs) == NormalizePathForComparison(rhs);
}

auto SanitizeCaptureLabel(std::string_view label) -> std::string
{
  std::string sanitized;
  sanitized.reserve(label.size());
  for (const char ch : label) {
    if (std::isalnum(static_cast<unsigned char>(ch)) != 0) {
      sanitized.push_back(
        static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    } else if (ch == '_' || ch == '-') {
      sanitized.push_back(ch);
    } else {
      sanitized.push_back('_');
    }
  }
  if (sanitized.empty()) {
    sanitized = "capture";
  }
  return sanitized;
}

auto ResolveModulePath(const HMODULE module) -> std::string
{
  auto buffer = std::array<wchar_t, MAX_PATH> {};
  const auto length = ::GetModuleFileNameW(
    module, buffer.data(), static_cast<DWORD>(buffer.size()));
  if (length == 0U) {
    return {};
  }
  return NarrowPath(
    std::filesystem::path(std::wstring_view(buffer.data(), length)));
}

#if defined(USE_PIX) && __has_include(<pix3.h>)

// The SDK macro uses signed (1 << 1); retain its value as an unsigned flag.
// NOLINTNEXTLINE(bugprone-signed-bitwise)
constexpr auto kGpuCaptureFlag = static_cast<DWORD>(PIX_CAPTURE_GPU);

class PixFrameCaptureController final
  : public oxygen::graphics::FrameCaptureController {
public:
  explicit PixFrameCaptureController(oxygen::FrameCaptureConfig config)
    : config_(std::move(config))
  {
    Initialize();
  }

  [[nodiscard]] auto GetProviderName() const noexcept
    -> std::string_view override
  {
    return "PIX";
  }

  [[nodiscard]] auto IsAvailable() const noexcept -> bool override
  {
    std::scoped_lock lock(mutex_);
    return HasLoadedCapturerUnlocked();
  }

  [[nodiscard]] auto IsCapturing() const noexcept -> bool override
  {
    std::scoped_lock lock(mutex_);
    return IsCapturingUnlocked();
  }

  [[nodiscard]] auto GetSupportedFeatures() const noexcept
    -> oxygen::graphics::FrameCaptureFeature override
  {
    return kPixSupportedFeatures;
  }

  [[nodiscard]] auto DescribeState() const -> std::string override
  {
    std::scoped_lock lock(mutex_);

    std::ostringstream out;
    out << "provider=PIX"
        << " configured=true"
        << " markers_available="
        << (IsPixMarkersBuildAvailable() ? "true" : "false")
        << " gpu_capture_available="
        << (IsPixGpuCaptureDiscoveryAvailable() ? "true" : "false")
        << " timing_capture_available="
        << (IsPixTimingCaptureDiscoveryAvailable() ? "true" : "false")
        << " pix_ui_available=" << (IsPixUiAvailable() ? "true" : "false")
        << " capturer_loaded="
        << (HasLoadedCapturerUnlocked() ? "true" : "false") << " attached="
        << (IsAttachedForGpuCaptureUnlocked() ? "true" : "false")
        << " capturing=" << (IsCapturingUnlocked() ? "true" : "false")
        << " capture_from_frame=" << scheduled_capture_from_frame_
        << " capture_frame_count=" << scheduled_capture_frame_count_
        << " active_target_window="
        << (last_target_window_ != nullptr ? "true" : "false")
        << " features=" << DescribeSupportedFeatures()
        << " init_mode=" << InitModeText(config_.init_mode);

    if (!config_.module_path.empty()) {
      out << " configured_module=" << config_.module_path;
    }
    if (!resolved_module_path_.empty()) {
      out << " module=" << resolved_module_path_;
    }
    if (!PixInstallRoot().empty()) {
      out << " install_root=" << PixInstallRoot();
    }
    if (!last_capture_file_path_.empty()) {
      out << " last_capture_file=" << last_capture_file_path_;
    }
    if (!status_message_.empty()) {
      out << " status=\"" << status_message_ << '"';
    }
    return out.str();
  }

private:
  auto DoTriggerNextFrame() -> bool override
  {
    std::scoped_lock lock(mutex_);
    return RequestNextFramesCaptureUnlocked(
      1U, "PIX next-frame capture requested", "frame");
  }

  auto DoStartCapture(oxygen::observer_ptr<oxygen::graphics::Surface> surface)
    -> bool override
  {
    std::scoped_lock lock(mutex_);

    if (!EnsureGpuCaptureReadyUnlocked()) {
      LOG_F(WARNING, "PIX manual capture rejected: {}", status_message_);
      return false;
    }
    if (IsCapturingUnlocked()) {
      status_message_ = "capture already in progress";
      LOG_F(WARNING, "PIX manual capture rejected: {}", status_message_);
      return false;
    }

    auto* const target_window
      = surface != nullptr ? ResolveTargetWindow(surface) : nullptr;
    if (target_window != nullptr) {
      last_target_window_ = target_window;
    }
    if (!ApplyTargetWindowUnlocked()) {
      LOG_F(WARNING,
        "PIX manual capture started without an observed target window; PIX "
        "will use its active window");
    }

    const auto capture_path = BuildCaptureFilePathUnlocked("manual");
    PIXCaptureParameters capture_params {};
    capture_params.GpuCaptureParameters.FileName = capture_path.c_str();

    const auto hr = PIXBeginCapture(kGpuCaptureFlag, &capture_params);
    if (FAILED(hr)) {
      status_message_ = HResultMessage("PIXBeginCapture", hr);
      LOG_F(WARNING, "PIX manual capture failed: {}", status_message_);
      return false;
    }

    manual_capture_active_ = true;
    last_capture_file_path_ = NarrowPath(std::filesystem::path(capture_path));
    status_message_ = "manual capture started -> " + last_capture_file_path_;
    LOG_F(INFO, "PIX manual capture started: {}", last_capture_file_path_);
    return true;
  }

  auto DoEndCapture(oxygen::observer_ptr<oxygen::graphics::Surface> /*surface*/)
    -> bool override
  {
    std::scoped_lock lock(mutex_);

    if (!EnsureGpuCaptureReadyUnlocked()) {
      LOG_F(WARNING, "PIX capture end rejected: {}", status_message_);
      return false;
    }
    if (!IsCapturingUnlocked()) {
      status_message_ = "no active capture to end";
      LOG_F(WARNING, "PIX capture end rejected: {}", status_message_);
      return false;
    }

    const auto hr = PIXEndCapture(FALSE);
    if (FAILED(hr)) {
      status_message_ = HResultMessage("PIXEndCapture", hr);
      LOG_F(WARNING, "PIX capture end failed: {}", status_message_);
      return false;
    }

    manual_capture_active_ = false;
    status_message_ = "capture ended";
    LOG_F(INFO, "PIX capture ended");
    return true;
  }

  auto DoDiscardCapture(
    oxygen::observer_ptr<oxygen::graphics::Surface> /*surface*/)
    -> bool override
  {
    return false;
  }

  auto DoSetCaptureFileTemplate(const std::string_view path_template)
    -> bool override
  {
    std::scoped_lock lock(mutex_);
    config_.capture_file_template = std::string(path_template);
    status_message_ = "capture file template updated";
    LOG_F(INFO, "PIX capture file template updated: {}",
      config_.capture_file_template);
    return true;
  }

  auto DoLaunchReplayUI(bool /*connect_target_control*/) -> bool override
  {
    return false;
  }

  auto OnBeginFrame(oxygen::frame::SequenceNumber frame_number,
    oxygen::frame::Slot /*frame_slot*/) -> void override
  {
    std::scoped_lock lock(mutex_);

    if (scheduled_capture_frame_count_ == 0
      || frame_number - oxygen::frame::kFirstSequenceNumber
        != scheduled_capture_from_frame_) {
      return;
    }

    const auto requested_from_frame = scheduled_capture_from_frame_;
    const auto requested_frame_count = scheduled_capture_frame_count_;
    scheduled_capture_from_frame_ = oxygen::frame::Count { 0U };
    scheduled_capture_frame_count_ = 0;

    const auto* const label = requested_frame_count == 1 ? "frame" : "frames";
    const auto action = fmt::format(
      "PIX configured frame-range capture requested from frame {} for {} "
      "frame(s)",
      requested_from_frame, requested_frame_count);
    if (!RequestNextFramesCaptureUnlocked(
          requested_frame_count, action, label)) {
      LOG_F(WARNING, "{}", action);
    }
  }

  auto OnEndFrame(oxygen::frame::SequenceNumber /*frame_number*/,
    oxygen::frame::Slot /*frame_slot*/) -> void override
  {
  }

  auto OnPresentSurface(
    const oxygen::observer_ptr<oxygen::graphics::Surface> surface)
    -> void override
  {
    std::scoped_lock lock(mutex_);
    DCHECK_NOTNULL_F(surface, "Presented surface cannot be null");
    if (surface == nullptr) {
      return;
    }

    last_target_window_ = ResolveTargetWindow(surface);
    if (HasLoadedCapturerUnlocked()) {
      (void)ApplyTargetWindowUnlocked();
    }
  }

  auto Initialize() -> void
  {
    if (config_.init_mode == oxygen::FrameCaptureInitMode::kDisabled) {
      status_message_ = "initialization disabled";
      LOG_F(INFO, "PIX frame capture initialization disabled");
    } else if (!EnsureGpuCaptureReadyUnlocked()) {
      LOG_F(WARNING, "PIX frame capture initialization failed: {}",
        status_message_);
    }

    if (!config_.capture_file_template.empty()) {
      LOG_F(INFO, "PIX capture file template configured: {}",
        config_.capture_file_template);
    }
    if (config_.frame_count > 0) {
      if (config_.from_frame == 0) {
        status_message_
          = "configured PIX startup capture requires from_frame > 0";
        LOG_F(WARNING, "PIX configured startup capture rejected: {}",
          status_message_);
        return;
      }
      scheduled_capture_from_frame_
        = oxygen::frame::Count { config_.from_frame };
      scheduled_capture_frame_count_ = config_.frame_count;
      const auto armed_message = fmt::format(
        "configured frame-range capture armed from frame {} for {} frame(s)",
        config_.from_frame, config_.frame_count);
      if (HasLoadedCapturerUnlocked()) {
        status_message_ = armed_message;
      }
      LOG_F(INFO, "PIX {}", armed_message);
    }
  }

  auto EnsureGpuCaptureReadyUnlocked() -> bool
  {
    if (module_handle_ != nullptr) {
      return true;
    }

    switch (config_.init_mode) {
    case oxygen::FrameCaptureInitMode::kDisabled:
      status_message_ = "initialization disabled";
      return false;
    case oxygen::FrameCaptureInitMode::kAttachedOnly: {
      if (auto* const attached = ::GetModuleHandleW(kPixGpuCapturerModuleName);
        attached != nullptr) {
        return BindCapturerModuleUnlocked(
          attached, "attached PIX GPU capturer");
      }
      status_message_ = "PIX GPU capturer is not loaded in this process";
      return false;
    }
    case oxygen::FrameCaptureInitMode::kSearchPath: {
      if (auto* const module = ::GetModuleHandleW(kPixGpuCapturerModuleName);
        module != nullptr) {
        return BindCapturerModuleUnlocked(
          module, "bootstrapped PIX GPU capturer");
      }
      status_message_
        = "PIX search-path bootstrap did not load WinPixGpuCapturer.dll before "
          "D3D12 startup";
      return false;
    }
    case oxygen::FrameCaptureInitMode::kExplicitPath: {
      if (config_.module_path.empty()) {
        status_message_ = "explicit PIX GPU capturer path not provided";
        return false;
      }
      if (auto* const module = ::GetModuleHandleW(kPixGpuCapturerModuleName);
        module != nullptr) {
        const auto loaded_module_path
          = std::filesystem::path(ResolveModulePath(module));
        const auto configured_module_path
          = std::filesystem::path(config_.module_path);
        if (!PathsEquivalent(loaded_module_path, configured_module_path)) {
          status_message_ = "bootstrapped PIX GPU capturer path '"
            + NarrowPath(loaded_module_path)
            + "' does not match configured explicit path '"
            + NarrowPath(configured_module_path) + "'";
          return false;
        }
        return BindCapturerModuleUnlocked(
          module, "bootstrapped PIX GPU capturer");
      }
      status_message_
        = "PIX explicit-path bootstrap did not load WinPixGpuCapturer.dll "
          "before D3D12 startup";
      return false;
    }
    }

    status_message_ = "unsupported PIX initialization mode";
    return false;
  }

  auto BindCapturerModuleUnlocked(HMODULE module, const std::string_view source)
    -> bool
  {
    if (module == nullptr) {
      status_message_ = "PIX GPU capturer module handle is null";
      return false;
    }

    module_handle_ = module;
    resolved_module_path_ = ResolveModulePath(module);
    status_message_ = std::string(source) + " ready";

    LOG_F(INFO,
      "PIX frame capture controller ready: module='{}' markers_available={} "
      "gpu_capture_available={} timing_capture_available={} "
      "pix_ui_available={}",
      resolved_module_path_, IsPixMarkersBuildAvailable(),
      IsPixGpuCaptureDiscoveryAvailable(),
      IsPixTimingCaptureDiscoveryAvailable(), IsPixUiAvailable());

    if (last_target_window_ != nullptr && !ApplyTargetWindowUnlocked()) {
      LOG_F(WARNING, "PIX target window setup failed during initialization: {}",
        status_message_);
    }

    return true;
  }

  [[nodiscard]] auto HasLoadedCapturerUnlocked() const noexcept -> bool
  {
    return module_handle_ != nullptr
      || ::GetModuleHandleW(kPixGpuCapturerModuleName) != nullptr;
  }

  [[nodiscard]] auto IsAttachedForGpuCaptureUnlocked() const noexcept -> bool
  {
    return HasLoadedCapturerUnlocked() && PIXIsAttachedForGpuCapture();
  }

  [[nodiscard]] auto IsCapturingUnlocked() const noexcept -> bool
  {
    if (!HasLoadedCapturerUnlocked()) {
      return false;
    }
    const auto capture_state = PIXGetCaptureState();
    return (capture_state & kGpuCaptureFlag) != 0U || manual_capture_active_;
  }

  auto ApplyTargetWindowUnlocked() -> bool
  {
    if (!HasLoadedCapturerUnlocked() || last_target_window_ == nullptr) {
      return false;
    }

    const auto hr = PIXSetTargetWindow(last_target_window_);
    if (FAILED(hr)) {
      status_message_ = HResultMessage("PIXSetTargetWindow", hr);
      return false;
    }

    return true;
  }

  auto RequestNextFramesCaptureUnlocked(const uint32_t frame_count,
    const std::string& action_text, const std::string_view capture_label)
    -> bool
  {
    if (frame_count == 0) {
      status_message_ = "frame count must be greater than 0";
      LOG_F(WARNING, "PIX capture request rejected: {}", status_message_);
      return false;
    }
    if (!EnsureGpuCaptureReadyUnlocked()) {
      LOG_F(WARNING, "PIX capture request rejected: {}", status_message_);
      return false;
    }
    if (IsCapturingUnlocked()) {
      status_message_ = "capture already in progress";
      LOG_F(WARNING, "PIX capture request rejected: {}", status_message_);
      return false;
    }

    if (!ApplyTargetWindowUnlocked()) {
      LOG_F(WARNING,
        "PIX capture requested without an observed target window; PIX will "
        "use its active window");
    }

    const auto capture_path = BuildCaptureFilePathUnlocked(capture_label);
    const auto hr = PIXGpuCaptureNextFrames(capture_path.c_str(), frame_count);
    if (FAILED(hr)) {
      status_message_ = HResultMessage("PIXGpuCaptureNextFrames", hr);
      LOG_F(WARNING, "PIX capture request failed: {}", status_message_);
      return false;
    }

    last_capture_file_path_ = NarrowPath(std::filesystem::path(capture_path));
    status_message_ = action_text + " -> " + last_capture_file_path_;
    LOG_F(INFO, "{}: {}", action_text, last_capture_file_path_);
    return true;
  }

  [[nodiscard]] auto BuildCaptureFilePathUnlocked(
    const std::string_view capture_label) -> std::wstring
  {
    const auto serial = ++capture_request_serial_;
    const auto label = SanitizeCaptureLabel(capture_label);

    auto template_path = config_.capture_file_template.empty()
      ? std::filesystem::path("captures") / "pix_capture"
      : std::filesystem::path(config_.capture_file_template);

    std::filesystem::path directory = template_path.parent_path();
    std::string stem = template_path.stem().string();
    if (!template_path.has_filename()) {
      directory = template_path;
      stem.clear();
    }
    if (stem.empty()) {
      stem = "pix_capture";
    }

    const auto filename = fmt::format("{}_{}_{:04}.wpix", stem, label, serial);
    auto capture_path = directory / filename;

    std::error_code ec;
    if (!capture_path.parent_path().empty()) {
      std::filesystem::create_directories(capture_path.parent_path(), ec);
      if (ec) {
        LOG_F(WARNING, "PIX could not create capture directory '{}': {}",
          capture_path.parent_path().generic_string(), ec.message());
      }
    }

    return capture_path.wstring();
  }

  [[nodiscard]] auto ResolveTargetWindow(
    const oxygen::observer_ptr<oxygen::graphics::Surface> surface) const -> HWND
  {
    if (surface == nullptr) {
      return nullptr;
    }
    if (!surface->HasComponent<oxygen::graphics::detail::WindowComponent>()) {
      return nullptr;
    }
    const auto handles
      = surface->GetComponent<oxygen::graphics::detail::WindowComponent>()
          .Native();
    return static_cast<HWND>(handles.window_handle);
  }

  oxygen::FrameCaptureConfig config_;
  HMODULE module_handle_ { nullptr };
  bool manual_capture_active_ { false };
  std::string resolved_module_path_;
  std::string status_message_;
  std::string last_capture_file_path_;
  mutable std::mutex mutex_;
  HWND last_target_window_ { nullptr };
  //! How many frames come before the first one to capture.
  oxygen::frame::Count scheduled_capture_from_frame_ { 0 };
  uint32_t scheduled_capture_frame_count_ { 0 };
  uint64_t capture_request_serial_ { 0 };
};

#else

class PixFrameCaptureController final
  : public oxygen::graphics::FrameCaptureController {
public:
  explicit PixFrameCaptureController(oxygen::FrameCaptureConfig config)
    : config_(std::move(config))
  {
    status_message_ = "PIX support unavailable in this build";
  }

  [[nodiscard]] auto GetProviderName() const noexcept
    -> std::string_view override
  {
    return "PIX";
  }

  [[nodiscard]] auto IsAvailable() const noexcept -> bool override
  {
    return false;
  }

  [[nodiscard]] auto IsCapturing() const noexcept -> bool override
  {
    return false;
  }

  [[nodiscard]] auto GetSupportedFeatures() const noexcept
    -> oxygen::graphics::FrameCaptureFeature override
  {
    return kPixSupportedFeatures;
  }

  [[nodiscard]] auto DescribeState() const -> std::string override
  {
    std::ostringstream out;
    out << "provider=PIX"
        << " configured=true"
        << " markers_available="
        << (IsPixMarkersBuildAvailable() ? "true" : "false")
        << " gpu_capture_available="
        << (IsPixGpuCaptureDiscoveryAvailable() ? "true" : "false")
        << " timing_capture_available="
        << (IsPixTimingCaptureDiscoveryAvailable() ? "true" : "false")
        << " pix_ui_available=" << (IsPixUiAvailable() ? "true" : "false")
        << " capturer_loaded=false"
        << " attached=false"
        << " capturing=false"
        << " capture_from_frame=" << config_.from_frame
        << " capture_frame_count=" << config_.frame_count
        << " active_target_window=false"
        << " features=" << DescribeSupportedFeatures()
        << " init_mode=" << InitModeText(config_.init_mode);
    if (!config_.module_path.empty()) {
      out << " configured_module=" << config_.module_path;
    }
    if (!PixInstallRoot().empty()) {
      out << " install_root=" << PixInstallRoot();
    }
    if (!status_message_.empty()) {
      out << " status=\"" << status_message_ << '"';
    }
    return out.str();
  }

private:
  auto DoTriggerNextFrame() -> bool override { return false; }

  auto DoStartCapture(
    oxygen::observer_ptr<oxygen::graphics::Surface> /*surface*/)
    -> bool override
  {
    return false;
  }

  auto DoEndCapture(oxygen::observer_ptr<oxygen::graphics::Surface> /*surface*/)
    -> bool override
  {
    return false;
  }

  auto DoDiscardCapture(
    oxygen::observer_ptr<oxygen::graphics::Surface> /*surface*/)
    -> bool override
  {
    return false;
  }

  auto DoSetCaptureFileTemplate(std::string_view path_template) -> bool override
  {
    config_.capture_file_template = std::string(path_template);
    return true;
  }

  auto DoLaunchReplayUI(bool /*connect_target_control*/) -> bool override
  {
    return false;
  }

  auto OnBeginFrame(oxygen::frame::SequenceNumber /*frame_number*/,
    oxygen::frame::Slot /*frame_slot*/) -> void override
  {
  }

  auto OnEndFrame(oxygen::frame::SequenceNumber /*frame_number*/,
    oxygen::frame::Slot /*frame_slot*/) -> void override
  {
  }

  auto OnPresentSurface(
    oxygen::observer_ptr<oxygen::graphics::Surface> /*surface*/)
    -> void override
  {
  }

  oxygen::FrameCaptureConfig config_;
  std::string status_message_ {};
};

#endif

} // namespace

namespace oxygen::graphics::d3d12 {

auto CreatePixFrameCaptureController(const FrameCaptureConfig& config)
  -> std::unique_ptr<graphics::FrameCaptureController>
{
  return std::make_unique<PixFrameCaptureController>(config);
}

} // namespace oxygen::graphics::d3d12
