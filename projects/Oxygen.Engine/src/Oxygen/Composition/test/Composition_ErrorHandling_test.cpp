//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <functional>
#include <memory>
#include <utility>

#include "./BaseCompositionTest.h"

#include <Oxygen/Base/TypeList.h>
#include <Oxygen/Composition/Component.h>
#include <Oxygen/Composition/ComponentMacros.h>
#include <Oxygen/Composition/Composition.h>
#include <Oxygen/Composition/Typed.h>
#include <Oxygen/Testing/GTest.h>

using oxygen::TypeId;

namespace {
// Forward declare pooled type
class PooledComponent;
// TestResourceTypeList after forward declaration
using TestResourceTypeList = oxygen::TypeList<PooledComponent>;
// Full definition of pooled type
class PooledComponent final : public oxygen::Component {
  OXYGEN_POOLED_COMPONENT(PooledComponent, TestResourceTypeList)
public:
  PooledComponent() = default;
  explicit PooledComponent(int v)
    : value_(v)
  {
  }
  int value_ { 0 };
};

class ErrorHandlingTest
  : public oxygen::composition::testing::BaseCompositionTest {
protected:
  class SimpleComponent final : public oxygen::Component {
    OXYGEN_COMPONENT(SimpleComponent)
  };
  class AnotherSimpleComponent final : public oxygen::Component {
    OXYGEN_COMPONENT(AnotherSimpleComponent)
  };
  class DependentComponent final : public oxygen::Component {
    OXYGEN_COMPONENT(DependentComponent)
    OXYGEN_COMPONENT_REQUIRES(SimpleComponent)
  public:
    auto UpdateDependencies(
      const std::function<Component&(TypeId)>& get_component) noexcept
      -> void override
    {
      simple_ = &static_cast<SimpleComponent&>(
        get_component(SimpleComponent::ClassTypeId()));
    }
    SimpleComponent* simple_ { nullptr };
  };
  class TestComposition : public oxygen::Composition {
  public:
    using Base = Composition;

    // Expose protected methods for testing
    using Base::AddComponent;
    using Base::RemoveComponent;
    using Base::ReplaceComponent;
  };
  TestComposition composition_;
};

//! Remove a non-existent component should not throw.
NOLINT_TEST_F(ErrorHandlingTest, RemoveNonExistentComponent)
{
  // Act & Assert
  EXPECT_NO_THROW(composition_.RemoveComponent<SimpleComponent>())
    << "Removing non-existent component should not throw";
}

//! Replace a non-existent component should throw.
NOLINT_TEST_F(ErrorHandlingTest, ReplaceNonExistentComponent)
{
  // Act & Assert
  EXPECT_THROW(
    composition_.ReplaceComponent<SimpleComponent>(), oxygen::ComponentError)
    << "Replacing non-existent component should throw";
}

//! Removing a component twice should not throw.
NOLINT_TEST_F(ErrorHandlingTest, RemoveComponentTwice)
{
  // Arrange
  composition_.AddComponent<SimpleComponent>();
  composition_.RemoveComponent<SimpleComponent>();
  // Act & Assert
  EXPECT_NO_THROW(composition_.RemoveComponent<SimpleComponent>())
    << "Removing already-removed component should not throw";
}

//! Add, remove, and re-add a component should succeed.
NOLINT_TEST_F(ErrorHandlingTest, AddRemoveReAddComponent)
{
  // Arrange
  composition_.AddComponent<SimpleComponent>();
  composition_.RemoveComponent<SimpleComponent>();
  // Act & Assert
  EXPECT_NO_THROW(composition_.AddComponent<SimpleComponent>())
    << "Should be able to re-add a component after removal";
}

//! Replace a component with a different type should succeed if not required by
//! others.
NOLINT_TEST_F(
  ErrorHandlingTest, ReplaceComponentWithDifferentTypeAllowedIfNoDependents)
{
  // Arrange
  composition_.AddComponent<SimpleComponent>();
  // Act & Assert
  // Use another non-pooled type for replacement
  EXPECT_NO_THROW(
    (composition_.ReplaceComponent<SimpleComponent, AnotherSimpleComponent>()))
    << "Replacing a component with a different type (both non-pooled) should "
       "succeed if not required by others";

  // But if we try replacing with DependentComponent, it should throw
  // since it requires SimpleComponent
  EXPECT_THROW(
    (composition_.ReplaceComponent<SimpleComponent, DependentComponent>()),
    oxygen::ComponentError)
    << "Replacing a component with another one that depends on it should throw";
}

//! Replace a component with a different type should throw if required by
//! others.
NOLINT_TEST_F(
  ErrorHandlingTest, ReplaceComponentWithDifferentTypeThrowsIfRequired)
{
  // Arrange
  composition_.AddComponent<SimpleComponent>();
  composition_.AddComponent<DependentComponent>();
  // Act & Assert
  // Use another non-pooled type for replacement
  EXPECT_THROW(
    (composition_.ReplaceComponent<SimpleComponent, DependentComponent>()),
    oxygen::ComponentError)
    << "Replacing a component with a different type (both non-pooled) should "
       "throw if required "
       "by others";
}

//! A replacement whose own dependency is missing is refused, and the old
//! component stays.
NOLINT_TEST_F(ErrorHandlingTest, ReplaceWithMissingDependencyThrows)
{
  // Arrange
  composition_.AddComponent<AnotherSimpleComponent>();
  // Act & Assert
  EXPECT_THROW(
    (composition_
        .ReplaceComponent<AnotherSimpleComponent, DependentComponent>()),
    oxygen::ComponentError);
  EXPECT_TRUE(composition_.HasComponent<AnotherSimpleComponent>());
  EXPECT_FALSE(composition_.HasComponent<DependentComponent>());
}

//! A component handed over by its base type must be of the requested type.
NOLINT_TEST_F(ErrorHandlingTest, AddComponentOfAnotherTypeThrows)
{
  // Arrange
  std::unique_ptr<oxygen::Component> other
    = std::make_unique<AnotherSimpleComponent>();
  // Act & Assert
  EXPECT_THROW(composition_.AddComponent<SimpleComponent>(std::move(other)),
    oxygen::ComponentError);
  EXPECT_FALSE(composition_.HasComponent<SimpleComponent>());
  EXPECT_FALSE(composition_.HasComponent<AnotherSimpleComponent>());
}

//! A replacement handed over by its base type must be of the requested type.
NOLINT_TEST_F(ErrorHandlingTest, ReplaceWithComponentOfAnotherTypeThrows)
{
  // Arrange
  composition_.AddComponent<SimpleComponent>();
  std::unique_ptr<oxygen::Component> other
    = std::make_unique<AnotherSimpleComponent>();
  // Act & Assert
  EXPECT_THROW(composition_.ReplaceComponent<SimpleComponent>(std::move(other)),
    oxygen::ComponentError);
  EXPECT_TRUE(composition_.HasComponent<SimpleComponent>());
  EXPECT_FALSE(composition_.HasComponent<AnotherSimpleComponent>());
}

//! A null component is refused, local or pooled.
NOLINT_TEST_F(ErrorHandlingTest, AddNullComponentThrows)
{
  // Act & Assert
  EXPECT_THROW(composition_.AddComponent<SimpleComponent>(
                 std::unique_ptr<oxygen::Component> {}),
    oxygen::ComponentError);
  EXPECT_THROW(composition_.AddComponent<PooledComponent>(
                 std::unique_ptr<PooledComponent> {}),
    oxygen::ComponentError);
  EXPECT_FALSE(composition_.HasComponent<SimpleComponent>());
  EXPECT_FALSE(composition_.HasComponent<PooledComponent>());
}

//! Adding a dependent with missing dependency should throw.
NOLINT_TEST_F(ErrorHandlingTest, AddDependentWithMissingDependencyThrows)
{
  // Act & Assert
  EXPECT_THROW(
    composition_.AddComponent<DependentComponent>(), oxygen::ComponentError)
    << "Adding dependent without dependency should throw";
}

//! Adding a duplicate component should throw.
NOLINT_TEST_F(ErrorHandlingTest, AddDuplicateComponentThrows)
{
  // Arrange
  composition_.AddComponent<SimpleComponent>();
  // Act & Assert
  EXPECT_THROW(
    composition_.AddComponent<SimpleComponent>(), oxygen::ComponentError)
    << "Adding duplicate component should throw";
}

//! Getting a non-existent component should throw.
NOLINT_TEST_F(ErrorHandlingTest, GetNonExistentComponentThrows)
{
  // Act & Assert
  EXPECT_THROW(
    [[maybe_unused]] auto& _ = composition_.GetComponent<SimpleComponent>(),
    oxygen::ComponentError)
    << "Getting non-existent component should throw";
}

} // namespace
