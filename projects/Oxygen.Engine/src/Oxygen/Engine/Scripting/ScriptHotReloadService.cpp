//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <atomic>
#include <chrono>
#include <filesystem>
#include <system_error>
#include <tuple>
#include <utility>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Config/PathFinder.h>
#include <Oxygen/Engine/AsyncEngine.h>
#include <Oxygen/Engine/Scripting/ScriptFileChanges.h>
#include <Oxygen/Engine/Scripting/ScriptHotReloadService.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Nursery.h>
#include <Oxygen/Platform/Platform.h>

namespace oxygen::scripting {

ScriptHotReloadService::ScriptHotReloadService(AsyncEngine& engine,
  PathFinder path_finder, ReloadCallback on_reload,
  const std::chrono::milliseconds poll_interval)
  : engine_(&engine)
  , path_finder_(std::move(path_finder))
  , on_reload_(std::move(on_reload))
  , poll_interval_(poll_interval)
{
}

auto ScriptHotReloadService::ActivateAsync(co::TaskStarted<> started)
  -> co::Co<>
{
  return co::OpenNursery(nursery_, std::move(started));
}

void ScriptHotReloadService::Run()
{
  if (nursery_ != nullptr) {
    nursery_->Start(&ScriptHotReloadService::WatchLoop, this);
  }
}

void ScriptHotReloadService::Stop()
{
  if (nursery_ != nullptr) {
    nursery_->Cancel();
  }
}

auto ScriptHotReloadService::IsRunning() const -> bool
{
  return nursery_ != nullptr;
}

auto ScriptHotReloadService::SetEnabled(const bool enabled) noexcept -> void
{
  enabled_.store(enabled, std::memory_order_release);
}

auto ScriptHotReloadService::SetPollInterval(
  const std::chrono::milliseconds interval) noexcept -> void
{
  poll_interval_.store(interval, std::memory_order_release);
}

auto ScriptHotReloadService::WatchLoop() -> co::Co<>
{
  const auto mounts = path_finder_.SourceMounts();
  if (mounts.empty()) {
    LOG_F(INFO, "no source mounts registered; service idle");
    co_return;
  }

  auto folders = std::vector<std::filesystem::path> {};
  for (const auto& [name, folder] : mounts) {
    auto error = std::error_code {};
    if (!std::filesystem::exists(folder, error)) {
      LOG_F(INFO, "source mount '{}' folder does not exist, not watched: {}",
        name, folder.generic_string());
      continue;
    }
    LOG_F(
      INFO, "starting watch on mount '{}': {}", name, folder.generic_string());
    folders.push_back(folder);
  }

  auto changes = ScriptFileChanges { std::move(folders) };
  std::ignore = changes.Look();

  while (true) {
    co_await engine_->GetPlatform().Async().SleepFor(
      poll_interval_.load(std::memory_order_acquire));

    if (!enabled_.load(std::memory_order_acquire)) {
      continue;
    }

    const auto changed = changes.Look();
    if (changed.empty() || !on_reload_) {
      continue;
    }

    // Whoever saves them may not be done yet.
    constexpr auto kUntilWritten = std::chrono::milliseconds { 100 };
    co_await engine_->GetPlatform().Async().SleepFor(kUntilWritten);
    for (const auto& path : changed) {
      LOG_F(INFO, "detected change in {}", path.generic_string());
      on_reload_(path);
    }
  }
}

} // namespace oxygen::scripting
