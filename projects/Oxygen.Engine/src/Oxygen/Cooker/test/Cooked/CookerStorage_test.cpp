//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Cooked/CookerStorage.cpp (ReadWholeFile, HoldsWholeFile)

#include <cstddef>
#include <span>
#include <string>
#include <string_view>

#include <Oxygen/Cooker/Cooked/CookerStorage.h>
#include <Oxygen/Cooker/testing/MemoryFileSystem.h>
#include <Oxygen/Serio/Error.h>
#include <Oxygen/Serio/Types.h>
#include <Oxygen/Testing/GTest.h>

namespace {

namespace cooked = oxygen::content::cooked;
namespace serio = oxygen::serio;

constexpr auto kLimit = serio::ByteCount { 64 };

//! The bytes of `text`.
auto BytesOf(const std::string_view text) -> std::span<const std::byte>
{
  return std::as_bytes(std::span(text));
}

//! A file exactly at the limit is read whole.
NOLINT_TEST(CookerStorageTest, ReadWholeFileReadsAFileAtTheLimit)
{
  auto storage = oxygen::cooker::testing::MemoryFileSystem {};
  storage.AddFile("root/at.bin", std::string(kLimit.get(), 'a'));

  const auto bytes = cooked::ReadWholeFile(storage, "root/at.bin", kLimit);

  ASSERT_HAS_VALUE(bytes);
  EXPECT_EQ(bytes->size(), kLimit.get());
}

//! A file one byte past the limit is refused, not clipped.
NOLINT_TEST(CookerStorageTest, ReadWholeFileRefusesAFilePastTheLimit)
{
  auto storage = oxygen::cooker::testing::MemoryFileSystem {};
  storage.AddFile("root/past.bin", std::string(kLimit.get() + 1U, 'a'));

  const auto bytes = cooked::ReadWholeFile(storage, "root/past.bin", kLimit);

  ASSERT_FALSE(bytes);
  EXPECT_EQ(bytes.error(), serio::Error::kTooLarge);
}

//! A file holds bytes only when it has them all: one of the same size with
//! other bytes, as a damaged file has, does not, nor does a missing file.
NOLINT_TEST(CookerStorageTest, HoldsWholeFileComparesTheBytes)
{
  auto storage = oxygen::cooker::testing::MemoryFileSystem {};
  storage.AddFile("root/intact.bin", "content");
  storage.AddFile("root/damaged.bin", "contenu");

  EXPECT_TRUE(
    cooked::HoldsWholeFile(storage, "root/intact.bin", BytesOf("content")));
  EXPECT_FALSE(
    cooked::HoldsWholeFile(storage, "root/damaged.bin", BytesOf("content")));
  EXPECT_FALSE(
    cooked::HoldsWholeFile(storage, "root/intact.bin", BytesOf("contents")));
  EXPECT_FALSE(
    cooked::HoldsWholeFile(storage, "root/missing.bin", BytesOf("content")));
}

} // namespace
