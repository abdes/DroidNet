//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <string>

#include <Oxygen/Base/Platforms.h>
#include <Oxygen/Testing/LoadedModule.h>

#ifdef OXYGEN_WINDOWS
#  include <windows.h> // IWYU pragma: keep
#else
#  include <dlfcn.h>
#endif

using oxygen::testing::LoadedModule;

#ifdef OXYGEN_WINDOWS

LoadedModule::LoadedModule(const std::string& path)
  : handle_(LoadLibraryA(path.c_str()))
{
}

LoadedModule::~LoadedModule()
{
  if (handle_ != nullptr) {
    FreeLibrary(static_cast<HMODULE>(handle_));
  }
}

auto LoadedModule::AddressOf(const char* name) const -> void*
{
  // NOLINTNEXTLINE(*-reinterpret-cast): the system gives a function.
  return reinterpret_cast<void*>(
    GetProcAddress(static_cast<HMODULE>(handle_), name));
}

#else

LoadedModule::LoadedModule(const std::string& path)
  : handle_(dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL))
{
}

LoadedModule::~LoadedModule()
{
  if (handle_ != nullptr) {
    dlclose(handle_);
  }
}

auto LoadedModule::AddressOf(const char* name) const -> void*
{
  return dlsym(handle_, name);
}

#endif
