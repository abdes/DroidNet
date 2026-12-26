//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>
#include <string_view>
#include <type_traits>
#include <utility>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/SafeCall.h>
#include <Oxygen/Scene/Detail/WriteKey.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/api_export.h>

namespace oxygen::scene {

namespace detail {
  //! Says in the log and to who asked why an edit was refused. Returns false.
  OXGN_SCN_API auto RefuseEdit(
    std::string_view owner, EditError why, EditError* error) noexcept -> bool;
} // namespace detail

//! Base of all interfaces that change something of a scene.
/*!
 @tparam Owner What the interface belongs to, a `SceneNode` or a `Scene`. It
   says what has to be there before an edit, with `MustExist` and `MustHave`,
   and notes the changes.
*/
template <typename Derived, typename Owner> class SubInterfaceBase {
protected:
  // Not private: `SettingsInterface` is between this class and `Derived`.
  // NOLINTNEXTLINE(bugprone-crtp-constructor-accessibility)
  explicit SubInterfaceBase(Owner& owner) noexcept
    : owner_(&owner)
  {
  }

  // Access to the owner for derived classes
  Owner* owner_ { nullptr }; // NOLINT(*-non-private-member-*)

  //! @param error Receives why it failed; may be null.
  template <typename Validator, typename Func>
  auto SafeCall(Validator&& validator, Func&& func,
    EditError* const error = nullptr) const noexcept
  {
    if (error != nullptr) {
      *error = {};
    }
    const auto report = typename Owner::SafeCallReport {
      .owner = observer_ptr<const Owner> { owner_ },
      .error = error,
    };
    return SafeCallWithState<typename Derived::SafeCallState>(
      report, std::forward<Validator>(validator), std::forward<Func>(func));
  }

  //! Changes the component of the interface. This is the only way to do it.
  /*!
   Calls `edit`, a function of the component that asks for a `detail::WriteKey`,
   and notes the change that it returns. An interface cannot make a key itself,
   so none of its functions can forget to note what it did.

   @param error Receives why it was refused; may be null.
   @return False when the owner is not valid any more, or the component refused.
  */
  template <typename Validator, typename Edited, typename Edit,
    typename... Args>
  auto TryWrite(Validator validator, EditError* const error,
    Edit Edited::* const edit, Args&&... args) noexcept -> bool
  {
    using State = Derived::SafeCallState;
    const auto write = [&](const State& state) -> bool {
      const auto result = (state.GetComponent().*edit)(
        detail::WriteKey {}, std::forward<Args>(args)...);
      if (const auto& refusal = result.Refusal()) {
        return Refuse(*refusal, error);
      }
      if (const auto& change = result.GetChange()) {
        owner_->NoteChange(state.GetHolder(), *change);
      }
      return true;
    };
    return SafeCall(std::move(validator), write, error);
  }

  //! The same for who does not ask why it was refused.
  template <typename Validator, typename Edited, typename Edit,
    typename... Args>
  auto Write(Validator validator, Edit Edited::* const edit,
    Args&&... args) noexcept -> bool
  {
    return TryWrite(
      std::move(validator), nullptr, edit, std::forward<Args>(args)...);
  }

  //! Says why an edit was refused, in the log and to who asked for it.
  //! Returns false.
  auto Refuse(EditError why, EditError* const error) const noexcept -> bool
  {
    return detail::RefuseEdit(owner_->GetName(), std::move(why), error);
  }

  //! Adds a component to what the owner has, and notes the change that it
  //! names.
  template <detail::IsNoted T, typename Holder, typename... Args>
  auto AttachComponent(Holder& holder, Args&&... args) -> void
  {
    holder.template AddComponent<T>(
      detail::WriteKey {}, std::forward<Args>(args)...);
    owner_->NoteChange(holder, typename T::Change {});
  }

  //! Removes a component, and notes the change that it names.
  template <detail::IsNoted T, typename Holder>
  auto DetachComponent(Holder& holder) -> void
  {
    holder.template RemoveComponent<T>(detail::WriteKey {});
    owner_->NoteChange(holder, typename T::Change {});
  }

  //! Removes a component. False when there is none.
  template <detail::IsNoted T> auto TryDetach() noexcept -> bool
  {
    using State = Derived::SafeCallState;
    return SafeCall(owner_->MustExist(), [&](const State& state) -> bool {
      auto& holder = state.GetHolder();
      if (!holder.template HasComponent<T>()) {
        return false;
      }
      DetachComponent<T>(holder);
      return true;
    });
  }

  //! Exchanges a component, and notes the changes that the two name.
  template <detail::IsNoted Old, detail::IsNoted New, typename Holder,
    typename... Args>
  auto ReplaceComponent(Holder& holder, Args&&... args) -> void
  {
    holder.template ReplaceComponent<Old, New>(
      detail::WriteKey {}, std::forward<Args>(args)...);
    owner_->NoteChange(holder, typename Old::Change {});
    owner_->NoteChange(holder, typename New::Change {});
  }
};

//! Base of the interfaces that set a struct of settings.
/*!
 This is what lights, cameras, fog and the systems of the environment have in
 common: the thing is given to its owner, exchanged and changed here, and
 nowhere else. The settings are checked together. When they are refused,
 everything is as it was before, and `error` says why.

 @tparam T The component, whose `Settings` can be set.
*/
template <typename Derived, typename Owner, typename T>
class SettingsInterface : public SubInterfaceBase<Derived, Owner> {
public:
  //! What it edits.
  using Target = T;
  using Settings = T::Settings;

  //! Gives it to the owner. Refused when there is one, of whatever kind.
  OXGN_SCN_API auto Attach(
    const Settings& settings = {}, EditError* error = nullptr) noexcept -> bool;

  //! Gives it to the owner with the usual settings, when there is none.
  OXGN_SCN_API auto Ensure() noexcept -> bool;

  //! Gives it to the owner, in the place of the one that it has, if any.
  OXGN_SCN_API auto Replace(
    const Settings& settings, EditError* error = nullptr) noexcept -> bool;

  //! Changes all settings of the one that is there.
  OXGN_SCN_API auto Set(
    const Settings& settings, EditError* error = nullptr) noexcept -> bool;

  //! Takes it away, if there is one of this kind.
  OXGN_SCN_API auto Detach() noexcept -> bool;

  //! The settings that it has now; nothing when there is none of this kind.
  [[nodiscard]] auto GetSettings() const -> std::optional<Settings>
  {
    const auto now = this->owner_->template Read<T>();
    return now ? std::optional { now->get().GetSettings() } : std::nullopt;
  }

  using SafeCallState = Owner::template ComponentCallState<T>;

protected:
  //! Sets what \p edit makes of the settings that it has now.
  template <typename Edit>
  auto Change(const Edit& edit, EditError* const error) noexcept -> bool
  {
    auto settings = GetSettings().value_or(Settings {});
    edit(settings);
    return Set(settings, error);
  }

  //! Sets one of the settings.
  template <typename V>
  auto Change(V Settings::* const setting, const std::type_identity_t<V>& value,
    EditError* const error) noexcept -> bool
  {
    return Change(
      [&](Settings& settings) -> void { settings.*setting = value; }, error);
  }

private:
  friend Derived;

  explicit SettingsInterface(Owner& owner) noexcept
    : SubInterfaceBase<Derived, Owner>(owner)
  {
  }

  //! Whether nothing else in the scene has what only one can have.
  auto IsFree(const Settings& settings, EditError* error) const noexcept
    -> bool;
};

} // namespace oxygen::scene
