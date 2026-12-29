//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Base/Result.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Refusal.h>

namespace oxygen::scripting::api::input {

//! A set of keys, such as those for steering. The input file says which key
//! does what in it, and which set wins. A script has it as a parameter.
class InputContext {
public:
  explicit InputContext(const data::AssetKey& key)
    : key_(key)
  {
  }

  [[nodiscard]] auto Key() const -> const data::AssetKey& { return key_; }

  auto operator==(const InputContext&) const -> bool = default;

private:
  data::AssetKey key_;
};

//! Whether the keys of this set work now.
auto GetIsActive(const Asking& now, const InputContext& self) -> bool;

//! Lets the keys of this set work, from the next frame on. A key that is held
//! already counts once it is pressed again. `false` and why, when it cannot be.
auto Activate(const Asking& now, const InputContext& self)
  -> Result<void, Refusal>;

//! Switches the keys of this set off, from the next frame on. What is going on
//! with one of them is canceled. `false` and why, when it cannot be.
auto Deactivate(const Asking& now, const InputContext& self)
  -> Result<void, Refusal>;

} // namespace oxygen::scripting::api::input
