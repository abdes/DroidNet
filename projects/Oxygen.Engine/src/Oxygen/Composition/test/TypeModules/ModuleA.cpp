//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <Harbour.h>

#include <Oxygen/Composition/TypeQueries.h>
#include <Oxygen/Composition/Typed.h>
#include <Oxygen/Composition/TypedObject.h>

using namespace oxygen::composition::testing; // NOLINT(*-using-namespace)

namespace {

// The other module has a private class with the same name.
class Allocator : public Machine {
  OXYGEN_TYPED(Allocator)

public:
  int value { 7 };
};

} // namespace

TEST_MODULE_EXPORT auto GetModuleApi() -> const ModuleApi*
{
  // NOLINTBEGIN(*-owning-memory): the objects cross a border of C functions.
  static constexpr ModuleApi kApi {
    .make_winch = [] -> Machine* { return new Winch; },
    .make_allocator = [] -> Machine* { return new Allocator; },
    .destroy = [](Machine* machine) -> void { delete machine; },
    .value_of = [](Machine& machine) -> int {
      const auto allocator = oxygen::As<Allocator>(machine);
      return allocator ? allocator->value : -1;
    },
    .winch_type = [] -> oxygen::TypeId { return Winch::ClassTypeId(); },
    .event_type
    = [] -> oxygen::TypeId { return Event<Event<Winch>>::ClassTypeId(); },
    .allocator_type = [] -> oxygen::TypeId { return Allocator::ClassTypeId(); },
    .private_event_type
    = [] -> oxygen::TypeId { return Event<Allocator>::ClassTypeId(); },
  };
  // NOLINTEND(*-owning-memory)
  return &kApi;
}
