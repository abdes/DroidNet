//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <array>
#include <filesystem>
#include <memory>
#include <utility>

#include <Oxygen/Base/Filesystem.h>
#include <Oxygen/Base/Macros.h>
#include <Oxygen/Config/PathFinderConfig.h>
#include <Oxygen/Config/Workspace.h>

namespace oxygen {

//! Stateless path resolver built from an immutable PathFinderConfig.
/*!
 Resolves paths in the folder of the engine, and provides canonical include
 roots. The paths in the workspace of the program come from `Workspace()`.

 A program builds one when it starts, and gives it to all that need paths. It is
 cheap to copy. Only a graphics backend builds its own, from `Config()`, because
 it is loaded as a DLL.
*/
class PathFinder final {
public:
  explicit PathFinder(std::shared_ptr<const PathFinderConfig> config,
    std::filesystem::path working_directory)
    : config_(std::move(config))
    , working_directory_(std::move(working_directory))
  {
  }

  ~PathFinder() = default;

  OXYGEN_DEFAULT_COPYABLE(PathFinder)
  OXYGEN_DEFAULT_MOVABLE(PathFinder)

  //! What the paths are worked out from, for a backend that is loaded later.
  [[nodiscard]] auto Config() const noexcept -> const PathFinderConfig&
  {
    return *config_;
  }

  //! Returns the folder of the engine, its sources or the SDK. All relative
  //! paths are in it, but for those of the workspace.
  [[nodiscard]] auto EngineRoot() const -> std::filesystem::path
  {
    if (!config_->EngineRootPath().empty()) {
      return config_->EngineRootPath();
    }
    return working_directory_;
  }

  [[nodiscard]] auto ResolvePath(const std::filesystem::path& path) const
    -> std::filesystem::path
  {
    if (path.is_absolute()) {
      return path;
    }
    return EngineRoot() / path;
  }

  [[nodiscard]] auto ShaderLibraryPath() const -> std::filesystem::path
  {
    return ResolvePath(config_->ShaderLibraryPath());
  }

  //! Returns the per-user data folder: the configured one, or the system's.
  [[nodiscard]] auto UserDataFolder() const -> std::filesystem::path
  {
    return config_->UserDataFolder().empty() ? base::UserDataFolder()
                                             : config_->UserDataFolder();
  }

  //! Returns the folder where control servers publish their discovery files.
  [[nodiscard]] auto ControlFolder() const -> std::filesystem::path
  {
    const auto root = config_->UserDataFolder().empty()
      ? base::UserRuntimeFolder()
      : config_->UserDataFolder();
    return root / "Oxygen" / "control";
  }

  //! Returns the workspace of the program, which knows all paths in it. Its
  //! root is empty when none is configured.
  [[nodiscard]] auto Workspace() const -> oxygen::Workspace
  {
    const auto& root = config_->Workspace();
    if (root.empty()) {
      return oxygen::Workspace { {} };
    }
    // A full path replaces the user data folder.
    return oxygen::Workspace {
      (UserDataFolder() / root).lexically_normal().make_preferred(),
    };
  }

  //! Returns the file that console variables are saved in: the configured path,
  //! or `cvars.json` in the settings of the workspace.
  [[nodiscard]] auto CVarsArchivePath() const -> std::filesystem::path
  {
    if (!config_->CVarsArchivePath().empty()) {
      return ResolvePath(config_->CVarsArchivePath());
    }
    if (config_->Workspace().empty()) {
      return ResolvePath("bin/Oxygen/cvars.json");
    }
    return Workspace().Folder(WorkspaceFolder::kSettings) / "cvars.json";
  }

  [[nodiscard]] auto EngineContentPakPath() const -> std::filesystem::path
  {
    return ResolvePath(config_->EngineContentPakPath());
  }

  //! The source mount folders, relative ones resolved against the root
  //! of the engine.
  [[nodiscard]] auto SourceMounts() const -> PathFinderConfig::SourceMountTable
  {
    auto resolved = PathFinderConfig::SourceMountTable {};
    for (const auto& [name, folder] : config_->SourceMounts()) {
      resolved.emplace(name, ResolvePath(folder));
    }
    return resolved;
  }

  [[nodiscard]] auto ScriptBytecodeCachePath() const -> std::filesystem::path
  {
    return ResolvePath(config_->ScriptBytecodeCachePath());
  }

  [[nodiscard]] auto ShaderIncludeRoots() const
    -> std::array<std::filesystem::path, 2>
  {
    const auto root = EngineRoot();
    return {
      root / "src/Oxygen",
      root / "src/Oxygen/Graphics/Direct3D12/Shaders",
    };
  }

private:
  std::shared_ptr<const PathFinderConfig> config_;
  std::filesystem::path working_directory_;
};

} // namespace oxygen
