//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <sstream>
#include <string>

#include "./BaseCompositionTest.h"

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Composition/Component.h>
#include <Oxygen/Composition/ComponentMacros.h>
#include <Oxygen/Composition/Composition.h>
#include <Oxygen/Composition/Typed.h>
#include <Oxygen/Composition/TypedObject.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/ScopedLogCapture.h>

using oxygen::TypeId;
using oxygen::testing::ScopedLogCapture;
using testing::HasSubstr;

namespace {

class SimpleComponent1 final : public oxygen::Component {
  OXYGEN_COMPONENT(SimpleComponent1)
};

class SimpleComponent2 final : public oxygen::Component {
  OXYGEN_COMPONENT(SimpleComponent2)
};

class PooledComponent final : public oxygen::Component {
  OXYGEN_POOLED_COMPONENT(PooledComponent)
  OXYGEN_COMPONENT_REQUIRES(SimpleComponent1)
public:
  explicit PooledComponent(int v)
    : value_(v)
  {
  }
  int value_;
};

class NonPooledComponent final : public oxygen::Component {
  OXYGEN_COMPONENT(NonPooledComponent)
  OXYGEN_COMPONENT_REQUIRES(SimpleComponent1, SimpleComponent2)
public:
  explicit NonPooledComponent(int v)
    : value_(v)
  {
  }
  int value_;
};

class TestComposition : public oxygen::Composition {
  OXYGEN_TYPED(TestComposition)
public:
  using Base = Composition;

  // Expose protected methods for testing
  using Base::AddComponent;
  using Base::RemoveComponent;
  using Base::ReplaceComponent;
};

class PrintAndDebugTest
  : public oxygen::composition::testing::BaseCompositionTest {
protected:
  auto SetUp() -> void override
  {
    composition_.AddComponent<SimpleComponent1>();
    composition_.AddComponent<SimpleComponent2>();
    composition_.AddComponent<PooledComponent>(1);
    composition_.AddComponent<NonPooledComponent>(2);
  }

  TestComposition composition_;
};

//! Each component is there with its name, and with what it needs.
auto ShowsEverything() -> testing::Matcher<std::string>
{
  return testing::AllOf(HasSubstr("TestComposition"),
    HasSubstr("has 4 components"), HasSubstr("SimpleComponent2\n"),
    testing::ContainsRegex("::PooledComponent, needs .*SimpleComponent1"),
    testing::ContainsRegex(
      "NonPooledComponent, needs .*SimpleComponent1, .*SimpleComponent2"));
}

NOLINT_TEST_F(PrintAndDebugTest, PrintsEachComponentAndWhatItNeeds)
{
  std::ostringstream out;
  composition_.PrintComponents(out);
  EXPECT_THAT(out.str(), ShowsEverything());
}

NOLINT_TEST_F(PrintAndDebugTest, LogsEachComponentAndWhatItNeeds)
{
  loguru::g_global_verbosity = loguru::Verbosity_INFO;
  const ScopedLogCapture capture;
  composition_.LogComponents();
  EXPECT_THAT(capture.Text(), ShowsEverything());
}

} // namespace
