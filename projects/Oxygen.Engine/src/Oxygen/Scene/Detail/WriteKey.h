//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <optional>
#include <utility>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Composition/Typed.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Types/RuntimeScriptSlotId.h>

namespace oxygen::scene {
class ISceneObserver;
class Scene;
template <typename Derived, typename Owner> class SubInterfaceBase;
} // namespace oxygen::scene

namespace oxygen::scene::detail {

//! What a function of a component asks for before it changes the component.
/*!
 Only the scene, and the base class of the interfaces of a scene and its nodes,
 can make a key.
 That base class makes one in a single place, `Write`, which also notes the
 change. So whoever has a component can read it, and nobody can change it
 without the scene knowing.

 A key cannot be kept or passed on.
*/
class WriteKey final {
  template <typename Derived, typename Owner>
  friend class oxygen::scene::SubInterfaceBase;
  friend class oxygen::scene::Scene;

  explicit constexpr WriteKey() noexcept = default;

public:
  ~WriteKey() = default;

  OXYGEN_MAKE_NON_COPYABLE(WriteKey)
  OXYGEN_MAKE_NON_MOVABLE(WriteKey)
};

// What the scene notes.
struct CreatedChange { };
struct DestroyedChange { };
struct ParentChange { };
struct FlagsChange { };
struct PlaceChange {
  //! Who did it, when it need not be told.
  observer_ptr<const ISceneObserver> writer;
};
struct TeleportChange { };
struct LookChange { };
struct EffectChange { };
struct LightChange {
  TypeId light;
};
//! The change of one kind of light.
template <typename Light> struct LightKindChange : LightChange {
  LightKindChange()
    : LightChange { .light = Light::ClassTypeId() }
  {
  }
};
struct SlotChange {
  enum class Kind : std::uint8_t {
    kStarted,
    kChanged,
    kStopped,
  };
  RuntimeScriptSlotId slot;
  Kind kind { Kind::kStarted };
};
struct EnvironmentChange {
  TypeId system;
};
//! The change of one system of the environment.
template <typename System> struct SystemChange : EnvironmentChange {
  SystemChange()
    : EnvironmentChange { .system = System::ClassTypeId() }
  {
  }
};
//! It has changed, and nobody has to be told.
struct NotNoted { };

//! What became of an edit, as the component says it.
/*!
 @tparam Change What the scene notes when there was one. A function that can
   change nothing that somebody has to know says `NotNoted`.
*/
template <typename Change> class [[nodiscard]] WriteResult {
public:
  //! The component cannot take this, and is as before.
  static auto Refused(EditError why) -> WriteResult
  {
    auto result = WriteResult {};
    result.refusal_ = std::move(why);
    return result;
  }

  //! It had this already. Nobody has to know.
  static auto Same() -> WriteResult { return {}; }

  static auto Changed(Change change = {}) -> WriteResult
  {
    auto result = WriteResult {};
    result.change_ = std::move(change);
    return result;
  }

  [[nodiscard]] auto Refusal() const noexcept -> const std::optional<EditError>&
  {
    return refusal_;
  }

  //! Empty when it was refused, or made no difference.
  [[nodiscard]] auto GetChange() const noexcept -> const std::optional<Change>&
  {
    return change_;
  }

private:
  std::optional<EditError> refusal_;
  std::optional<Change> change_;
};

//! A component that says, as `Change`, what the scene notes when it comes to a
//! node or goes from it. It can only come and go with a `WriteKey`.
template <typename T>
concept IsNoted = requires { typename T::Change; };

} // namespace oxygen::scene::detail
