//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <memory>
#include <span>
#include <string_view>

#include <Oxygen/Scripting/Api/Generated.ScriptApi.h>
#include <Oxygen/Scripting/Api/Input/BindingPack.h>
#include <Oxygen/Scripting/Api/Input/InputBindings.h>
#include <Oxygen/Scripting/Bindings/BindingRegistry.h>
#include <Oxygen/Scripting/Bindings/Contracts/BindingDescription.h>
#include <Oxygen/Scripting/Bindings/Contracts/IScriptBindingPack.h>

namespace oxygen::scripting::bindings {

namespace {
  constexpr auto kInputNamespaces = std::to_array<BindingNamespace>({
    {
      .name = "input",
      .register_fn = RegisterInputBindings,
      .describe = DescribeInputBindings,
    },
    // The rest of the area is declared.
    kInputAreas.front(),
  });
  static_assert(kInputAreas.size() == 1U);

  class InputBindingPack final : public contracts::IScriptBindingPack {
  public:
    [[nodiscard]] auto Name() const noexcept -> std::string_view override
    {
      return "oxygen.input";
    }

    [[nodiscard]] auto Register(
      const contracts::ScriptBindingPackContext& context) const -> bool override
    {
      return RegisterBindingNamespaces(
        context.lua_state, context.runtime_env_ref, kInputNamespaces);
    }

    [[nodiscard]] auto Namespaces() const
      -> std::span<const BindingNamespace> override
    {
      return kInputNamespaces;
    }
  };
} // namespace

auto CreateInputBindingPack() -> contracts::ScriptBindingPackPtr
{
  return std::make_shared<InputBindingPack>();
}

} // namespace oxygen::scripting::bindings
