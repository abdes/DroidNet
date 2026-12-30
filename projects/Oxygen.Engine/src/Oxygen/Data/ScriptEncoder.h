//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Data/DescriptorStrings.h>
#include <Oxygen/Data/PakFormat_scripting.h>
#include <Oxygen/Data/api_export.h>

namespace oxygen::data {

struct ScriptDeclarations;

//! What a script descriptor holds.
struct ScriptContent final {
  //! The script's record, with its name. The encoder sets the rest of the
  //! header, and the table of declarations.
  pak::scripting::ScriptAssetDesc record {};
  //! The strings the records name by offset.
  DescriptorStringsBuilder strings;
  //! What the script declares (`EncodeScriptDeclarations`).
  std::vector<pak::scripting::ScriptDeclarationRecord> declarations;
};

//! Encodes declarations as the rows that `DecodeScriptDeclarations` reads.
/*!
 The names and texts are added to `strings`, the table of the descriptor that
 will hold the rows.

 @return The rows, or the first name that a descriptor cannot hold, or whose
 value it cannot hold.
*/
OXGN_DATA_NDAPI auto EncodeScriptDeclarations(
  const ScriptDeclarations& declarations, DescriptorStringsBuilder& strings)
  -> Result<std::vector<pak::scripting::ScriptDeclarationRecord>, std::string>;

//! Encodes `content` as the script descriptor `LoadScriptAsset` reads.
/*!
 The one place that lays out a script: its record, then the declarations and
 the strings. Equal content encodes to equal bytes. The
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
