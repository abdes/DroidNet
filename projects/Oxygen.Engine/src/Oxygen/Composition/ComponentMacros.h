//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

/*!
 @def OXYGEN_COMPONENT
 Declares all required type information and registration hooks for a class to be
 used as a component in the Oxygen Engine composition system. This macro must be
 placed inside the declaration of a class derived from `oxygen::Component`.

 @param type The class name (required).

 ### Example Usage
 ```cpp
 class MyComponent : public oxygen::Component {
   OXYGEN_COMPONENT(MyComponent)
   // ...
 };
 ```

 ### Generated Code
 - Declares a protected default constructor
 - Declares a friend relationship with `oxygen::Composition`
 - Registers the type with the Oxygen type system (TypeId, TypeName)
 - Provides static type information accessors

 @see OXYGEN_POOLED, OXYGEN_COMPONENT_REQUIRES, oxygen::Component
*/

// These add members to a class, which nothing else in C++ can do.
// NOLINTBEGIN(cppcoreguidelines-macro-usage)

#define OXYGEN_COMPONENT(type)                                                 \
public:                                                                        \
  friend class oxygen::Composition;                                            \
  OXYGEN_TYPED(type)                                                           \
private:

/*!
 @def OXYGEN_POOLED_COMPONENT(type)
 The same as `OXYGEN_COMPONENT`, for a type of which there will be thousands.
 Its components lie next to each other in a `ComponentTable`. All others have
 memory of their own.

 @param type The class name (required).

 ### Example Usage
 ```cpp
 class Transform : public oxygen::Component {
   OXYGEN_POOLED_COMPONENT(Transform)
   // ...
 };
 ```

 @see OXYGEN_COMPONENT, oxygen::ComponentTable
*/
#define OXYGEN_POOLED_COMPONENT(type)                                          \
  OXYGEN_COMPONENT(type)                                                       \
public:                                                                        \
  static constexpr bool is_pooled = true;                                      \
                                                                               \
private:

/*!
 @def OXYGEN_COMPONENT_LISTED
 One can ask a `ComponentStore` for all things that have a component of this
 type. It is for types that somebody goes over, since each costs a row in a
 list.

 ### Example Usage
 ```cpp
 class Lamp : public oxygen::Component {
   OXYGEN_COMPONENT(Lamp)
   OXYGEN_COMPONENT_LISTED
   // ...
 };

 store.ForEach<Lamp>(scope, [](const ThingNumber& thing, Lamp& lamp) { });
 ```

 @see OXYGEN_COMPONENT, oxygen::ComponentStore
*/
#define OXYGEN_COMPONENT_LISTED                                                \
public:                                                                        \
  static constexpr bool is_listed = true;                                      \
                                                                               \
private:

/*!
 @def OXYGEN_COMPONENT_REQUIRES(...)
 Declares that this component type requires one or more other component types to
 be present in the same composition before it can be created or used. This macro
 generates all necessary static and virtual methods for dependency introspection
 and validation.

 @param ... List of component class names that this component depends on. Pass
            one or more types, separated by commas. If no arguments are given,
            the component has no dependencies.

 ### Example Usage
 ```cpp
 class DependentComponent : public oxygen::Component {
   OXYGEN_COMPONENT(DependentComponent)
   OXYGEN_COMPONENT_REQUIRES(FirstDependency, SecondDependency)
   // ...
 };
 ```

 ### Generated Code
 - Static array of dependency TypeIds
 - Static accessor: `ClassDependencies()` returns the dependency list
 - Virtual overrides: `HasDependencies()` and `Dependencies()`

 @note Dependencies are validated at runtime when the component is created
       through `Composition::AddComponent`. If any required dependency is
       missing, an exception is thrown.
 @see oxygen::Component, oxygen::Composition, OXYGEN_COMPONENT
 @see https://www.scs.stanford.edu/~dm/blog/va-opt.html for macro expansion
*/

#define FOR_EACH_HELPER(a1, ...)                                               \
  a1::ClassTypeId(), __VA_OPT__(FOR_EACH_AGAIN PARENS(__VA_ARGS__))
#define FOR_EACH_AGAIN() FOR_EACH_HELPER

#define PARENS ()

#define OXYGEN_EXPAND(...)                                                     \
  OXYGEN_EXPAND4(OXYGEN_EXPAND4(OXYGEN_EXPAND4(OXYGEN_EXPAND4(__VA_ARGS__))))
#define OXYGEN_EXPAND4(...)                                                    \
  OXYGEN_EXPAND3(OXYGEN_EXPAND3(OXYGEN_EXPAND3(OXYGEN_EXPAND3(__VA_ARGS__))))
#define OXYGEN_EXPAND3(...)                                                    \
  OXYGEN_EXPAND2(OXYGEN_EXPAND2(OXYGEN_EXPAND2(OXYGEN_EXPAND2(__VA_ARGS__))))
#define OXYGEN_EXPAND2(...)                                                    \
  OXYGEN_EXPAND1(OXYGEN_EXPAND1(OXYGEN_EXPAND1(OXYGEN_EXPAND1(__VA_ARGS__))))
#define OXYGEN_EXPAND1(...) __VA_ARGS__

#define OXYGEN_COMPONENT_REQUIRES(...)                                         \
  OXYGEN_COMPONENT_REQUIRES_WARN_(__VA_ARGS__) // NOLINT(*-avoid-c-arrays)
#define OXYGEN_COMPONENT_REQUIRES_WARN_(...)                                   \
private:                                                                       \
  inline static const oxygen::TypeId dependencies[]                            \
    = { __VA_OPT__(OXYGEN_EXPAND(FOR_EACH_HELPER(__VA_ARGS__))) };             \
                                                                               \
public:                                                                        \
  static constexpr auto ClassDependencies() -> std::span<const oxygen::TypeId> \
  {                                                                            \
    return { dependencies };                                                   \
  }                                                                            \
  auto HasDependencies() const noexcept -> bool override { return true; }      \
  auto Dependencies() const noexcept -> std::span<const oxygen::TypeId>        \
    override                                                                   \
  {                                                                            \
    return { dependencies };                                                   \
  }                                                                            \
                                                                               \
private:

// NOLINTEND(cppcoreguidelines-macro-usage)
