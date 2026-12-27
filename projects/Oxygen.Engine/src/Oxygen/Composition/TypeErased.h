//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <concepts>
#include <cstddef>
#include <memory>
#include <utility>

#include <Oxygen/Composition/Typed.h>

namespace oxygen {

//! A shared object, kept without its C++ class.
/*!
 For collections of objects that have nothing in common. An object goes in when
 its class is `OXYGEN_TYPED`, or below one that is. `Is` and `As` give it back.

 ```cpp
 std::unordered_map<Key, TypeErased> cache;
 cache[key] = std::make_shared<Winch>();

 if (const auto winch = As<Winch>(cache[key])) {
   winch->Lift();
 }
 ```

 It owns the object together with others, as any `shared_ptr` does. It goes by
 the class as which the object is put in, and not by what it is below that.
*/
class TypeErased {
public:
  TypeErased() = default;

  //! Keeps the object as the class that is `OXYGEN_TYPED`.
  /*!
   A `void*` can only be cast back to the class that it was made from. So the
   object is converted to `T::TypedClass` first, which need not begin at the
   same address as `T`.
  */
  template <typename T>
    requires IsTyped<typename T::TypedClass>
               && std::convertible_to<T*, typename T::TypedClass*>
  // NOLINTNEXTLINE(google-explicit-constructor)
  TypeErased(std::shared_ptr<T> object) noexcept
    : type_(T::ClassTypeId())
    , object_(std::shared_ptr<typename T::TypedClass>(std::move(object)))
  {
  }

  //! The type of the object, or `kInvalidTypeId` when there is none.
  [[nodiscard]] auto GetTypeId() const noexcept -> TypeId
  {
    return object_ != nullptr ? type_ : kInvalidTypeId;
  }

  //! Whether there is an object.
  [[nodiscard]] explicit operator bool() const noexcept
  {
    return object_ != nullptr;
  }

  //! How many own the object together, as `std::shared_ptr` counts them.
  [[nodiscard]] auto UseCount() const noexcept -> std::size_t
  {
    return static_cast<std::size_t>(object_.use_count());
  }

private:
  template <IsTyped T, std::same_as<TypeErased> E>
  friend auto As(const E& erased) noexcept -> std::shared_ptr<T>;

  TypeId type_ { kInvalidTypeId };
  std::shared_ptr<void> object_;
};

//! Whether there is an object, and it is a `T`.
/*!
 It only takes a `TypeErased`, and nothing that converts to one. Otherwise a
 question that does not compile for a `shared_ptr` would come here.
*/
template <IsTyped T, std::same_as<TypeErased> E>
[[nodiscard]] auto Is(const E& erased) noexcept -> bool
{
  return erased.GetTypeId() == T::ClassTypeId();
}

//! Own the object as a `T`. Empty when `Is<T>` says no.
template <IsTyped T, std::same_as<TypeErased> E>
[[nodiscard]] auto As(const E& erased) noexcept -> std::shared_ptr<T>
{
  return Is<T>(erased) ? std::static_pointer_cast<T>(erased.object_) : nullptr;
}

} // namespace oxygen
