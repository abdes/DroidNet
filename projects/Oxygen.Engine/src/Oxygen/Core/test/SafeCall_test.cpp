//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"

#include <Oxygen/Core/SafeCall.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/ScopedStreamCapture.h>

namespace {

using oxygen::testing::ScopedStreamCapture;
using ::testing::HasSubstr;

// -----------------------------------------------------------------------------
// Base test class (common properties and methods for SUTs)
// -----------------------------------------------------------------------------

struct Base {
  constexpr static int kMaxValue = 100;
  constexpr static int kBigValue = 10;
  constexpr static int kNegativeValue = -1;

  auto IncrementValue() -> bool
  {
    if (value == kMaxValue) {
      return false;
    }
    ++value;
    return true;
  }

  auto IncrementValueOrThrow() -> bool
  {
    if (value == kMaxValue) {
      throw std::runtime_error("Simulated runtime error during increment");
    }
    ++value;
    return true;
  }

  [[nodiscard]] auto HasBigValue() const -> bool { return value > kBigValue; }

  void ResetValue() noexcept { value = 0; }

  int value { 0 };
  bool is_ready { true };

  // Shared validation logic
  [[nodiscard]] auto Validate() const noexcept -> std::optional<std::string>
  {
    if (!is_ready) {
      return "Component not ready";
    }
    if (value < 0 || value > kMaxValue) {
      return "Value out of range";
    }
    return std::nullopt;
  }
};

// -----------------------------------------------------------------------------
// Logging mixin
// -----------------------------------------------------------------------------

struct WithLogging {
  [[maybe_unused]] static void LogSafeCallError(const char* reason) noexcept
  {
    std::cerr << "Error: " << reason << "\n";
  }
};
static_assert(oxygen::HasLogSafeCallError<WithLogging>);

// -----------------------------------------------------------------------------
// CRTP-based Validators to ensure correct type is passed to SafeCall
// -----------------------------------------------------------------------------

template <typename Derived> struct LambdaValidator : Base {
private:
  LambdaValidator() = default; // CRTP private constructor

public:
  template <typename Func> auto SafeCall(Func&& func) noexcept
  {
    return oxygen::SafeCall(
      *static_cast<Derived*>(this),
      [](const auto& s) -> auto { return s.Validate(); },
      std::forward<Func>(func));
  }

  template <typename Func> auto SafeCall(Func&& func) const noexcept
  {
    return oxygen::SafeCall(
      *static_cast<const Derived*>(this),
      [](const auto& s) -> auto { return s.Validate(); },
      std::forward<Func>(func));
  }

  [[nodiscard]] auto GetValueSafe() const noexcept -> std::optional<int>
  {
    return SafeCall([](const Derived& self) -> int { return self.value; });
  }

  auto IncrementValueSafe() noexcept -> std::optional<bool>
  {
    return SafeCall(
      [](Derived& self) -> bool { return self.IncrementValue(); });
  }

  auto IncrementValueOrThrowSafe() noexcept -> std::optional<bool>
  {
    return SafeCall(
      [](Derived& self) -> bool { return self.IncrementValueOrThrow(); });
  }

  [[nodiscard]] auto HasBigValueSafe() const noexcept -> bool
  {
    auto result = SafeCall(
      [](const Derived& self) -> bool { return self.HasBigValue(); });
    return result.value_or(false);
  }

  friend Derived;
};

template <typename Derived> struct MemberValidator : Base {
private:
  MemberValidator() = default; // CRTP private constructor

public:
  template <typename Func> auto SafeCall(Func&& func) noexcept
  {
    return oxygen::SafeCall(*static_cast<Derived*>(this), &Derived::Validate,
      std::forward<Func>(func));
  }

  template <typename Func> auto SafeCall(Func&& func) const noexcept
  {
    return oxygen::SafeCall(*static_cast<const Derived*>(this),
      &Derived::Validate, std::forward<Func>(func));
  }

  [[nodiscard]] auto GetValueSafe() const noexcept -> std::optional<int>
  {
    return SafeCall([](const Derived& self) -> int { return self.value; });
  }

  auto IncrementValueSafe() noexcept -> std::optional<bool>
  {
    return SafeCall(
      [](Derived& self) -> bool { return self.IncrementValue(); });
  }

  auto IncrementValueOrThrowSafe() noexcept -> std::optional<bool>
  {
    return SafeCall(
      [](Derived& self) -> bool { return self.IncrementValueOrThrow(); });
  }

  [[nodiscard]] auto HasBigValueSafe() const noexcept -> bool
  {
    auto result = SafeCall(
      [](const Derived& self) -> bool { return self.HasBigValue(); });
    return result.value_or(false);
  }

  friend Derived;
};

// Concrete types
struct LambdaValidatorNoLogging : LambdaValidator<LambdaValidatorNoLogging> { };
struct LambdaValidatorWithLogging : LambdaValidator<LambdaValidatorWithLogging>,
                                    WithLogging { };

struct MemberValidatorNoLogging : MemberValidator<MemberValidatorNoLogging> { };
struct MemberValidatorWithLogging : MemberValidator<MemberValidatorWithLogging>,
                                    WithLogging { };

// -----------------------------------------------------------------------------
// Helper for log assertion
// -----------------------------------------------------------------------------

template <typename Callable>
void ExpectLogMessage(const std::string& expected, Callable&& action)
{
  const ScopedStreamCapture captured_stderr { std::cerr };
  std::forward<Callable>(action)();
  EXPECT_THAT(captured_stderr.Text(), HasSubstr(expected));
}

// -----------------------------------------------------------------------------
// Typed Test Fixtures for Valid and Invalid Validation Scenarios
// -----------------------------------------------------------------------------

template <typename T> class SafeCallValidTest : public ::testing::Test {
protected:
  T sut_;
  void SetUp() override
  {
    sut_.ResetValue();
    sut_.is_ready = true;
  }
};

template <typename T> class SafeCallInvalidTest : public ::testing::Test {
protected:
  T sut_;
  void SetUp() override
  {
    sut_.ResetValue();
    sut_.is_ready = false; // Default to not ready for invalid tests
  }
};

// Define the types to be tested
using Implementations
  = ::testing::Types<LambdaValidatorNoLogging, LambdaValidatorWithLogging,
    MemberValidatorNoLogging, MemberValidatorWithLogging>;
TYPED_TEST_SUITE(SafeCallValidTest, Implementations);
TYPED_TEST_SUITE(SafeCallInvalidTest, Implementations);

// -----------------------------------------------------------------------------
// Test Cases: Validation Passes
// ----------------------------------------------------------------------------/

TYPED_TEST(SafeCallValidTest, GetValueWhenReady)
{
  this->sut_.is_ready = true;
  this->sut_.value = 10;
  const auto result = this->sut_.GetValueSafe();
  ASSERT_HAS_VALUE(result);
  EXPECT_EQ(*result, 10);
}

TYPED_TEST(SafeCallValidTest, IncrementValueWhenReady)
{
  this->sut_.is_ready = true;
  this->sut_.value = 5;
  const auto result = this->sut_.IncrementValueSafe();
  ASSERT_HAS_VALUE(result);
  EXPECT_EQ(*result, true);
  EXPECT_EQ(this->sut_.value, 6);
}

TYPED_TEST(SafeCallValidTest, IncrementValueWhenReadyButOperationFails)
{
  this->sut_.is_ready = true;
  this->sut_.value = Base::kMaxValue;
  const auto result = this->sut_.IncrementValueSafe();
  ASSERT_HAS_VALUE(result);
  EXPECT_EQ(*result, false);
  EXPECT_EQ(this->sut_.value, Base::kMaxValue);
}

TYPED_TEST(SafeCallValidTest, HasBigValueWhenReadyAndTrue)
{
  this->sut_.is_ready = true;
  this->sut_.value = Base::kBigValue + 1;
  const auto result = this->sut_.HasBigValueSafe();
  EXPECT_TRUE(result);
}

TYPED_TEST(SafeCallValidTest, HasBigValueWhenReadyAndFalse)
{
  this->sut_.is_ready = true;
  this->sut_.value = Base::kBigValue - 1;
  const auto result = this->sut_.HasBigValueSafe();
  EXPECT_FALSE(result);
}

TYPED_TEST(SafeCallValidTest, OperationThrowsException)
{
  this->sut_.is_ready = true;
  this->sut_.value = Base::kMaxValue;

  if constexpr (requires { this->sut_.IncrementValueOrThrowSafe(); }) {
    const auto result = this->sut_.IncrementValueOrThrowSafe();
    EXPECT_FALSE(result.has_value());
    EXPECT_EQ(this->sut_.value, Base::kMaxValue);

    if constexpr (oxygen::HasLogSafeCallError<TypeParam>) {
      ExpectLogMessage("Simulated runtime error during increment", [&] -> void {
        this->sut_.is_ready = true;
        this->sut_.value = Base::kMaxValue;
        [[maybe_unused]] const auto res
          = this->sut_.IncrementValueOrThrowSafe();
      });
    }
  } else {
    GTEST_SKIP() << "IncrementValueOrThrowSafe not implemented for this type";
  }
}

// -----------------------------------------------------------------------------
// Test Cases: Validation Fails
// ----------------------------------------------------------------------------/

TYPED_TEST(SafeCallInvalidTest, GetValueWhenNotReady)
{
  this->sut_.is_ready = false;
  const auto result = this->sut_.GetValueSafe();
  EXPECT_FALSE(result.has_value());

  if constexpr (oxygen::HasLogSafeCallError<TypeParam>) {
    ExpectLogMessage("Error: Component not ready", [&] -> void {
      this->sut_.is_ready = false;
      [[maybe_unused]] const auto res = this->sut_.GetValueSafe();
    });
  }
}

TYPED_TEST(SafeCallInvalidTest, IncrementValueWhenNotReady)
{
  this->sut_.is_ready = false;
  this->sut_.value = 5;
  const auto result = this->sut_.IncrementValueSafe();
  EXPECT_FALSE(result.has_value());
  EXPECT_EQ(this->sut_.value, 5);

  if constexpr (oxygen::HasLogSafeCallError<TypeParam>) {
    ExpectLogMessage("Error: Component not ready", [&] -> void {
      this->sut_.is_ready = false;
      this->sut_.value = 5;
      [[maybe_unused]] const auto res = this->sut_.IncrementValueSafe();
    });
  }
}

TYPED_TEST(SafeCallInvalidTest, HasBigValueWhenNotReady)
{
  this->sut_.is_ready = false;
  this->sut_.value = Base::kBigValue + 1;
  const auto result = this->sut_.HasBigValueSafe();
  EXPECT_FALSE(result);

  if constexpr (oxygen::HasLogSafeCallError<TypeParam>) {
    ExpectLogMessage("Error: Component not ready", [&] -> void {
      this->sut_.is_ready = false;
      this->sut_.value = Base::kBigValue + 1;
      [[maybe_unused]] const auto res = this->sut_.HasBigValueSafe();
    });
  }
}

TYPED_TEST(SafeCallInvalidTest, GetValueWhenValueOutOfRangeNegative)
{
  this->sut_.is_ready = true;
  this->sut_.value = Base::kNegativeValue;
  const auto result = this->sut_.GetValueSafe();

  EXPECT_FALSE(result.has_value());

  if constexpr (oxygen::HasLogSafeCallError<TypeParam>) {
    ExpectLogMessage("Error: Value out of range", [&] -> void {
      this->sut_.is_ready = true;
      this->sut_.value = Base::kNegativeValue;
      [[maybe_unused]] const auto res = this->sut_.GetValueSafe();
    });
  }
}

TYPED_TEST(SafeCallInvalidTest, GetValueWhenValueOutOfRangePositive)
{
  this->sut_.is_ready = true;
  this->sut_.value = Base::kMaxValue + 1;
  const auto result = this->sut_.GetValueSafe();

  EXPECT_FALSE(result.has_value());

  if constexpr (oxygen::HasLogSafeCallError<TypeParam>) {
    ExpectLogMessage("Error: Value out of range", [&] -> void {
      this->sut_.is_ready = true;
      this->sut_.value = Base::kMaxValue + 1;
      [[maybe_unused]] const auto res = this->sut_.GetValueSafe();
    });
  }
}

TYPED_TEST(SafeCallInvalidTest, IncrementValueWhenValueOutOfRange)
{
  this->sut_.is_ready = true;
  this->sut_.value = Base::kMaxValue + 1;
  const auto result = this->sut_.IncrementValueSafe();

  EXPECT_FALSE(result.has_value());
  EXPECT_EQ(this->sut_.value, Base::kMaxValue + 1);

  if constexpr (oxygen::HasLogSafeCallError<TypeParam>) {
    ExpectLogMessage("Error: Value out of range", [&] -> void {
      this->sut_.is_ready = true;
      this->sut_.value = Base::kMaxValue + 1;
      [[maybe_unused]] const auto res = this->sut_.IncrementValueSafe();
    });
  }
}

TYPED_TEST(SafeCallInvalidTest, HasBigValueWhenValueOutOfRange)
{
  this->sut_.is_ready = true;
  this->sut_.value = Base::kMaxValue + 1;
  const auto result = this->sut_.HasBigValueSafe();

  EXPECT_FALSE(result);

  if constexpr (oxygen::HasLogSafeCallError<TypeParam>) {
    ExpectLogMessage("Error: Value out of range", [&] -> void {
      this->sut_.is_ready = true;
      this->sut_.value = Base::kMaxValue + 1;
      [[maybe_unused]] const auto res = this->sut_.HasBigValueSafe();
    });
  }
}

// -----------------------------------------------------------------------------
// Test Cases: What throws
// ----------------------------------------------------------------------------/

//! Remembers what it is told.
struct Listener {
  auto LogSafeCallError(const char* const reason) const -> void
  {
    heard->emplace_back(reason);
  }
  std::vector<std::string>* heard;
};

class SafeCallThrowTest : public ::testing::Test {
protected:
  static auto Accept(const Listener& /*target*/) -> std::optional<std::string>
  {
    return std::nullopt;
  }

  std::vector<std::string> heard_;
  Listener listener_ { .heard = &heard_ };
};

NOLINT_TEST_F(SafeCallThrowTest, ValidatorThatThrowsStopsTheOperation)
{
  bool ran = false;
  const auto result = oxygen::SafeCall(
    listener_,
    [](const Listener& /*target*/) -> std::optional<std::string> {
      throw std::runtime_error("cannot tell");
    },
    [&](const Listener& /*target*/) -> bool { return ran = true; });

  EXPECT_FALSE(result.has_value());
  EXPECT_FALSE(ran);
  EXPECT_THAT(heard_, ::testing::ElementsAre("cannot tell"));
}

NOLINT_TEST_F(SafeCallThrowTest, OperationWithoutResultMayThrow)
{
  const auto done = oxygen::SafeCall(
    listener_, Accept, [](const Listener& /*target*/) -> void { });
  const auto failed = oxygen::SafeCall(
    listener_, Accept, [](const Listener& /*target*/) -> void {
      throw std::runtime_error("out of fuel");
    });

  EXPECT_TRUE(done.has_value());
  EXPECT_FALSE(failed.has_value());
  EXPECT_THAT(heard_, ::testing::ElementsAre("out of fuel"));
}

NOLINT_TEST_F(SafeCallThrowTest, WhatIsNoStandardExceptionIsCaughtToo)
{
  const auto result = oxygen::SafeCall(
    listener_, Accept, [](const Listener& /*target*/) -> bool {
      throw 42; // NOLINT(*-exception-baseclass, *-magic-numbers)
    });

  EXPECT_FALSE(result.has_value());
  EXPECT_THAT(heard_, ::testing::ElementsAre("unknown exception"));
}

// -----------------------------------------------------------------------------
// Test Cases: With a state
// ----------------------------------------------------------------------------/

class SafeCallWithStateTest : public SafeCallThrowTest {
protected:
  struct State {
    int fuel { 0 };
  };

  static auto Refuel(State& state) -> std::optional<std::string>
  {
    state.fuel = kFuel;
    return std::nullopt;
  }

  static constexpr int kFuel = 7;
};

NOLINT_TEST_F(SafeCallWithStateTest, OperationGetsWhatTheValidatorFound)
{
  EXPECT_EQ(oxygen::SafeCallWithState<State>(listener_, Refuel,
              [](const State& state) -> int { return state.fuel; }),
    kFuel);
  EXPECT_THAT(heard_, ::testing::IsEmpty());
}

NOLINT_TEST_F(SafeCallWithStateTest, FailureGivesAnEmptyResult)
{
  const auto refuse
    = [](State& /*state*/) -> std::optional<std::string> { return "no pump"; };
  const auto drain = [](const State& state) -> int { return state.fuel; };
  const auto burst = [](const State& /*state*/) -> std::optional<int> {
    throw std::runtime_error("burst");
  };

  EXPECT_EQ(oxygen::SafeCallWithState<State>(listener_, refuse, drain), 0);
  EXPECT_FALSE(
    oxygen::SafeCallWithState<State>(listener_, Refuel, burst).has_value());
  EXPECT_THAT(heard_, ::testing::ElementsAre("no pump", "burst"));
}

// -----------------------------------------------------------------------------
// Test Cases: All kinds of callables and results
// ----------------------------------------------------------------------------/

class SafeCallCallableTest : public SafeCallWithStateTest { };

NOLINT_TEST_F(SafeCallCallableTest, CallablesThatCannotThrowRunAndFailTheSame)
{
  const auto accept
    = [](State& /*state*/) noexcept -> std::optional<std::string> {
    return std::nullopt;
  };
  const auto refuse
    = [](State& /*state*/) noexcept -> std::optional<std::string> {
    return "no pump";
  };
  const auto answer = [](State& /*state*/) noexcept -> int { return kFuel; };

  EXPECT_EQ(oxygen::SafeCallWithState<State>(listener_, accept, answer), kFuel);
  EXPECT_EQ(oxygen::SafeCallWithState<State>(listener_, refuse, answer), 0);
  EXPECT_THAT(heard_, ::testing::ElementsAre("no pump"));
}

NOLINT_TEST_F(SafeCallCallableTest, ResultsThatCannotBeCopiedAreGivenOut)
{
  const auto target = oxygen::SafeCall(
    listener_, Accept, [](const Listener& /*target*/) -> std::unique_ptr<int> {
      return std::make_unique<int>(kFuel);
    });
  const auto state = oxygen::SafeCallWithState<State>(
    listener_, Refuel, [](const State& found) -> std::unique_ptr<int> {
      return std::make_unique<int>(found.fuel);
    });

  ASSERT_HAS_VALUE(target);
  ASSERT_NE(*target, nullptr);
  EXPECT_EQ(**target, kFuel);
  ASSERT_NE(state, nullptr);
  EXPECT_EQ(*state, kFuel);
}

NOLINT_TEST_F(SafeCallCallableTest, CallablesMayBeMovedFromAndChangeThemselves)
{
  auto cargo = std::make_unique<int>(kFuel);
  auto checks = 0;
  const auto delivered = oxygen::SafeCallWithState<State>(
    listener_,
    [&checks, seen = 0](
      State& /*state*/) mutable -> std::optional<std::string> {
      checks = ++seen;
      return std::nullopt;
    },
    [cargo = std::move(cargo)](State& /*state*/) mutable
      -> std::unique_ptr<int> { return std::move(cargo); });

  EXPECT_EQ(checks, 1);
  ASSERT_NE(delivered, nullptr);
  EXPECT_EQ(*delivered, kFuel);
}

NOLINT_TEST_F(SafeCallCallableTest, StateCallWithoutResultRunsOrIsReported)
{
  auto burnt = 0;
  oxygen::SafeCallWithState<State>(
    listener_, Refuel, [&](const State& state) -> void { burnt = state.fuel; });
  oxygen::SafeCallWithState<State>(listener_, Refuel,
    [](const State& /*state*/) -> void { throw std::runtime_error("burst"); });

  EXPECT_EQ(burnt, kFuel);
  EXPECT_THAT(heard_, ::testing::ElementsAre("burst"));
}

} // namespace
