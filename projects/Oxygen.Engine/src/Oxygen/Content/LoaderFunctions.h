//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <concepts>
#include <functional>
#include <memory>
#include <type_traits>

#include <Oxygen/Composition/TypeSystem.h>
#include <Oxygen/Content/LoaderContext.h>

namespace oxygen::content {

template <typename F>
concept LoadFunctionForStream = requires(F f, LoaderContext context) {
  {
    f(context)
  } -> std::same_as<
    std::unique_ptr<std::remove_pointer_t<decltype(f(context).get())>>>;
  requires IsTyped<std::remove_pointer_t<decltype(f(context).get())>>;
};

//! Concept for asset/resource load functions used with AssetLoader.
/*!
 A load function is registered for one asset or resource type `T`, deduced from
 its return type. It constructs and returns a fully initialized asset or
 resource from cooked bytes. An evicted object needs no cleanup function: its
 destructor does the cleanup.

 ### Load Function Requirements

 - Must be callable as `std::unique_ptr<T> f(LoaderContext)`.
 - The returned type `T` must satisfy the `IsTyped` concept.
 - Structural/data decode failures SHOULD throw `std::runtime_error` (or a

 derived exception) with actionable diagnostics.
 - Returning a null pointer is
 reserved for explicit soft-decline paths (for
   example, intentionally skipped
 object materialization), not malformed input.
 - Must not retain ownership of
 the context or any temporary resources.

 ### How Load Functions Are Called

 - Signature: `std::unique_ptr<T> LoadFunc(LoaderContext context)`
   - `context`: LoaderContext provides access to the asset/resource descriptor
     stream, asset loader, current asset key, and data readers for all resource
     types. It is always passed by value and contains all necessary state for
     loading.
   - The function must read from `context.desc_reader` and may use other fields
     as needed. A resource loader takes its payload from `context.payload`. It
 must not retain ownership of the context or any temporary resources.
   - Return: A fully initialized `std::unique_ptr<T>` (where T satisfies

 `IsTyped`).
   - Error semantics:
     - Throw on structural/content
 corruption, invalid descriptor layout, or
       failed decode/validation.
 -
 Return null only for explicit non-error soft-decline cases.

 @param context LoaderContext for the load function (see above)
*/
template <typename F>
concept LoadFunction = LoadFunctionForStream<F>;

} // namespace oxygen::content
