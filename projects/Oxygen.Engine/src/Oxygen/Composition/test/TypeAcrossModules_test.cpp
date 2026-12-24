//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <memory>

#include <Harbour.h>

#include <Oxygen/Composition/TypeQueries.h>
#include <Oxygen/Composition/TypeSystem.h>
#include <Oxygen/Composition/Typed.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/LoadedModule.h>

using oxygen::As;
using oxygen::composition::testing::Event;
using oxygen::composition::testing::kModuleApiFunction;
using oxygen::composition::testing::Machine;
using oxygen::composition::testing::ModuleApi;
using oxygen::composition::testing::Winch;
using oxygen::testing::LoadedModule;

namespace {

//! One of the modules of this test, with what it offers.
class TypeModule {
public:
  explicit TypeModule(const char* path)
    : module_(path)
  {
    if (const auto get = module_.Get<const ModuleApi*()>(kModuleApiFunction)) {
      api_ = get();
    }
  }

  [[nodiscard]] auto IsLoaded() const -> bool { return api_ != nullptr; }
  auto operator->() const -> const ModuleApi* { return api_; }

private:
  LoadedModule module_;
  const ModuleApi* api_ { nullptr };
};

class TypeAcrossModulesTest : public testing::Test {
protected:
  using Owned = std::unique_ptr<Machine, void (*)(Machine*)>;

  auto SetUp() -> void override
  {
    ASSERT_TRUE(a_.IsLoaded());
    ASSERT_TRUE(b_.IsLoaded());
  }

  // NOLINTBEGIN(*-non-private-member-variables-in-classes)
  const TypeModule a_ { OXYGEN_TEST_MODULE_A };
  const TypeModule b_ { OXYGEN_TEST_MODULE_B };
  // NOLINTEND(*-non-private-member-variables-in-classes)
};

//! The modules were compiled with the header from two folders.
NOLINT_TEST_F(TypeAcrossModulesTest, PublicClassHasOneTypeEverywhere)
{
  EXPECT_EQ(a_->winch_type(), Winch::ClassTypeId());
  EXPECT_EQ(b_->winch_type(), Winch::ClassTypeId());
  EXPECT_EQ(a_->event_type(), Event<Event<Winch>>::ClassTypeId());
  EXPECT_EQ(b_->event_type(), Event<Event<Winch>>::ClassTypeId());
}

NOLINT_TEST_F(TypeAcrossModulesTest, ObjectOfAnotherModuleIsFoundAndUsable)
{
  const Owned machine(b_->make_winch(), b_->destroy);

  const auto winch = As<Winch>(*machine);
  ASSERT_TRUE(winch);
  EXPECT_EQ(winch->force, 3);
}

NOLINT_TEST_F(TypeAcrossModulesTest, PrivateClassesWithOneNameAreTwoTypes)
{
  const Owned of_a(a_->make_allocator(), a_->destroy);
  const Owned of_b(b_->make_allocator(), b_->destroy);

  EXPECT_EQ(of_a->GetTypeNamePretty(), of_b->GetTypeNamePretty());
  EXPECT_EQ(a_->value_of(*of_a), 7);
  EXPECT_EQ(a_->value_of(*of_b), -1);
  EXPECT_EQ(b_->value_of(*of_b), 9);
  EXPECT_EQ(b_->value_of(*of_a), -1);
}

NOLINT_TEST_F(TypeAcrossModulesTest, TemplateOfPrivateClassIsPrivateToo)
{
  EXPECT_NE(a_->private_event_type(), b_->private_event_type());
}

NOLINT_TEST(TypeModuleReloadTest, TypesStayWhenModuleIsLoadedAgain)
{
  auto event = oxygen::kInvalidTypeId;
  auto allocator = oxygen::kInvalidTypeId;
  {
    const TypeModule module(OXYGEN_TEST_MODULE_B);
    ASSERT_TRUE(module.IsLoaded());
    event = module->event_type();
    allocator = module->allocator_type();
  }
  const auto name = oxygen::TypeRegistry::Get().GetTypeNamePretty(allocator);
  EXPECT_TRUE(name.ends_with("::Allocator"));

  const TypeModule again(OXYGEN_TEST_MODULE_B);
  ASSERT_TRUE(again.IsLoaded());
  EXPECT_EQ(again->event_type(), event);
  // It may be another number, but never that of another class.
  EXPECT_NE(again->allocator_type(), event);
  EXPECT_NE(again->allocator_type(), Winch::ClassTypeId());
}

//! Loads the module in the process that is to die, and in no other.
auto AskSecondCopy() -> void
{
  const auto known = Winch::ClassTypeId();
  const LoadedModule module(OXYGEN_TEST_MODULE_SECOND_COPY);
  const auto ask = module.Get<oxygen::TypeId()>("AskSecondCopy");
  EXPECT_EQ(ask(), known);
}

NOLINT_TEST(TypeRegistryCopyDeathTest, SecondCopyStopsTheProgram)
{
  NOLINT_EXPECT_DEATH(AskSecondCopy(),
    "OxygenGlobalTypeRegistry.*second copy.*SecondCopy.*Oxygen.Composition");
}

} // namespace
