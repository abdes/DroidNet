//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <Oxygen/Config/GraphicsConfig.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::AreGraphicsToolingOptionsMutuallyExclusive;

//! A backend refuses the debug layer together with Aftermath.
NOLINT_TEST(GraphicsConfigTest, TheDefaultsDoNotAskForTwoTools)
{
  const oxygen::GraphicsConfig config;

  EXPECT_TRUE(AreGraphicsToolingOptionsMutuallyExclusive(
    config.enable_debug_layer, config.enable_aftermath));
}

} // namespace
