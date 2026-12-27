//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <system_error>
#include <vector>

#include <Oxygen/Cooker/testing/CookedBytes.h>
#include <Oxygen/Cooker/testing/CookedPak.h>
#include <Oxygen/Cooker/testing/LooseCookedRoot.h>
#include <Oxygen/Cooker/testing/MaterialBuilder.h>
#include <Oxygen/Cooker/testing/MemoryFileSystem.h>
#include <Oxygen/Cooker/testing/PackedPak.h>
#include <Oxygen/Cooker/testing/TextureBuilder.h>
#include <Oxygen/Core/Meta/Data/ResourceIndex.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/BufferResource.h>
#include <Oxygen/Data/CookedFormatError.h>
#include <Oxygen/Data/PakFormat_render.h>
#include <Oxygen/Data/TextureResource.h>
#include <Oxygen/Serio/Testing/TestBytes.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::ResourceIndexT;
using oxygen::cooker::testing::CookedBytes;
using oxygen::cooker::testing::CookedPak;
using oxygen::cooker::testing::LooseCookedRoot;
using oxygen::cooker::testing::MaterialBuilder;
using oxygen::cooker::testing::MemoryFileSystem;
using oxygen::cooker::testing::PackedPak;
using oxygen::cooker::testing::TextureBuilder;
using oxygen::data::BufferResource;
using oxygen::data::CookedDefect;
using oxygen::data::ResourceKind;
using oxygen::data::TextureResource;
using oxygen::data::pak::render::MaterialAssetDesc;
using oxygen::serio::testing::BytesEqual;
namespace data = oxygen::data;

constexpr auto kMaterialPath = "/Game/Materials/Wood.omat";

//! A pak of a material that binds a texture, and what went into it.
class PackedPakTest : public ::testing::Test {
protected:
  PackedPakTest()
  {
    auto game = LooseCookedRoot { "Game" };
    const auto texture = TextureBuilder {}.Size({ .width = 4U, .height = 4U });
    texture_payload_ = texture.Payload();
    auto wood = MaterialBuilder { "Wood" };
    wood.Texture(
      &MaterialAssetDesc::base_color_texture, game.AddTexture(texture));
    descriptor_ = wood.Bytes();
    key_ = game.Material("Materials/Wood.omat", wood);
    bytes_ = CookedPak { game }.Encode();
  }

  std::vector<std::byte> bytes_;
  std::vector<std::byte> descriptor_;
  std::vector<std::byte> texture_payload_;
  data::AssetKey key_;
};

//! The descriptor of an asset is the one its root holds, read whole or as a
//! record.
NOLINT_TEST_F(PackedPakTest, DescriptorIsTheRootsDescriptor)
{
  const auto pak = PackedPak { bytes_ };

  EXPECT_THAT(pak.Bytes(), BytesEqual(bytes_));
  EXPECT_EQ(pak.Pak().ResolveAssetKeyByVirtualPath(kMaterialPath), key_);
  EXPECT_THAT(pak.Descriptor(key_), BytesEqual(descriptor_));
  EXPECT_EQ(pak.DescriptorRecord<MaterialAssetDesc>(key_).header.version,
    data::pak::render::kMaterialAssetVersion);
}

//! A reference of an asset resolves to the row that holds its payload.
NOLINT_TEST_F(PackedPakTest, ReferenceLeadsToItsPayload)
{
  const auto pak = PackedPak { bytes_ };
  const auto material = pak.DescriptorRecord<MaterialAssetDesc>(key_);

  const auto row
    = pak.Resolve(key_, material.base_color_texture, ResourceKind::kTexture);

  ASSERT_HAS_VALUE(row);
  EXPECT_EQ(pak.ResourceDesc<TextureResource>(*row).width, 4U);
  EXPECT_THAT(pak.Payload<TextureResource>(*row), BytesEqual(texture_payload_));
  EXPECT_EQ(pak.Resolve(key_, material.normal_texture, ResourceKind::kTexture),
    std::nullopt);
}

//! Reading what the pak does not hold throws, so a test needs no check of its
//! own: an asset, a row, a table, a record past its bytes, and a reference of
//! another kind.
NOLINT_TEST_F(PackedPakTest, AbsentContentThrows)
{
  const auto pak = PackedPak { bytes_ };
  const auto absent = data::AssetKey::FromVirtualPath("/Game/Absent.omat");
  const auto material = pak.DescriptorRecord<MaterialAssetDesc>(key_);
  constexpr auto kPastTheTable = ResourceIndexT { 99U };

  EXPECT_THROW(static_cast<void>(pak.Descriptor(absent)), std::out_of_range);
  EXPECT_THROW(
    static_cast<void>(pak.ResourceDesc<TextureResource>(kPastTheTable)),
    std::out_of_range);
  EXPECT_THROW(
    static_cast<void>(pak.Payload<BufferResource>(ResourceIndexT { 1U })),
    std::out_of_range);
  EXPECT_THROW(static_cast<void>(pak.DescriptorRecord<MaterialAssetDesc>(
                 key_, descriptor_.size())),
    std::out_of_range);
  EXPECT_THROW(static_cast<void>(pak.Resolve(
                 key_, material.base_color_texture, ResourceKind::kBuffer)),
    std::runtime_error);
}

//! The defect `open` refuses a pak with; none when it opens.
auto OpenRefusal(const auto& open) -> std::optional<CookedDefect>
{
  try {
    static_cast<void>(open());
  } catch (const data::CookedFormatError& refused) {
    return refused.Defect();
  }
  return std::nullopt;
}

//! Opening checks the format and then the CRC, from bytes as from a storage.
NOLINT_TEST_F(PackedPakTest, OpeningChecksTheFormatAndTheCrc)
{
  auto newer = bytes_;
  CookedBytes::SetPakVersion(newer, 0xFFFFU);
  auto corrupt = bytes_;
  CookedBytes::CorruptCrc(corrupt);
  auto storage = MemoryFileSystem {};
  const auto from_storage
    = [&storage](const std::vector<std::byte>& bytes) -> auto {
    const auto path = std::filesystem::path("/paks/game.pak");
    storage.AddFile(path, bytes);
    return OpenRefusal(
      [&storage, &path] -> auto { return PackedPak { storage, path }; });
  };
  const auto from_bytes = [](const std::vector<std::byte>& bytes) -> auto {
    return OpenRefusal([&bytes] -> auto { return PackedPak { bytes }; });
  };

  EXPECT_EQ(from_bytes(bytes_), std::nullopt);
  EXPECT_EQ(from_bytes(newer), CookedDefect::kUnsupportedVersion);
  EXPECT_EQ(from_bytes(corrupt), CookedDefect::kDigestMismatch);
  EXPECT_EQ(from_storage(bytes_), std::nullopt);
  EXPECT_EQ(from_storage(newer), CookedDefect::kUnsupportedVersion);
  EXPECT_EQ(from_storage(corrupt), CookedDefect::kDigestMismatch);
}

//! A pak its storage does not hold gives the storage's error.
NOLINT_TEST(PackedPakStorageTest, MissingPakIsTheStoragesError)
{
  const auto storage = MemoryFileSystem {};

  try {
    static_cast<void>(PackedPak { storage, "/paks/absent.pak" });
    ADD_FAILURE() << "an absent pak opened";
  } catch (const std::system_error& error) {
    EXPECT_EQ(error.code(), std::errc::no_such_file_or_directory);
  }
}

} // namespace
