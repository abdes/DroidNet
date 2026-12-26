//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <concepts>
#include <exception>
#include <functional>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>

namespace oxygen {

//! Concept to detect if a type has a LogSafeCallError method for error logging.
template <typename T>
concept HasLogSafeCallError = requires(T& target, const char* reason) {
  { target.LogSafeCallError(reason) } -> std::same_as<void>;
};

namespace detail {

  //! What says why a call may not run; std::nullopt when it may.
  using SafeCallError = std::optional<std::string>;

  //! Tells the target why a call failed, if it wants to know.
  template <typename Target>
  auto ReportSafeCallError([[maybe_unused]] Target& target,
    [[maybe_unused]] const char* const reason) noexcept -> void
  {
    if constexpr (HasLogSafeCallError<Target>) {
      target.LogSafeCallError(reason);
    }
  }

  //! Runs `execute` when `validate` has no error, and stops all exceptions.
  /*!
   When neither of them can throw, there is no exception handler.

   @tparam Result What `execute` returns. After a failure, a value-initialized
     one is returned.
  */
  template <typename Result, typename Target, typename Validate,
    typename Execute>
  auto RunSafeCall(Target& target, const Validate& validate,
    const Execute& execute) noexcept -> Result
  {
    constexpr bool kCannotThrow = std::is_nothrow_invocable_v<const Validate&>
      && std::is_nothrow_invocable_v<const Execute&>;
    const auto run = [&]() noexcept(kCannotThrow) -> Result {
      if (const SafeCallError error = validate()) {
        ReportSafeCallError(target, error->c_str());
        return Result();
      }
      return execute();
    };

    if constexpr (kCannotThrow) {
      return run();
    } else {
      try {
        return run();
      } catch (const std::exception& ex) {
        ReportSafeCallError(target, ex.what());
      } catch (...) {
        ReportSafeCallError(target, "unknown exception");
      }
      return Result();
    }
  }

} // namespace detail

//! Core SafeCall function template for validated operation execution.
/*!
 SafeCall is a wrapper template for safely calling a method or executing an
 operation after validating the internal state of the target object. It is not
 intended to be used directly. Instead, classes should define wrapper methods
 that customize validation, logging behavior, and const/non-const handling. The
 wrapper pattern provides several key benefits:

 Classes define private SafeCall wrappers to customize behavior:
 - Specify validation logic (lambdas, member functions, or external functions)
 - Control logging behavior through the HasLogSafeCallError concept
 - Handle const and non-const operations appropriately
 - Provide a consistent safe API for the class's operations

 Validation functions must return std::optional<std::string> where std::nullopt
 indicates success and a string indicates failure with an error message.

 The validation can be implemented as:
 - Lambda functions for inline validation logic
 - Member function pointers for reusable validation methods
 - External function pointers for shared validation across classes

 Optional error logging is automatically enabled when the target class provides
 a LogSafeCallError(const char*) method. It must be public: a private one is not
 detected, and nothing is logged. This concept-based detection allows classes to
 opt into logging without affecting classes that don't need it.

 The validation and the operation may throw. An exception is caught here, its
 message is logged like that of a failed validation, and the result is
 std::nullopt. Mark a callable noexcept only when it cannot throw. When both are
 noexcept, SafeCall has nothing to catch and compiles to a check and a call. An
 exception out of a callable that is wrongly marked ends the program.

 SafeCall undoes nothing: an operation that can throw half-way must itself leave
 its target in a valid state.

 __Example implementation pattern:__

 \code
 class MyComponent {
     int value_{0};
     bool is_ready_{true};

 public:
     // Unsafe method for performance-critical paths
     auto IncrementValueUnchecked() -> bool {
         if (value_ == 100) return false;
         ++value_;
         return true;
     }

     // Safe wrapper method
     auto IncrementValueSafe() noexcept -> std::optional<bool> {
         return SafeCallImpl(*this, [](MyComponent& self) -> bool {
             return self.IncrementValueUnchecked();
         });
     }

     // Optional logging support
     void LogSafeCallError(const char* reason) const noexcept {
         std::cerr << "MyComponent error: " << reason << "\n";
     }

 private:
     template <typename Self, typename Func>
     static auto SafeCallImpl(Self&& self, Func&& func) noexcept {
         return oxygen::SafeCall(
             std::forward<Self>(self),
             [](auto&& self_ref) -> std::optional<std::string> {
                 if (!self_ref.is_ready_) {
                     return "Component not ready";
                 }
                 return std::nullopt;
             },
             std::forward<Func>(func));     }
 };
 \endcode

 __Usage examples:__

 \code
 MyComponent component;

 // Basic usage with result checking
 if (auto result = component.IncrementValueSafe()) {
     std::cout << "Increment succeeded: " << *result << "\n";
 } else {
     std::cout << "Increment failed - component not ready\n";
 }

 // Using value_or for fallback behavior
 bool success = component.IncrementValueSafe().value_or(false);

 // Performance-critical path (when you know component is ready)
 if (component.is_ready()) {
     bool result = component.IncrementValueUnchecked();
 }
 \endcode

 __Derivation Challenges and CRTP Solution:__

 When using SafeCall in a class hierarchy, especially with mixins or base
 classes, there are challenges in ensuring that the correct (most-derived) type
 is passed to the validator and operation functions. If a base class defines a
 SafeCall wrapper and uses itself as the target, it may not have access to
 members or overrides in the derived class. This can lead to subtle bugs or
 validation failures, as the validator may not see the full state of the actual
 object.

 The Curiously Recurring Template Pattern (CRTP) is a technique that solves this
 by having the base template take the derived type as a template parameter. This
 allows the base to cast itself to the derived type, ensuring that all
 operations and validations are performed on the most-derived object.

 __Example:__

 \code
 // CRTP base for safe wrappers
 template <typename Derived>
 struct SafeBase {
     template <typename Func>
     auto SafeCall(Func&& func) {
         // Cast to Derived to ensure correct type for validation and operation
         return oxygen::SafeCall(
             *static_cast<Derived*>(this),
             &Derived::Validate,
             std::forward<Func>(func));
     }
 };

 struct MyComponent : SafeBase<MyComponent> {
     std::optional<std::string> Validate() const noexcept { ... }
     // ...other members...
 };
 \endcode

 This pattern ensures that SafeCall always operates on the full derived object,
 avoiding slicing and enabling correct access to overridden methods and members.

 \tparam TargetRef Reference type of the target object (const or non-const)
 \tparam Validator Callable type for validation (lambda, member function
         pointer, or function pointer)
 \tparam Func Callable type for the operation to execute on the target

 \param target The target object to validate and operate on
 \param validate Validation callable returning std::optional<std::string>
 \param func Operation callable to execute if validation passes

 \return std::optional where T is the operation's return type, or
         std::optional<std::monostate> for void operations. Returns std::nullopt
         if validation fails or an exception occurs.

 \see SafeCallWithState
*/
template <typename TargetRef, typename Validator, typename Func>
  requires std::is_invocable_r_v<detail::SafeCallError, Validator, TargetRef&>
  && std::invocable<Func, TargetRef>
auto SafeCall(TargetRef&& target, Validator&& validate, Func&& func) noexcept
{
  using ReturnType = std::invoke_result_t<Func, TargetRef>;
  using Value = std::conditional_t<std::is_void_v<ReturnType>, std::monostate,
    ReturnType>;
  using Result = std::optional<Value>;

  constexpr bool kValidateCannotThrow
    = std::is_nothrow_invocable_r_v<detail::SafeCallError, Validator,
      TargetRef&>;
  constexpr bool kFuncCannotThrow = std::is_nothrow_invocable_v<Func, TargetRef>
    && std::is_nothrow_move_constructible_v<Value>;

  return detail::RunSafeCall<Result>(
    target,
    [&]() noexcept(kValidateCannotThrow) -> detail::SafeCallError {
      return std::invoke(std::forward<Validator>(validate), target);
    },
    [&]() noexcept(kFuncCannotThrow) -> Result {
      if constexpr (std::is_void_v<ReturnType>) {
        std::invoke(std::forward<Func>(func), std::forward<TargetRef>(target));
        return Result(std::in_place);
      } else {
        return Result(std::in_place,
          std::invoke(
            std::forward<Func>(func), std::forward<TargetRef>(target)));
      }
    });
}

//! SafeCall for an operation that works with what the validation has found.
/*!
 The validator gets a new `State`, and fills it in while it checks. The
 operation gets the same one, so that nothing is looked up twice.

 \tparam State What the validator finds for the operation
 \param target Receives the errors, see SafeCall(). The callables do not get it.
 \param validate Callable with a State&, returning std::optional<std::string>
 \param func Callable with a State&, executed if validation passes

 \return What the operation returned. When the validation failed or an exception
         occurred, a value-initialized result: false, std::nullopt, nullptr...

 \see SafeCall
*/
template <typename State, typename Target, typename Validator, typename Func>
  requires std::is_invocable_r_v<detail::SafeCallError, Validator, State&>
  && std::invocable<Func, State&>
auto SafeCallWithState(Target& target, Validator&& validate,
  Func&& func) noexcept -> std::invoke_result_t<Func, State&>
{
  constexpr bool kValidateCannotThrow
    = std::is_nothrow_invocable_r_v<detail::SafeCallError, Validator, State&>;

  State state {};
  return detail::RunSafeCall<std::invoke_result_t<Func, State&>>(
    target,
    [&]() noexcept(kValidateCannotThrow) -> detail::SafeCallError {
      return std::invoke(std::forward<Validator>(validate), state);
    },
    [&]() noexcept(std::is_nothrow_invocable_v<Func, State&>)
      -> std::invoke_result_t<Func, State&> {
      return std::invoke(std::forward<Func>(func), state);
    });
}

} // namespace oxygen
