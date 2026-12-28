//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <exception>
#include <string>
#include <string_view>
#include <system_error>

#include <fmt/format.h>

#include <Oxygen/Content/DependencyRequirementError.h>
#include <Oxygen/Content/SourceKeyConflictError.h>
#include <Oxygen/Data/CookedFormatError.h>
#include <Oxygen/Player/SceneFailure.h>

namespace oxygen::player {

namespace {

  auto NotMounted(const std::string_view why) -> std::string
  {
    return fmt::format("the cooked content could not be mounted: {}", why);
  }

} // namespace

auto MountFailure(const std::exception_ptr& error) -> SceneFailure
{
  using Reason = SceneFailure::Reason;
  try {
    std::rethrow_exception(error);
  } catch (const content::DependencyRequirementError& unmet) {
    return {
      .reason = Reason::kDependencyMissing,
      .message = NotMounted(unmet.what()),
      .details = UnmetRequirements {
        .pak = unmet.Pak(),
        .requirements = { unmet.Failures().begin(), unmet.Failures().end() },
      },
    };
  } catch (const content::SourceKeyConflictError& conflict) {
    return {
      .reason = Reason::kSourceKeyConflict,
      .message = NotMounted(conflict.what()),
      .details = SourceKeyConflict {
        .source = conflict.Mount(),
        .source_key = conflict.GetSourceKey(),
        .existing_source = conflict.ExistingMount(),
      },
    };
  } catch (const data::CookedFormatError& refused) {
    return {
      .reason = refused.Defect() == data::CookedDefect::kAbsent
        ? Reason::kContentMissing
        : Reason::kContentRefused,
      .message = NotMounted(refused.what()),
    };
  } catch (const std::system_error& unreadable) {
    return {
      .reason = Reason::kContentUnreadable,
      .message = NotMounted(unreadable.what()),
    };
  } catch (const std::exception& other) {
    return {
      .reason = Reason::kMountFailed,
      .message = NotMounted(other.what()),
    };
  } catch (...) {
    return {
      .reason = Reason::kMountFailed,
      .message = NotMounted("unknown error"),
    };
  }
}

} // namespace oxygen::player
