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

//! What an input mapping context descriptor holds.
struct InputMappingContextContent final {
  //! The context's record, with its name. The encoder sets the rest of the
  //! header, and the tables.
  pak::input::InputMappingContextAssetDesc record {};
  //! The strings the records name by offset, such as the slot names.
  DescriptorStringsBuilder strings;
  //! The mappings; each names its triggers as a range of `triggers`.
  std::vector<pak::input::InputActionMappingRecord> mappings;
  //! The triggers; a combo names its steps as a range of `trigger_aux`.
  std::vector<pak::input::InputTriggerRecord> triggers;
  //! The steps of the combo triggers.
  std::vector<pak::input::InputTriggerAuxRecord> trigger_aux;
};

//! Encodes `content` as the input mapping context descriptor
//! `LoadInputMappingContextAsset` reads.
/*!
 The one place that lays out an input mapping context: its record, then the
 mappings, the triggers, their steps and the strings. Equal content encodes to
 equal bytes. The header records no content hash; whoever stores the descriptor
 stamps it (`StampDescriptorHash`).

 The values of the records are the producer's; the reader refuses a context
 that breaks a rule of its format.

 @throw std::length_error When a part exceeds the 32 bits the format records
   it in.
*/
OXGN_DATA_NDAPI auto EncodeInputMappingContext(
  const InputMappingContextContent& content) -> std::vector<std::byte>;

} // namespace oxygen::data
