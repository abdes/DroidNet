//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Host/api_export.h>

namespace oxygen::host {

//! An image in memory: 8 bits each of red, green, blue and alpha, the top row
//! first, without padding between rows.
struct RgbaImage {
  static constexpr std::size_t kBytesPerPixel = 4U;

  std::vector<std::byte> bytes;
  std::uint32_t width { 0U };
  std::uint32_t height { 0U };
};

//! Encodes the image as an opaque PNG; the error says why it cannot.
/*!
 Alpha is left out: in a rendered view it holds no opacity, and a viewer would
 show it as holes.
*/
OXGN_HOST_NDAPI auto EncodePng(const RgbaImage& image)
  -> Result<std::vector<std::byte>, std::string>;

} // namespace oxygen::host
