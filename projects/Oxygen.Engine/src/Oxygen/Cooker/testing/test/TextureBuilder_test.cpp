//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <stdexcept>

#include <Oxygen/Cooker/testing/TextureBuilder.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::TextureType;
using oxygen::cooker::testing::TextureBuilder;

//! A texture the loader refuses is refused where its payload is built.
NOLINT_TEST(TextureBuilderTest, RefusesTexturesTheLoaderRefuses)
{
  const auto cube = TextureBuilder {}
                      .Type(TextureType::kTextureCube)
                      .Size({ .width = 4U, .height = 4U });
  const auto empty = TextureBuilder {}.Size({ .width = 0U, .height = 4U });
  const auto without_mips = TextureBuilder {}.Mips(0U);

  EXPECT_THROW(static_cast<void>(cube.Payload()), std::logic_error);
  EXPECT_THROW(static_cast<void>(empty.Payload()), std::logic_error);
  EXPECT_THROW(static_cast<void>(without_mips.Payload()), std::logic_error);
}

} // namespace
