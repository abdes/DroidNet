//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <memory>

#include "Cargo.h"

#include <Oxygen/Composition/Component.h>
#include <Oxygen/Composition/ComponentMacros.h>

using oxygen::composition::testing::CargoApi;
using oxygen::composition::testing::Ship;

#if defined(_WIN32)
#  define TEST_MODULE_EXPORT extern "C" __declspec(dllexport)
#else
#  define TEST_MODULE_EXPORT extern "C" __attribute__((visibility("default")))
#endif

namespace {

int count { 0 }; // NOLINT(*-non-const-global-*)

// Compiled into two modules, each with a class of its own.
class Cargo final : public oxygen::Component {
#ifdef TEST_CARGO_IN_TABLE
  OXYGEN_POOLED_COMPONENT(Cargo)
  static constexpr auto kWeight = 10;
#else
  OXYGEN_COMPONENT(Cargo)
  static constexpr auto kWeight = 20;
#endif
public:
  Cargo() { ++count; }
  Cargo(const Cargo& other)
    : Component(other)
    , weight(other.weight + 1)
  {
    ++count;
  }
  ~Cargo() override { --count; }
  auto operator=(const Cargo&) -> Cargo& = delete;
  Cargo(Cargo&& other) noexcept
    : weight(other.weight)
  {
    ++count;
  }
  auto operator=(Cargo&&) -> Cargo& = delete;

  [[nodiscard]] auto IsCloneable() const noexcept -> bool override
  {
    return true;
  }
  [[nodiscard]] auto Clone() const -> std::unique_ptr<Component> override
  {
    return std::make_unique<Cargo>(*this);
  }

  int weight { kWeight };
};

} // namespace

TEST_MODULE_EXPORT auto GetCargoApi() -> const CargoApi*
{
  static constexpr CargoApi kApi {
    .load = [](Ship& ship) -> void { ship.AddComponent<Cargo>(); },
    .weight = [](const Ship& ship) -> int {
      return ship.HasComponent<Cargo>() ? ship.GetComponent<Cargo>().weight
                                        : -1;
    },
    .count = [] -> int { return count; },
  };
  return &kApi;
}
