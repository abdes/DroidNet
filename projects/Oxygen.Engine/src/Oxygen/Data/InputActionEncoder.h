//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <vector>

#include <Oxygen/Data/DescriptorStrings.h>
#include <Oxygen/Data/PakFormat_input.h>
#include <Oxygen/Data/api_export.h>

namespace oxygen::data {

//! What an input action descriptor holds.
struct InputActionContent final {
  //! The action's record, with its name. The encoder sets the rest of the
  //! header.
  pak::input::InputActionAssetDesc record {};
  //! The strings the record names by offset.
  DescriptorStringsBuilder strings;
};

//! Encodes `content` as the input action descriptor `LoadInputActionAsset`
//! reads.
/*!
 The one place that lays out an input action: its record, then the strings.
 Equal content encodes to equal bytes. The header records no content hash;
 whoever stores the descriptor stamps it (`StampDescriptorHash`).

 The values of the record are the producer's; the reader refuses an action
 that breaks a rule of its format.
*/
OXGN_DATA_NDAPI auto EncodeInputAction(const InputActionContent& content)
  -> std::vector<std::byte>;

} // namespace oxygen::data
