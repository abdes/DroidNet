//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <memory>
#include <string>
#include <vector>

#include <Oxygen/Clap/Option.h>

namespace oxygen::content::import::tool {

//! The `--cooked-context-root` option of a single import command.
/*!
 Each value names a cooked source (a loose cooked root or a pak file) that
 resolves the job's references beneath its own cooked root. The option appends
 it to `roots`, absolute against the working directory, so the values keep
 their command-line order: lowest priority first.
*/
[[nodiscard]] auto BuildCookedContextRootOption(std::vector<std::string>& roots)
  -> std::shared_ptr<clap::Option>;

} // namespace oxygen::content::import::tool
