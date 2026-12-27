//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <optional>
#include <span>
#include <stdexcept>

#include <Oxygen/Content/ContentLoadError.h>
#include <Oxygen/Content/LoaderContext.h>
#include <Oxygen/Content/Loaders/MaterialLoader.h>
#include <Oxygen/Cooker/testing/DescriptorDefects.h>
#include <Oxygen/Cooker/testing/MaterialBuilder.h>
#include <Oxygen/Cooker/testing/ProductLoad.h>
#include <Oxygen/Cooker/testing/ProductRefusal.h>
#include <Oxygen/Core/Meta/Data/ResourceIndex.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/CookedFormatError.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/PakFormat_render.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::content::ContentLoadFailure;
using oxygen::content::LoaderContext;
using oxygen::content::loaders::LoadMaterialAsset;
using oxygen::cooker::testing::BuildRefusal;
using oxygen::cooker::testing::DescriptorDefects;
using oxygen::cooker::testing::DescriptorRefused;
using oxygen::cooker::testing::LoadDescriptor;
using oxygen::cooker::testing::MaterialBuilder;
using oxygen::cooker::testing::detail::CheckWithLoader;
using oxygen::data::CookedDefect;
namespace data = oxygen::data;

using Code = DescriptorRefused::Code;

//! The code `CheckWithLoader` refuses the material `bytes` with; none when it
//! accepts them with `references`.
auto MaterialCheck(const std::span<const std::byte> bytes,
  const data::AssetReferences& references) -> std::optional<Code>
{
  return BuildRefusal([bytes, &references] -> void {
    CheckWithLoader("material", bytes, references, LoadMaterialAsset);
  });
}

//! A material that binds one texture.
auto TexturedMaterial() -> MaterialBuilder
{
  auto wood = MaterialBuilder { "Wood" };
  wood.Texture(&data::pak::render::MaterialAssetDesc::base_color_texture,
    oxygen::ResourceIndexT { 1U });
  return wood;
}

NOLINT_TEST(ProductLoadTest, LoadDescriptorReturnsWhatTheLoaderReads)
{
  const auto wood = TexturedMaterial();

  const auto read
    = LoadDescriptor(wood.Bytes(), wood.References(), LoadMaterialAsset);

  EXPECT_EQ(read->GetAssetName(), "Wood");
}

//! A product loader's refusal keeps the loader's reason, of the descriptor as
//! of its references: here a binding the material does not use.
NOLINT_TEST(ProductLoadTest, CheckGivesTheProductLoadersReason)
{
  const auto plain = MaterialBuilder { "Plain" };
  auto newer = plain.Bytes();
  DescriptorDefects::SetVersion(newer, 0xFFU);

  EXPECT_EQ(MaterialCheck(plain.Bytes(), plain.References()), std::nullopt);
  EXPECT_EQ(MaterialCheck(newer, plain.References()),
    Code(CookedDefect::kUnsupportedVersion));
  EXPECT_EQ(MaterialCheck(plain.Bytes(), TexturedMaterial().References()),
    Code(CookedDefect::kInvalidReference));
}

//! What a loader throws decides what the check throws: the code of a defect or
//! of a rule of the engine, and no code for an exception without one.
NOLINT_TEST(ProductLoadTest, CheckKeepsWhateverCodeTheLoaderThrows)
{
  const auto check = [](const auto& load) -> std::optional<Code> {
    return BuildRefusal(
      [&load] -> void { CheckWithLoader("stub", {}, {}, load); });
  };

  EXPECT_EQ(check([](const LoaderContext&) -> int { return 0; }), std::nullopt);
  EXPECT_EQ(check([](const LoaderContext&) -> int {
    throw data::CookedFormatError(CookedDefect::kOverlap, "stub");
  }),
    Code(CookedDefect::kOverlap));
  EXPECT_EQ(check([](const LoaderContext&) -> int {
    throw oxygen::content::ContentLoadError(
      ContentLoadFailure::kBindingFailed, "stub");
  }),
    Code(ContentLoadFailure::kBindingFailed));
  EXPECT_THROW(static_cast<void>(check([](const LoaderContext&) -> int {
    throw std::runtime_error("stub");
  })),
    std::logic_error);
}

} // namespace
