//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <chrono>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <span>
#include <string>
#include <system_error>

#include <fmt/chrono.h> // IWYU pragma: keep
#include <fmt/format.h>
#include <nlohmann/json.hpp>

#ifdef _WIN32
#  include <process.h>
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h> // IWYU pragma: keep
#else
#  include <cerrno>
#  include <csignal>

#  include <unistd.h>
#endif

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Control/Internal/DiscoveryFile.h>
#include <Oxygen/Serio/AtomicFile.h>

namespace oxygen::control::internal {

namespace {

  //! True while process `pid` exists.
  auto IsProcessRunning(const std::int64_t pid) -> bool
  {
#ifdef _WIN32
    auto* const process
      = OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(pid));
    if (process == nullptr) {
      // Access denied still means the process exists.
      return GetLastError() == ERROR_ACCESS_DENIED;
    }
    const bool running = WaitForSingleObject(process, 0) == WAIT_TIMEOUT;
    CloseHandle(process);
    return running;
#else
    return kill(static_cast<pid_t>(pid), 0) == 0 || errno == EPERM;
#endif
  }

  //! Removes the discovery files of processes that no longer run; a killed
  //! application never deletes its own.
  auto RemoveStaleDiscoveryFiles(const std::filesystem::path& folder) -> void
  {
    auto error = std::error_code {};
    for (const auto& entry :
      std::filesystem::directory_iterator(folder, error)) {
      const auto& path = entry.path();
      if (path.extension() != ".json") {
        continue;
      }
      auto pid = std::int64_t { 0 };
      try {
        pid = std::stoll(path.stem().string());
      } catch (const std::exception&) {
        continue;
      }
      if (pid != DiscoveryFile::ProcessId() && !IsProcessRunning(pid)) {
        auto removed = std::error_code {};
        if (std::filesystem::remove(path, removed)) {
          LOG_F(INFO, "control server: removed the stale discovery file '{}'",
            path.string());
        }
      }
    }
  }

  //! Current UTC time as ISO 8601.
  auto UtcNow() -> std::string
  {
    return fmt::format("{:%Y-%m-%dT%H:%M:%SZ}",
      std::chrono::floor<std::chrono::seconds>(
        std::chrono::system_clock::now()));
  }

} // namespace

DiscoveryFile::~DiscoveryFile()
{
  if (!path_.empty()) {
    auto error = std::error_code {};
    std::filesystem::remove(path_, error);
  }
}

auto DiscoveryFile::ProcessId() -> std::int64_t
{
#ifdef _WIN32
  return _getpid();
#else
  return getpid();
#endif
}

auto DiscoveryFile::Publish(
  const std::filesystem::path& folder, const Contents& contents) -> void
{
  std::filesystem::create_directories(folder);
  // The token is for this user only. On Windows, the folder of the user says so
  // already.
  std::filesystem::permissions(folder, std::filesystem::perms::owner_all);
  RemoveStaleDiscoveryFiles(folder);

  const auto path = folder / fmt::format("{}.json", ProcessId());
  const auto text = nlohmann::json {
    { "protocol", kProtocolVersion },
    { "pid", ProcessId() },
    { "application", contents.application },
    { "name", contents.name },
    { "workspace", contents.workspace.string() },
    { "started", UtcNow() },
    { "command_line", loguru::arguments() },
    { "port", contents.port },
    { "token", contents.token },
  }.dump(2);
  if (const auto written
    = serio::WriteFileAtomically(path, std::as_bytes(std::span(text)));
    !written.has_value()) {
    LOG_F(ERROR, "control server cannot publish its discovery file '{}': {}",
      path.string(), written.error().message());
    throw std::system_error(
      written.error(), fmt::format("cannot publish '{}'", path.string()));
  }
  path_ = path;
}

} // namespace oxygen::control::internal
