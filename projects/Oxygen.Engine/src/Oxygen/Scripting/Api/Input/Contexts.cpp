//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Content/IAssetLoader.h>
#include <Oxygen/Content/InputContextHydration.h>
#include <Oxygen/Data/InputMappingContextAsset.h>
#include <Oxygen/Engine/IAsyncEngine.h>
#include <Oxygen/Input/InputSystem.h>
#include <Oxygen/Scripting/Api/Input/Contexts.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Refusal.h>

namespace oxygen::scripting::api::input {

namespace {

  using Answer = Result<void, Refusal>;

  constexpr auto kNoInput = Refusal { .why = "the engine runs without input" };

  auto FindInput(const Asking& now) -> observer_ptr<engine::InputSystem>
  {
    const auto input = now.Engine().GetModule<engine::InputSystem>();
    return input ? observer_ptr { &input->get() } : nullptr;
  }

} // namespace

auto GetIsActive(const Asking& now, const InputContext& self) -> bool
{
  const auto input = FindInput(now);
  return input != nullptr && input->IsMappingContextActive(self.Key());
}

auto Activate(const Asking& now, const InputContext& self)
  -> Result<void, Refusal>
{
  const auto input = FindInput(now);
  if (input == nullptr) {
    return Err(kNoInput);
  }
  if (const auto context = input->GetMappingContextByKey(self.Key())) {
    input->ActivateMappingContext(context);
    return Answer::Ok();
  }
  // A set that nobody has started yet. It is loaded with the scene, since it is
  // a parameter of a script.
  const auto loader = now.Engine().GetAssetLoader();
  const auto asset = loader != nullptr
    ? loader->GetInputMappingContextAsset(self.Key())
    : nullptr;
  if (asset == nullptr) {
    return Err(Refusal { .why = "the set of keys is not loaded" });
  }
  if (!content::StartInputContext(
        { .asset = asset, .priority = asset->GetDefaultPriority() }, *loader,
        *input)) {
    return Err(Refusal {
      .why = "the set of keys uses an action that is not loaded; see the log",
    });
  }
  return Answer::Ok();
}

auto Deactivate(const Asking& now, const InputContext& self)
  -> Result<void, Refusal>
{
  const auto input = FindInput(now);
  if (input == nullptr) {
    return Err(kNoInput);
  }
  if (const auto context = input->GetMappingContextByKey(self.Key())) {
    input->DeactivateMappingContext(context);
  }
  return Answer::Ok();
}

} // namespace oxygen::scripting::api::input
