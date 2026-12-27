//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Composition/Composition.h>
#include <Oxygen/Composition/TypedObject.h>

// What the test program and both modules know.
namespace oxygen::composition::testing {

//! Gets components from the program and from modules.
class Ship final : public Composition, public CloneableMixin<Ship> {
  OXYGEN_TYPED(Ship)
public:
  using Composition::Composition;
  explicit Ship(ComponentStore& store)
    : Composition(store)
  {
  }
  using Composition::AddComponent;

private:
  friend class CloneableMixin<Ship>;
  explicit Ship(const CloneOf& clone)
    : Composition(clone)
  {
  }
};

//! What each module offers, through one function with a C name.
struct CargoApi {
  void (*load)(Ship& ship); //!< Gives the ship a component of the module.
  auto (*weight)(const Ship& ship) -> int; //!< Of it, or -1 without one.
  auto (*count)() -> int; //!< How many there are, in all ships.
};

inline constexpr auto kCargoApiFunction = "GetCargoApi";

} // namespace oxygen::composition::testing
