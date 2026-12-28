//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <Oxygen/Config/EngineConfig.h>
#include <Oxygen/Testing/GTest.h>

namespace {

//! A frame can use every step it is allowed, and keeps no time beyond them.
NOLINT_TEST(EngineConfigTest, TheDefaultTimeLimitIsAsLongAsTheSteps)
{
  const oxygen::TimingConfig timing;

  EXPECT_EQ(timing.max_accumulator.get(),
    timing.fixed_delta.get() * timing.max_substeps);
}

} // namespace
