//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <string>

#include <Oxygen/Base/Macros.h>

namespace oxygen::testing {

//! A module that a test loads while it runs, for as long as this object lives.
/*!
 ```cpp
 const LoadedModule plugin(PATH_FROM_CMAKE);
 ASSERT_TRUE(plugin.IsLoaded());
 const auto answer = plugin.Get<int()>("Answer");
 ```
*/
class LoadedModule final {
public:
  explicit LoadedModule(const std::string& path);

  ~LoadedModule();

  OXYGEN_MAKE_NON_COPYABLE(LoadedModule)
  OXYGEN_MAKE_NON_MOVABLE(LoadedModule)

  [[nodiscard]] auto IsLoaded() const noexcept -> bool
  {
    return handle_ != nullptr;
  }

  //! The function with this C name, or null when the module has none.
  template <typename Function>
  [[nodiscard]] auto Get(const char* name) const -> Function*
  {
    // NOLINTNEXTLINE(*-reinterpret-cast): a system only gives an address.
    return reinterpret_cast<Function*>(AddressOf(name));
  }

private:
  [[nodiscard]] auto AddressOf(const char* name) const -> void*;

  void* handle_ { nullptr };
};

} // namespace oxygen::testing
