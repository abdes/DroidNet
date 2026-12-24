//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <atomic>
#include <cstdint>

#include <Oxygen/Base/Platforms.h>
#include <Oxygen/Base/api_export.h>

namespace oxygen {

//! What one copy of the code of a global object tells the other copies.
struct GlobalEntry {
  void* (*instance)(); //!< Makes the object when it is first asked for.
  std::uint32_t version; //!< Raised by people when the class changes.
  std::uint32_t size;
  std::uint32_t debug_level; //!< Of the standard library.
};
using GlobalEntryFunction = const GlobalEntry* (*)();

//! What one copy knows of itself. `OXYGEN_TRULY_GLOBAL` makes it.
struct GlobalDeclaration {
  const char* entry_name; //!< A C name, so all compilers write the same one.
  const GlobalEntry* own_entry;
  std::atomic<void*>& (*found)(); //!< Where the object is remembered.
};

//! What it means that another module has a copy of the code too.
enum class OtherCopies : std::uint8_t {
  kJoin, //!< All copies use the object of the first one.
  kRefuse, //!< It is a mistake, and stops the program.
};

namespace detail {
  //! Finds the one object among all modules of the program.
  /*!
   Never returns null. It stops the program instead of giving a second object.
  */
  OXGN_BASE_NDAPI auto FindGlobalInstance(
    const GlobalDeclaration& declaration, OtherCopies others) -> void*;

#if defined(_ITERATOR_DEBUG_LEVEL)
  inline constexpr std::uint32_t kLibraryDebugLevel = _ITERATOR_DEBUG_LEVEL;
#elif defined(_GLIBCXX_DEBUG)
  inline constexpr std::uint32_t kLibraryDebugLevel = 1;
#else
  inline constexpr std::uint32_t kLibraryDebugLevel = 0;
#endif
} // namespace detail

//! Get an object of which there is one in the whole program.
/*!
 It does not matter how many modules have a copy of its code, or how they are
 linked. The first copy provides the object, and its module is never unloaded
 after that.

 The program stops when the copies were not built alike, and when there is
 another copy although `others` refuses it. The message has both modules.

 @param declaration What `OXYGEN_TRULY_GLOBAL` has made for the class
 @param others What to do with other copies of the code

 Thread-safe. After the first call, it only reads a pointer.

 @see OXYGEN_TRULY_GLOBAL
*/
template <typename T>
[[nodiscard]] auto GetTrulySingleInstance(const GlobalDeclaration& declaration,
  const OtherCopies others = OtherCopies::kJoin) -> T&
{
  auto& found = declaration.found();
  if (auto* const instance = found.load(std::memory_order_acquire)) {
    return *static_cast<T*>(instance);
  }
  // No lock: the search can start a module that asks for the same object, on
  // this thread. Whoever searches at the same time finds the same one.
  auto* const instance = detail::FindGlobalInstance(declaration, others);
  found.store(instance, std::memory_order_release);
  return *static_cast<T*>(instance);
}

} // namespace oxygen

#ifdef OXYGEN_WINDOWS
#  define OXYGEN_EXPORT_GLOBAL_ENTRY __declspec(dllexport)
#else
#  define OXYGEN_EXPORT_GLOBAL_ENTRY __attribute__((visibility("default")))
#endif

/*!
 @def OXYGEN_TRULY_GLOBAL(type, layout_version)
 Lets all modules of the program share one object of a class. It stands outside
 of all namespaces, in the source file of the class, and never in a header.

 @param type The name of the class, without its namespaces. Two truly global
 classes cannot have the same one.
 @param layout_version Raised when the members of the class change, or what they
 mean.

 ### Example Usage
 ```cpp
 OXYGEN_TRULY_GLOBAL(HarbourClock, 1)

 auto HarbourClock::Get() -> HarbourClock&
 {
   return oxygen::GetTrulySingleInstance<HarbourClock>(kHarbourClockEntry);
 }
 ```

 @note On Linux, a program that has the code itself is linked with
 `--export-dynamic`.
*/
// NOLINTBEGIN(bugprone-macro-parentheses): it is a type, and part of names.
#define OXYGEN_TRULY_GLOBAL(type, layout_version)                              \
  static constexpr ::oxygen::GlobalEntry k##type##OwnEntry {                   \
    .instance = []() -> void* {                                                \
      static type instance;                                                    \
      return &instance;                                                        \
    },                                                                         \
    .version = (layout_version),                                               \
    .size = sizeof(type),                                                      \
    .debug_level = ::oxygen::detail::kLibraryDebugLevel,                       \
  };                                                                           \
  extern "C" OXYGEN_EXPORT_GLOBAL_ENTRY auto OxygenGlobal##type()              \
    -> const ::oxygen::GlobalEntry*                                            \
  {                                                                            \
    return &k##type##OwnEntry;                                                 \
  }                                                                            \
  static constexpr ::oxygen::GlobalDeclaration k##type##Entry {                \
    .entry_name = "OxygenGlobal" #type,                                        \
    .own_entry = &k##type##OwnEntry,                                           \
    .found = []() -> std::atomic<void*>& {                                     \
      static std::atomic<void*> found { nullptr };                             \
      return found;                                                            \
    },                                                                         \
  };
// NOLINTEND(bugprone-macro-parentheses)
