//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

#include <Oxygen/Base/Filesystem.h>
#include <Oxygen/Base/Platforms.h>

#ifdef OXYGEN_WINDOWS
#  include <Windows.h> // IWYU pragma: keep

#  include <errhandlingapi.h>
#  include <fileapi.h>
#  include <handleapi.h>
#  include <minwindef.h>
#  include <processenv.h>
#  include <winnls.h>
#  include <winnt.h>
#else
#  include <cerrno>

#  include <fcntl.h>
#  include <unistd.h>
#endif

namespace oxygen::base {

#ifdef OXYGEN_WINDOWS
namespace {
  constexpr std::wstring_view kExtendedPrefix = LR"(\\?\)";
  constexpr std::wstring_view kDevicePrefix = LR"(\\.\)";
  constexpr std::wstring_view kUncPrefix = LR"(\\)";
  constexpr std::wstring_view kExtendedUncPrefix = LR"(\\?\UNC\)";

  auto IsExtendedUnc(const std::wstring_view path) -> bool
  {
    return path.size() >= kExtendedUncPrefix.size()
      && std::ranges::equal(path.substr(0, kExtendedUncPrefix.size()),
        kExtendedUncPrefix, [](const wchar_t lhs, const wchar_t rhs) -> bool {
          const auto upper = static_cast<wchar_t>(
            lhs >= L'a' && lhs <= L'z' ? lhs - (L'a' - L'A') : lhs);
          return upper == rhs;
        });
  }
} // namespace
#endif

auto ToNativePath(const std::filesystem::path& path) -> std::filesystem::path
{
#ifdef OXYGEN_WINDOWS
  if (path.empty()) {
    return path;
  }
  auto preferred = path;
  preferred.make_preferred();
  if (preferred.native().starts_with(kExtendedPrefix)
    || preferred.native().starts_with(kDevicePrefix)) {
    return preferred;
  }
  const auto absolute
    = std::filesystem::absolute(preferred).lexically_normal().make_preferred();
  const auto& native = absolute.native();
  if (native.starts_with(kUncPrefix)) {
    return { std::wstring(kExtendedUncPrefix)
      + native.substr(kUncPrefix.size()) };
  }
  return { std::wstring(kExtendedPrefix) + native };
#else
  return path;
#endif
}

auto ToLogicalPath(const std::filesystem::path& path) -> std::filesystem::path
{
#ifdef OXYGEN_WINDOWS
  const auto& native = path.native();
  if (IsExtendedUnc(native)) {
    return { std::wstring(kUncPrefix)
      + native.substr(kExtendedUncPrefix.size()) };
  }
  if (native.starts_with(kExtendedPrefix)) {
    const auto tail = std::wstring_view(native).substr(kExtendedPrefix.size());
    constexpr std::size_t kDriveRootLength = 3U;
    if (tail.size() >= kDriveRootLength && tail.at(1) == L':'
      && tail.at(2) == L'\\') {
      return { tail };
    }
  }
#endif
  return path;
}

auto PathIdentityKey(const std::filesystem::path& path) -> std::string
{
  if (path.empty()) {
    return {};
  }
  auto normalized = ToLogicalPath(
    std::filesystem::absolute(ToNativePath(path)).lexically_normal());
  while (!normalized.has_filename() && normalized != normalized.root_path()) {
    normalized = normalized.parent_path();
  }
#ifdef OXYGEN_WINDOWS
  const auto spelling = normalized.generic_wstring();
  if (spelling.size() > static_cast<size_t>(std::numeric_limits<int>::max())) {
    throw std::length_error("Path exceeds Windows string limits");
  }
  const auto size = static_cast<int>(spelling.size());
  const auto required = LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_UPPERCASE,
    spelling.data(), size, nullptr, 0, nullptr, nullptr, 0);
  if (required == 0) {
    throw std::system_error(static_cast<int>(GetLastError()),
      std::system_category(), "Normalize path identity");
  }
  auto folded = std::wstring(static_cast<size_t>(required), L'\0');
  if (LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_UPPERCASE, spelling.data(),
        size, folded.data(), required, nullptr, nullptr, 0)
    == 0) {
    throw std::system_error(static_cast<int>(GetLastError()),
      std::system_category(), "Normalize path identity");
  }
  normalized = folded;
#endif
  const auto encoded = normalized.generic_u8string();
  return { encoded.begin(), encoded.end() };
}

namespace {

  //! The path in an environment variable; empty when it is not set.
#ifdef OXYGEN_WINDOWS
  auto PathFromEnvironment(const wchar_t* const name) -> std::filesystem::path
  {
    constexpr auto kMaxLength = std::size_t { 32767 }; // a limit of Windows
    auto value = std::wstring(kMaxLength, L'\0');
    value.resize(GetEnvironmentVariableW(
      name, value.data(), static_cast<DWORD>(value.size())));
    return value;
  }
#else
  auto PathFromEnvironment(const char* const name) -> std::filesystem::path
  {
    // NOLINTNEXTLINE(concurrency-mt-unsafe) - nothing changes the environment
    const auto* const value = std::getenv(name);
    return value == nullptr ? std::filesystem::path {} : value;
  }
#endif

} // namespace

auto UserDataFolder() -> std::filesystem::path
{
#ifdef OXYGEN_WINDOWS
  auto folder = PathFromEnvironment(L"LOCALAPPDATA");
#else
  auto folder = PathFromEnvironment("XDG_DATA_HOME");
  if (const auto home = PathFromEnvironment("HOME");
    folder.empty() && !home.empty()) {
    folder = home / ".local" / "share";
  }
#endif
  return folder.empty() ? std::filesystem::temp_directory_path() : folder;
}

auto UserRuntimeFolder() -> std::filesystem::path
{
#ifndef OXYGEN_WINDOWS
  if (auto folder = PathFromEnvironment("XDG_RUNTIME_DIR"); !folder.empty()) {
    return folder;
  }
#endif
  return UserDataFolder();
}

auto CreateNewFile(const std::filesystem::path& path) -> std::error_code
{
#ifdef OXYGEN_WINDOWS
  const auto file = CreateFileW(ToNativePath(path).c_str(), GENERIC_WRITE, 0,
    nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) {
    return { static_cast<int>(GetLastError()), std::system_category() };
  }
  CloseHandle(file);
#else
  constexpr auto kReadWriteForUser = 0600;
  const auto file
    = open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL, kReadWriteForUser);
  if (file < 0) {
    return { errno, std::generic_category() };
  }
  close(file);
#endif
  return {};
}

} // namespace oxygen::base
