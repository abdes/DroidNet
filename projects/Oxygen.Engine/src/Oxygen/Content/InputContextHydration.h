//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <memory>

#include <Oxygen/Content/api_export.h>

namespace oxygen::content {
class IAssetLoader;
} // namespace oxygen::content

namespace oxygen::data {
class InputMappingContextAsset;
} // namespace oxygen::data

namespace oxygen::engine {
class InputSystem;
} // namespace oxygen::engine

namespace oxygen::input {
class InputMappingContext;
} // namespace oxygen::input

namespace oxygen::content {

[[nodiscard]] OXGN_CNTT_API auto HydrateInputContext(
  const data::InputMappingContextAsset& asset, IAssetLoader& loader,
  engine::InputSystem& input_system)
  -> std::shared_ptr<input::InputMappingContext>;

//! A loaded context and the priority it starts with.
struct StartingInputContext {
  std::shared_ptr<const data::InputMappingContextAsset> asset;
  std::int32_t priority { 0 };
};

//! Hydrates a context, adds it with its priority and activates it.
/*!
 A context the input system has already keeps its priority and is only
 activated. Returns false, changing nothing, when the context cannot be
 hydrated; the log says why.
*/
OXGN_CNTT_API auto StartInputContext(const StartingInputContext& context,
  IAssetLoader& loader, engine::InputSystem& input_system) -> bool;

} // namespace oxygen::content
