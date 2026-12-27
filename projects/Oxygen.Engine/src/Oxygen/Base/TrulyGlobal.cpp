//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/Platforms.h>
#include <Oxygen/Base/TrulyGlobal.h>

#ifdef OXYGEN_WINDOWS
// clang-format off
#  include <windows.h> // IWYU pragma: keep (it has to come before psapi.h)
#  include <psapi.h>
// clang-format on
#  include <Oxygen/Base/StringUtils.h>
#else
#  include <algorithm>

#  include <dlfcn.h>
#  ifdef OXYGEN_APPLE
#    include <mach-o/dyld.h>
#  else
#    include <link.h>
#  endif
#endif

using oxygen::GlobalDeclaration;
using oxygen::GlobalEntry;
using oxygen::GlobalEntryFunction;

namespace {

[[noreturn]] auto Stop(const std::string_view why,
  const GlobalDeclaration& what, const std::string_view first,
  const std::string_view second) -> void
{
  ABORT_F("{}: {}: `{}` and `{}`", what.entry_name, why, first, second);
}

// NOLINTBEGIN(*-reinterpret-cast): it is how a system names what it has loaded.

#ifdef OXYGEN_WINDOWS

auto ModuleOf(const GlobalEntry* const entry, const DWORD flag) -> HMODULE
{
  HMODULE module { nullptr };
  if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | flag,
        reinterpret_cast<LPCWSTR>(entry), &module)
    == 0) {
    return nullptr;
  }
  return module;
}

auto PathOf(const GlobalEntry* const entry) -> std::string
{
  constexpr std::size_t kLongestPath = 32'768;
  std::wstring path(kLongestPath, L'\0');
  auto* const module
    = ModuleOf(entry, GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT);
  path.resize(
    GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size())));
  std::string utf8_path;
  oxygen::string_utils::WideToUtf8(path, utf8_path);
  return utf8_path;
}

auto KeepLoaded(const GlobalEntry* const entry) -> bool
{
  return ModuleOf(entry, GET_MODULE_HANDLE_EX_FLAG_PIN) != nullptr;
}

auto LoadedModules() -> std::vector<HMODULE>
{
  constexpr std::size_t kUsualCount = 256;
  constexpr std::size_t kSpare = 16; // others may be loading meanwhile
  std::vector<HMODULE> modules(kUsualCount);
  for (;;) {
    const auto bytes = static_cast<DWORD>(modules.size() * sizeof(HMODULE));
    DWORD needed { 0 };
    if (EnumProcessModules(GetCurrentProcess(), modules.data(), bytes, &needed)
      == 0) {
      return {};
    }
    const auto count = needed / sizeof(HMODULE);
    if (count <= modules.size()) {
      modules.resize(count);
      return modules;
    }
    modules.resize(count + kSpare);
  }
}

//! The program first, and then the libraries, in the order they were loaded.
auto FindEntries(const char* const name) -> std::vector<const GlobalEntry*>
{
  std::vector<const GlobalEntry*> entries;
  for (auto* const module : LoadedModules()) {
    // If the module has not begun yet, this lets it begin.
    if (const auto address = GetProcAddress(module, name)) {
      const auto entry = reinterpret_cast<GlobalEntryFunction>(address);
      entries.push_back(entry());
    }
  }
  return entries;
}

#else

auto PathOf(const GlobalEntry* const entry) -> std::string
{
  Dl_info info {};
  dladdr(entry, &info);
  return info.dli_fname != nullptr ? info.dli_fname : "";
}

auto KeepLoaded(const GlobalEntry* const entry) -> bool
{
  // Never closed. It fails for the program itself, which stays anyway.
  dlopen(PathOf(entry).c_str(), RTLD_LAZY | RTLD_NOLOAD | RTLD_NODELETE);
  return true;
}

auto LoadedLibraries() -> std::vector<std::string>
{
  std::vector<std::string> libraries;
#  ifdef OXYGEN_APPLE
  for (std::uint32_t i = 0; i < _dyld_image_count(); ++i) {
    libraries.emplace_back(_dyld_get_image_name(i));
  }
#  else
  // Nothing may be loaded in here, so it only takes the names.
  dl_iterate_phdr(
    [](dl_phdr_info* info, std::size_t /*size*/, void* data) -> int {
      if (info->dlpi_name != nullptr && *info->dlpi_name != '\0') {
        static_cast<std::vector<std::string>*>(data)->emplace_back(
          info->dlpi_name);
      }
      return 0;
    },
    &libraries);
#  endif
  return libraries;
}

//! The program first, and then the libraries, in the order they were loaded.
auto FindEntries(const char* const name) -> std::vector<const GlobalEntry*>
{
  std::vector<const GlobalEntry*> entries;
  const auto look_into = [&](const char* const library) -> void {
    auto* const handle = dlopen(library, RTLD_LAZY | RTLD_NOLOAD);
    if (handle == nullptr) {
      return;
    }
    // This also finds what the libraries have that this one needs.
    if (auto* const address = dlsym(handle, name)) {
      const auto* const entry
        = reinterpret_cast<GlobalEntryFunction>(address)();
      if (std::ranges::find(entries, entry) == entries.end()) {
        entries.push_back(entry);
      }
    }
    dlclose(handle);
  };
  look_into(nullptr);
  for (const auto& library : LoadedLibraries()) {
    look_into(library.c_str());
  }
  return entries;
}

#endif

// NOLINTEND(*-reinterpret-cast)

auto BuiltAlike(const GlobalEntry& left, const GlobalEntry& right) -> bool
{
  return left.version == right.version && left.size == right.size
    && left.debug_level == right.debug_level;
}

} // namespace

auto oxygen::detail::FindGlobalInstance(
  const GlobalDeclaration& declaration, const OtherCopies others) -> void*
{
  const auto* const own = declaration.own_entry;
  const auto entries = FindEntries(declaration.entry_name);

  auto own_is_visible = false;
  for (const auto* const entry : entries) {
    own_is_visible = own_is_visible || entry == own;
    if (others == OtherCopies::kRefuse && entry != own) {
      Stop("there is a second copy of its code in the program", declaration,
        PathOf(own), PathOf(entry));
    }
  }
  if (!own_is_visible) {
    // Other copies would not find this one either, and make a second object.
    Stop("the module does not export this name", declaration, PathOf(own),
      "a program has to be linked with --export-dynamic");
  }

  const auto* const first = entries.front();
  if (!BuiltAlike(*first, *own)) {
    Stop("two copies of its code were not built alike", declaration,
      PathOf(first), PathOf(own));
  }
  if (!KeepLoaded(first)) {
    Stop("the module with the object cannot be kept loaded", declaration,
      PathOf(first), PathOf(own));
  }
  return first->instance();
}
