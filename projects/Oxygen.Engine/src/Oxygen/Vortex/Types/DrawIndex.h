
#pragma once

#include <cstdint>

#include <Oxygen/Base/NamedType.h>

namespace oxygen::vortex {

//! Where the `DrawRow` of a draw is. It keeps it as long as it is there. It
//! says nothing about order, or about what its neighbours are.
using DrawIndex = NamedType<std::uint32_t, struct DrawIndexTag, Comparable,
  Printable, Hashable>;

} // namespace oxygen::vortex
