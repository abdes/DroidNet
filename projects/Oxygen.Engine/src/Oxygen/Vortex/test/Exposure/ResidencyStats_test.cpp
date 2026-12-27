//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/test/Exposure/Fixtures/ExposureLightingFixture.h>

namespace oxygen::vortex::testing::exposure {
namespace {

  //! It tells of all residencies and of the shapes, and what a picture needed.
  NOLINT_TEST_F(ExposureLightingGpuTest, ResidencyStatsTellWhatAPictureUses)
  {
    renderer_->RegisterCommands(observer_ptr { &fixture_commands });
    RenderSurface(false, 0.0F, 3U);
    ASSERT_FALSE(HasFatalFailure());

    const auto result = fixture_console.Execute("vtx.residency.stats");

    ASSERT_EQ(result.status, commands::ExecutionStatus::kOk);
    EXPECT_FALSE(result.output.empty());
    ASSERT_TRUE(result.data.contains("textures"));
    for (const auto* const kind :
      { "materials", "meshes", "shapes", "draws" }) {
      SCOPED_TRACE(kind);
      ASSERT_TRUE(result.data.contains(kind));
      const auto& stats = result.data.at(kind);
      EXPECT_GE(stats.at("ready"), 1);
      EXPECT_EQ(stats.at("coming"), 0);
      EXPECT_GT(stats.at("bytes"), 0);
      EXPECT_GT(stats.at("sent_bytes"), 0);
    }
    const auto& lighting = result.data.at("lighting and shadows");
    EXPECT_GT(lighting.at("bytes"), 0);
    EXPECT_GE(lighting.at("most_bytes"), lighting.at("bytes"));
    EXPECT_GE(lighting.at("limit_bytes"), lighting.at("bytes"));
  }

} // namespace
} // namespace oxygen::vortex::testing::exposure
