//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Config/PathFinder.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/TempDirTest.h>
#include <Oxygen/Testing/TestPathFinder.h>

namespace oxygen::console::testing {

//! A console over its own command registry.
class ConsoleTest : public ::testing::Test {
protected:
  commands::CommandRegistry registry_;
  Console console_ {
    observer_ptr { &registry_ },
    oxygen::testing::MakeTestPathFinder(),
  };
};

//! A console that saves and finds its files in a workspace of the test.
class ConsoleFilesTest : public oxygen::testing::TempDirTest {
protected:
  PathFinder path_finder_ { oxygen::testing::MakeTestPathFinder(TempDir()) };
  commands::CommandRegistry registry_;
  Console console_ { observer_ptr { &registry_ }, path_finder_ };
};

} // namespace oxygen::console::testing
