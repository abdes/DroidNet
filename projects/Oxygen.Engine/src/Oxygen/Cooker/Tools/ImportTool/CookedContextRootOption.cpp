//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include <Oxygen/Clap/Fluent/DSL.h>
#include <Oxygen/Clap/Option.h>
#include <Oxygen/Cooker/Tools/ImportTool/CookedContextRootOption.h>

namespace oxygen::content::import::tool {

auto BuildCookedContextRootOption(std::vector<std::string>& roots)
  -> std::shared_ptr<clap::Option>
{
  return clap::Option::WithKey("cooked-context-root")
    .About("Add a cooked source (loose cooked root or pak file) that "
           "resolves references beneath the cooked root; repeat for several, "
           "lowest priority first")
    .Long("cooked-context-root")
    .WithValue<std::filesystem::path>()
    .UserFriendlyName("PATH")
    .Repeatable()
    .CallOnEachValue([&roots](const std::filesystem::path& path) -> void {
      roots.push_back(
        std::filesystem::absolute(path).lexically_normal().string());
    })
    .Build();
}

} // namespace oxygen::content::import::tool
