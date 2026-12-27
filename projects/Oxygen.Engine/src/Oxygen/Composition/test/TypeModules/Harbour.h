//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Composition/Object.h>
#include <Oxygen/Composition/TypedObject.h>

// The classes that the test program and both modules know.
namespace oxygen::composition::testing {

class Machine : public virtual Object { };

class Winch : public Machine {
  OXYGEN_TYPED(Winch)

public:
  int force { 3 };
};

template <typename T> class Event : public Object {
  OXYGEN_TYPED(Event)
};

//! What each module offers, through one function with a C name.
struct ModuleApi {
  auto (*make_winch)() -> Machine*;
  auto (*make_allocator)() -> Machine*;
  void (*destroy)(Machine*);
  //! The value in an allocator of this module, or -1 for anything else.
  auto (*value_of)(Machine&) -> int;
  auto (*winch_type)() -> TypeId;
  auto (*event_type)() -> TypeId;
  auto (*allocator_type)() -> TypeId;
  auto (*private_event_type)() -> TypeId;
};

inline constexpr auto kModuleApiFunction = "GetModuleApi";

} // namespace oxygen::composition::testing

#if defined(_WIN32)
#  define TEST_MODULE_EXPORT extern "C" __declspec(dllexport)
#else
#  define TEST_MODULE_EXPORT extern "C" __attribute__((visibility("default")))
#endif
