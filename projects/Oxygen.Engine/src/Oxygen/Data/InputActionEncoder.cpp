//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <cstdint>
#include <vector>

#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/DescriptorStrings.h>
#include <Oxygen/Data/InputActionEncoder.h>
#include <Oxygen/Data/PakFormat_input.h>

namespace oxygen::data {

auto EncodeInputAction(const InputActionContent& content)
  -> std::vector<std::byte>
{
  auto desc = content.record;
  desc.header.asset_type = static_cast<uint8_t>(AssetType::kInputAction);
  desc.header.version = pak::input::kInputActionAssetVersion;
  return MakeDescriptorBytes(desc, content.strings);
}

} // namespace oxygen::data
