//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <vector>

#include <Oxygen/Data/DescriptorStrings.h>
#include <Oxygen/Data/PakFormat_render.h>
#include <Oxygen/Data/api_export.h>

namespace oxygen::data {

//! What a material descriptor holds.
struct MaterialContent final {
  //! The material's record, with its name. The encoder sets the rest of the
  //! header, and the shader stages.
  pak::render::MaterialAssetDesc record {};
  //! The strings the records name by offset.
  DescriptorStringsBuilder strings;
  //! The shaders, one per stage, in ascending stage order.
  std::vector<pak::render::ShaderReferenceDesc> shaders;
};

//! Encodes `content` as the material descriptor `LoadMaterialAsset` reads.
/*!
 The one place that lays out a material: its record, whose shader stages are
 those of its shaders, then the shaders and the strings. Equal content
 encodes to equal bytes. The header records no content hash; whoever stores
 the descriptor stamps it (`StampDescriptorHash`).

 The values of the records are the producer's; the reader refuses a material
 that breaks a rule of its format.

 @throw std::invalid_argument When a shader's stage has no bit in the
   record, or the shaders are not in ascending stage order, one per stage.
 @throw std::length_error When the string table exceeds the 32 bits the
   format records it in.
*/
OXGN_DATA_NDAPI auto EncodeMaterial(const MaterialContent& content)
  -> std::vector<std::byte>;

} // namespace oxygen::data
