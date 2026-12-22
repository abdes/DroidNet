//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <exception>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Content/ContentLoadError.h>
#include <Oxygen/Content/LoaderContext.h>
#include <Oxygen/Cooker/testing/ProductRefusal.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/CookedFormatError.h>
#include <Oxygen/Serio/MemoryStream.h>
#include <Oxygen/Serio/Reader.h>

namespace oxygen::cooker::testing {

//! What the product loader `load` reads from the descriptor `bytes`, checking
//! that `references` are exactly the ones its fields use, as a mount does.
template <typename Load>
[[nodiscard]] auto LoadDescriptor(const std::span<const std::byte> bytes,
  const data::AssetReferences& references, const Load& load)
{
  auto stream = serio::ReadOnlyMemoryStream { bytes };
  auto reader = serio::Reader<serio::ReadOnlyMemoryStream> { stream };
  return load(content::LoaderContext {
    .current_asset_key = {},
    .desc_reader = &reader,
    .asset_references = observer_ptr { &references },
    .work_offline = true,
    .parse_only = true,
  });
}

namespace detail {

  //! Checks that the product loader `load` accepts the descriptor `bytes` and
  //! its `references`, as `LoadDescriptor` reads them.
  /*!
   The builders of the kit check their output with it, so a descriptor the
   product refuses fails where it is built, with the loader's message.

   @throw DescriptorRefused When the loader refuses the descriptor with a code.
   @throw std::logic_error When it refuses without one.
  */
  template <typename Load>
  auto CheckWithLoader(const std::string_view what,
    const std::span<const std::byte> bytes,
    const data::AssetReferences& references, const Load& load) -> void
  {
    const auto message = [what](const std::exception& refused) -> std::string {
      return "the loader refuses the " + std::string(what) + ": "
        + refused.what();
    };
    try {
      static_cast<void>(LoadDescriptor(bytes, references, load));
    } catch (const data::CookedFormatError& refused) {
      throw DescriptorRefused(message(refused), refused.Defect());
    } catch (const content::ContentLoadError& refused) {
      throw DescriptorRefused(message(refused), refused.Failure());
    } catch (const std::exception& refused) {
      throw std::logic_error(message(refused));
    }
  }

} // namespace detail

} // namespace oxygen::cooker::testing
