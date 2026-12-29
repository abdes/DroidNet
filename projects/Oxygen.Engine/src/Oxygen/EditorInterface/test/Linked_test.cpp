//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <memory>

#include <Oxygen/EditorInterface/Api.h>
#include <Oxygen/EditorInterface/EditorEngineConfig.h>
#include <Oxygen/EditorInterface/EngineContext.h>
#include <Oxygen/Testing/GTest.h>

using namespace oxygen::engine::interop;

namespace {

NOLINT_TEST(LinkedEditorApiTest, StopWithoutContextIsHarmless)
{
  EXPECT_NO_THROW(StopEngine(nullptr));
}

NOLINT_TEST(LinkedEditorApiTest, StopBeforeTheRunIsRepeatable)
{
  const auto context
    = std::shared_ptr<EngineContext>(CreateEngine(EditorEngineConfig {}));
  EXPECT_NO_THROW(StopEngine(context));
  EXPECT_NO_THROW(StopEngine(context));
}

//! Before the run there is no engine to reach, and its configuration is the one
//! it will be started with.
NOLINT_TEST(LinkedEditorApiTest, BeforeTheRunThereIsNoEngine)
{
  auto config = EditorEngineConfig {};
  config.engine.target_fps = 45U;
  const auto context = std::shared_ptr<EngineContext>(CreateEngine(config));

  EXPECT_EQ(context->AccessEngine(), nullptr);
  EXPECT_EQ(GetEngineConfig(context).target_fps, 45U);
  EXPECT_EQ(CreateCompositionSurface(context, nullptr), nullptr);
}

} // namespace
