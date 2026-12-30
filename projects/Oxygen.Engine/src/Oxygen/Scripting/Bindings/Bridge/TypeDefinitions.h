//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <Oxygen/Scripting/Bindings/Contracts/BindingDescription.h>

namespace oxygen::scripting::bindings::bridge {

//! Who makes the values of a type in the definitions.
enum class Origin : std::uint8_t {
  kScript,
  kEngine,
};

//! The named types that the functions of an area use.
class TypeDefinitions {
public:
  struct Type {
    std::string name;
    std::string text;
  };

  //! Defines a type once, and returns its name. \p define gives its text, and
  //! may define others, or refer to this one.
  template <std::invocable Define>
  auto Add(std::string name, const Define& define) -> std::string
  {
    if (!Has(name)) {
      auto& type = types_.emplace_back(name, std::string {});
      type.text = define();
    }
    return name;
  }

  //! Declares a type of userdata, which the functions of an area use.
  auto AddClass(const BindingClass& type) -> void
  {
    if (!std::ranges::contains(classes_, type.name, &BindingClass::name)) {
      classes_.push_back(type);
    }
  }
  [[nodiscard]] auto Classes() const -> const std::vector<BindingClass>&
  {
    return classes_;
  }

  //! In the order in which they were added. They do not move.
  [[nodiscard]] auto All() const -> const std::deque<Type>& { return types_; }

private:
  [[nodiscard]] auto Has(std::string_view name) const -> bool;

  std::deque<Type> types_;
  std::vector<BindingClass> classes_;
};

} // namespace oxygen::scripting::bindings::bridge
