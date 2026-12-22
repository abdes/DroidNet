//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <vector>

#include <Oxygen/Data/DescriptorStrings.h>
#include <Oxygen/Data/PakFormat_scripting.h>
#include <Oxygen/Data/api_export.h>

namespace oxygen::data {

//! What a script descriptor holds.
struct ScriptContent final {
  //! The script's record, with its name. The encoder sets the rest of the
  //! header, and the parameter table.
  pak::scripting::ScriptAssetDesc record {};
  //! The strings the records name by offset.
  DescriptorStringsBuilder strings;
  //! The parameters the script declares (`MakeScriptParamRecord`), in
  //! declaration order.
  std::vector<pak::scripting::ScriptParamRecord> parameters;
};

//! Encodes `content` as the script descriptor `LoadScriptAsset` reads.
/*!
 The one place that lays out a script: its record, then the parameter
 declarations and the strings. Equal content encodes to equal bytes. The
 header records no content hash; whoever stores the descriptor stamps it
 (`StampDescriptorHash`).

 The values of the records are the producer's; the reader refuses a script
 that breaks a rule of its format.

 @throw std::length_error When a part exceeds the 32 bits the format records
   it in.
*/
OXGN_DATA_NDAPI auto EncodeScript(const ScriptContent& content)
  -> std::vector<std::byte>;

} // namespace oxygen::data
