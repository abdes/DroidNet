//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include <Oxygen/Cooker/Import/TexturePackingPolicy.h>
#include <Oxygen/Cooker/api_export.h>
#include <Oxygen/Data/PakFormat_render.h>

namespace oxygen::content::import {

//! An encoded texture payload and the subresource layouts it records.
struct EncodedTexturePayload final {
  std::vector<std::byte> bytes;
  std::vector<data::pak::render::SubresourceLayout> layouts;
};

//! Encodes a texture's packed subresources as the payload `TextureResource`
//! reads.
/*!
 The one place that lays out a texture payload: its header, the layout of
 each subresource, and `data` at the offset `policy` aligns it to.

 @param layouts Where `data` holds each subresource, as
   `ComputeSubresourceLayouts` places them for `policy`.
 @param data The subresources, exactly as long as `layouts` cover.
 @throw std::invalid_argument When `data` is not as long as `layouts` cover.
 @throw std::length_error When the payload or a layout exceeds the 32 bits
   the format records it in, or there are more subresources than its 16 bits
   count.
*/
OXGN_COOK_NDAPI auto EncodeTexturePayload(const ITexturePackingPolicy& policy,
  std::span<const SubresourceLayout> layouts, std::span<const std::byte> data)
  -> EncodedTexturePayload;

} // namespace oxygen::content::import
