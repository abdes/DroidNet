//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <concepts>
#include <memory>
#include <type_traits>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Composition/Object.h>
#include <Oxygen/Composition/Typed.h>

namespace oxygen {

namespace detail {
  //! `T`, constant when `O` is.
  template <typename T, typename O>
  using WithConstOf = std::conditional_t<std::is_const_v<O>, const T, T>;

  //! C++ knows how to get from an `O` to the `T` that it may be.
  template <typename O, typename T>
  concept CastableTo
    = requires(O* object) { static_cast<WithConstOf<T, O>*>(object); };
} // namespace detail

//! Whether the object can be used as a `T`.
/*!
 It is yes for an object of class `T`, and for one of a class below that is not
 `OXYGEN_TYPED`. A class below that is `OXYGEN_TYPED` too is only found when the
 object is already known as a `T`, or as a class below it.

 It does not compile for a `T` that is not `OXYGEN_TYPED`, or that the object
 can never be.
*/
template <IsTyped T, std::derived_from<Object> O>
  requires detail::CastableTo<const O, T>
[[nodiscard]] auto Is(const O& object) noexcept -> bool
{
  if constexpr (std::derived_from<O, T>) {
    return true; // The compiler knows it already.
  } else {
    return object.GetTypeId() == T::ClassTypeId();
  }
}

//! Look at the object as a `T`.
/*!
 @return The object, or an empty pointer when `Is<T>` says no. It is constant
 when the object is.
*/
template <IsTyped T, std::derived_from<Object> O>
  requires detail::CastableTo<O, T>
[[nodiscard]] auto As(O& object) noexcept
  -> observer_ptr<detail::WithConstOf<T, O>>
{
  using Result = detail::WithConstOf<T, O>;
  return observer_ptr<Result> {
    Is<T>(object) ? static_cast<Result*>(&object) : nullptr,
  };
}

//! Look at the observed object as a `T`. Empty also when there is no object.
template <IsTyped T, std::derived_from<Object> O>
  requires detail::CastableTo<O, T>
[[nodiscard]] auto As(const observer_ptr<O> object) noexcept
  -> observer_ptr<detail::WithConstOf<T, O>>
{
  return object != nullptr ? As<T>(*object) : nullptr;
}

//! Own the object as a `T`, together with the others that own it.
/*!
 @return Empty when `Is<T>` says no, or when there is no object.

 @note There is none for a `unique_ptr`: ask for `*owner`, and the owner keeps
 the object.
*/
template <IsTyped T, std::derived_from<Object> O>
  requires detail::CastableTo<O, T>
[[nodiscard]] auto As(const std::shared_ptr<O>& object) noexcept
  -> std::shared_ptr<detail::WithConstOf<T, O>>
{
  return object != nullptr && Is<T>(*object)
    ? std::static_pointer_cast<detail::WithConstOf<T, O>>(object)
    : nullptr;
}

} // namespace oxygen
