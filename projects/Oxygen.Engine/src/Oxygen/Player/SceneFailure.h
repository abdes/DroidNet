//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <exception>
#include <filesystem>
#include <string>
#include <variant>
#include <vector>

#include <Oxygen/Content/DependencyRequirementError.h>
#include <Oxygen/Data/SourceKey.h>
#include <Oxygen/SceneInstantiation/SceneInstantiation.h>

namespace oxygen::player {

//! A pak, and what it needs that the content mounted below it does not have.
struct UnmetRequirements {
  std::filesystem::path pak;
  std::vector<content::FailedRequirement> requirements;
};

//! Two mounts that say they are the same.
struct SourceKeyConflict {
  std::string source;
  data::SourceKey source_key;
  std::string existing_source;
};

//! Why a scene cannot be played.
struct SceneFailure {
  enum class Reason : std::uint8_t {
    //! The scene is not there, or it or its physics cannot be used.
    kSceneUnusable,
    //! A model is placed in an authored scene, never played on its own.
    kModelScene,
    //! A pak needs something that is not mounted; see `UnmetRequirements`.
    kDependencyMissing,
    kContentMissing,
    //! The content has another format or version, or is damaged.
    kContentRefused,
    //! See `SourceKeyConflict`.
    kSourceKeyConflict,
    //! The system could not read the content, such as when another process
    //! holds it or access is denied.
    kContentUnreadable,
    //! The content could not be mounted for any other reason.
    kMountFailed,
  };

  Reason reason { Reason::kSceneUnusable };
  //! For a person.
  std::string message {}; // NOLINT(*-member-init)
  std::variant<std::monostate, UnmetRequirements, SourceKeyConflict> details;
  //! What could not be applied to the scene before it failed.
  std::vector<instantiation::SceneInstantiationIssue> issues;
};

//! Describes `error`, which was thrown while the content was mounted.
[[nodiscard]] auto MountFailure(const std::exception_ptr& error)
  -> SceneFailure;

} // namespace oxygen::player
