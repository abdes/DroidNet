//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Import/Internal/ImageDecode.cpp

#include <algorithm>
#include <cstddef>
#include <vector>

#include <Oxygen/Cooker/Import/Internal/ImageDecode.h>
#include <Oxygen/Cooker/Import/TextureImportError.h>
#include <Oxygen/Cooker/test/Support/FileIo.h>
#include <Oxygen/Cooker/test/Support/TestImages.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/TempDirTest.h>

namespace {

using oxygen::Format;
using oxygen::content::import::DecodeOptions;
using oxygen::content::import::DecodeToScratchImage;
using oxygen::content::import::ReadImageFile;
using oxygen::content::import::TextureImportError;
using oxygen::cooker::test::MakeBmp;

class ImageDecodeTest : public oxygen::testing::TempDirTest { };

NOLINT_TEST_F(ImageDecodeTest, DecodeToScratchImageFromFileLdrBmp)
{
  const auto path = TempPath("test.bmp");
  const auto bmp = MakeBmp(2U, 2U);
  oxygen::cooker::test::WriteBytes(path, bmp);
  DecodeOptions options { .force_rgba = true };

  auto result = DecodeToScratchImage(path, options);

  ASSERT_HAS_VALUE(result);
  EXPECT_EQ(result->Meta().width, 2U);
  EXPECT_EQ(result->Meta().height, 2U);
  EXPECT_EQ(result->Meta().format, Format::kRGBA8UNorm);
}

//! An image file is read whole, as its bytes.
NOLINT_TEST_F(ImageDecodeTest, ReadImageFileReadsTheWholeFile)
{
  const auto path = TempPath("image.bin");
  const auto bytes = std::vector<std::byte>(300, std::byte { 9 });
  oxygen::cooker::test::WriteBytes(path, bytes);

  const auto read = ReadImageFile(path);

  ASSERT_TRUE(read);
  EXPECT_TRUE(std::ranges::equal(read->Bytes(), bytes));
}

//! A missing image file is kFileNotFound; an empty one cannot be decoded and
//! is kFileReadFailed.
NOLINT_TEST_F(ImageDecodeTest, ReadImageFileReportsMissingAndEmptyFiles)
{
  const auto empty = TempPath("empty.bin");
  oxygen::cooker::test::WriteBytes(empty, std::vector<std::byte> {});

  const auto missing = ReadImageFile(TempPath("missing.bin"));
  const auto none = ReadImageFile(empty);

  ASSERT_FALSE(missing);
  EXPECT_EQ(missing.error(), TextureImportError::kFileNotFound);
  ASSERT_FALSE(none);
  EXPECT_EQ(none.error(), TextureImportError::kFileReadFailed);
}

} // namespace
