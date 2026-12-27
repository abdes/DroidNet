//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <concepts>
#include <cstdint>

namespace oxygen {

using TypeId = uint64_t;
auto constexpr kInvalidTypeId = static_cast<TypeId>(-1);

//! Concept: `T` is `OXYGEN_TYPED` itself.
/*!
 A class that only inherits from one that is `OXYGEN_TYPED` does not satisfy it.
 Such a class has a `ClassTypeId()` too, but it is the number of the class
 above. `TypedClass` tells the two apart: it still names the class above.
*/
template <typename T>
concept IsTyped = requires {
  { T::ClassTypeId() } -> std::same_as<oxygen::TypeId>;
  requires std::same_as<typename T::TypedClass, T>;
};

} // namespace oxygen
