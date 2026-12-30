//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdlib>
#include <memory>
#include <optional>
#include <utility>

#include "HeadlessEngine.h"

#include <Oxygen/Config/EngineConfig.h>
#include <Oxygen/Config/PathFinder.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Engine/AsyncEngine.h>
#include <Oxygen/Platform/Platform.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/TestPathFinder.h>

namespace oxygen::engine::test {

//! A test with an engine that runs real frames without a screen.
class EngineLoopTest : public ::testing::Test {
protected:
  void SetUp() override { headless_.emplace(); }

  void TearDown() override { headless_.reset(); }

  //! Adds a module that the next `Run` registers after the input system.
  auto AddModule(std::unique_ptr<EngineModule> module) -> void
  {
    headless_->AddModule(std::move(module));
  }

  //! Runs the engine until it has done `config.frame_count` frames.
  auto Run(const EngineConfig& config,
    PathFinder path_finder = oxygen::testing::MakeTestPathFinder()) -> void
  {
    ASSERT_EQ(headless_->Run(config, std::move(path_finder)), EXIT_SUCCESS);
  }

  [[nodiscard]] auto Engine() const -> AsyncEngine&
  {
    return headless_->Engine();
  }

  [[nodiscard]] auto GetPlatform() const -> Platform&
  {
    return headless_->GetPlatform();
  }

  //! Destroys the engine, as a host does after `Run` has thrown.
  auto DestroyEngine() -> void { headless_->DestroyEngine(); }

private:
  std::optional<HeadlessEngine> headless_;
};

} // namespace oxygen::engine::test
