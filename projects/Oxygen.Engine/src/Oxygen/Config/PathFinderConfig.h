//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <Oxygen/Base/Macros.h>

namespace oxygen {

//! Immutable configuration for path resolution.
/*!
 Provides the only serialized/shared input required to resolve engine paths.

 This is intentionally immutable after construction:
 - No setters
 - Private data members
 - Copying is allowed (value semantics)

 @note Prefer sharing a single instance via `std::shared_ptr<const
 PathFinderConfig>` for long-lived subsystem wiring.
*/
class PathFinderConfig final {
public:
  class Builder;

  //! Source mount folders by mount name; names compare exactly.
  using SourceMountTable
    = std::map<std::string, std::filesystem::path, std::less<>>;

  [[nodiscard]] static auto Create() -> Builder;

  [[nodiscard]] static constexpr auto DefaultShaderBuildConfigName() noexcept
    -> std::string_view
  {
#ifndef NDEBUG
    return "Debug";
#else
    return "Release";
#endif
  }

  [[nodiscard]] static constexpr auto DefaultShaderModeName() noexcept
    -> std::string_view
  {
#ifndef NDEBUG
    return "dev";
#else
    return "production";
#endif
  }

  [[nodiscard]] static auto DefaultShaderLibraryPathForCurrentBuild()
    -> std::filesystem::path
  {
    return { std::string("bin/Oxygen/")
      + std::string(DefaultShaderBuildConfigName()) + "/"
      + std::string(DefaultShaderModeName()) + "/shaders.bin" };
  }

  //! Repo-local path of the engine content pak the engine build produces for
  //! the current configuration; an installed SDK ships it as
  //! `share/oxygen/engine.pak`.
  [[nodiscard]] static auto DefaultEngineContentPakPathForCurrentBuild()
    -> std::filesystem::path
  {
    return { std::string("bin/Oxygen/")
      + std::string(DefaultShaderBuildConfigName()) + "/engine.pak" };
  }

  //! Constructs a default configuration.
  PathFinderConfig() = default;

  ~PathFinderConfig() = default;

  OXYGEN_DEFAULT_COPYABLE(PathFinderConfig)
  OXYGEN_DEFAULT_MOVABLE(PathFinderConfig)

  [[nodiscard]] auto EngineRootPath() const noexcept
    -> const std::filesystem::path&
  {
    return engine_root_path_;
  }

  [[nodiscard]] auto ShaderLibraryPath() const noexcept
    -> const std::filesystem::path&
  {
    return shader_library_path_;
  }

  //! The per-user data folder; empty for the system's.
  [[nodiscard]] auto UserDataFolder() const noexcept
    -> const std::filesystem::path&
  {
    return user_data_folder_;
  }

  //! Returns `Oxygen/games/<name>`, the usual workspace of a program.
  [[nodiscard]] static auto DefaultWorkspace(const std::string_view name)
    -> std::filesystem::path
  {
    return std::filesystem::path("Oxygen") / "games" / name;
  }

  //! The folder where the program keeps its settings, logs, scripts and
  //! captures. A relative path, such as `Fight Club Studio/Harbour`, is
  //! resolved against the user data folder. Empty when the program has no
  //! workspace.
  [[nodiscard]] auto Workspace() const noexcept -> const std::filesystem::path&
  {
    return workspace_;
  }

  //! The file to save console variables in; empty for `cvars.json` in the
  //! settings of the workspace.
  [[nodiscard]] auto CVarsArchivePath() const noexcept
    -> const std::filesystem::path&
  {
    return cvars_archive_path_;
  }

  //! The engine content pak, mounted beneath every other content source.
  [[nodiscard]] auto EngineContentPakPath() const noexcept
    -> const std::filesystem::path&
  {
    return engine_content_pak_path_;
  }

  //! The folder of each source mount, by mount name. External script sources
  //! are mount paths, `/<Mount>/<path in mount>`, resolved through this table;
  //! hot reload watches these folders.
  [[nodiscard]] auto SourceMounts() const noexcept -> const SourceMountTable&
  {
    return source_mounts_;
  }

  //! The path to the persistent bytecode cache file (e.g., scripts.bin).
  [[nodiscard]] auto ScriptBytecodeCachePath() const noexcept
    -> const std::filesystem::path&
  {
    return script_bytecode_cache_path_;
  }

private:
  //! Default bytecode cache path.
  static constexpr std::string_view kDefaultBytecodeCachePath
    = "bin/Oxygen/scripts.bin";

  std::filesystem::path engine_root_path_;
  std::filesystem::path shader_library_path_ {
    DefaultShaderLibraryPathForCurrentBuild(),
  };
  std::filesystem::path user_data_folder_;
  std::filesystem::path workspace_;
  std::filesystem::path cvars_archive_path_;
  std::filesystem::path engine_content_pak_path_ {
    DefaultEngineContentPakPathForCurrentBuild(),
  };
  SourceMountTable source_mounts_;
  std::filesystem::path script_bytecode_cache_path_ {
    std::string(kDefaultBytecodeCachePath),
  };
};

class PathFinderConfig::Builder final {
public:
  Builder() = default;
  //! Creates a builder that changes a copy of `config`.
  explicit Builder(PathFinderConfig config)
    : config_(std::move(config))
  {
  }
  ~Builder() = default;

  OXYGEN_DEFAULT_COPYABLE(Builder)
  OXYGEN_DEFAULT_MOVABLE(Builder)

  [[nodiscard]] auto WithEngineRoot(
    std::filesystem::path engine_root) && -> Builder&&
  {
    config_.engine_root_path_ = std::move(engine_root);
    return std::move(*this);
  }

  [[nodiscard]] auto WithShaderLibraryPath(
    std::filesystem::path shader_library_path) && -> Builder&&
  {
    config_.shader_library_path_ = std::move(shader_library_path);
    return std::move(*this);
  }

  [[nodiscard]] auto Build() && -> PathFinderConfig
  {
    return std::move(config_);
  }

  //! Binds source mount `name` to `folder`, replacing an earlier binding.
  [[nodiscard]] auto WithSourceMount(
    std::string name, std::filesystem::path folder) && -> Builder&&
  {
    config_.source_mounts_.insert_or_assign(std::move(name), std::move(folder));
    return std::move(*this);
  }

  [[nodiscard]] auto WithSourceMounts(SourceMountTable mounts) && -> Builder&&
  {
    config_.source_mounts_ = std::move(mounts);
    return std::move(*this);
  }

  [[nodiscard]] auto WithScriptBytecodeCachePath(
    std::filesystem::path path) && -> Builder&&
  {
    config_.script_bytecode_cache_path_ = std::move(path);
    return std::move(*this);
  }

  [[nodiscard]] auto WithEngineContentPakPath(
    std::filesystem::path engine_content_pak_path) && -> Builder&&
  {
    config_.engine_content_pak_path_ = std::move(engine_content_pak_path);
    return std::move(*this);
  }

  [[nodiscard]] auto WithUserDataFolder(
    std::filesystem::path folder) && -> Builder&&
  {
    config_.user_data_folder_ = std::move(folder);
    return std::move(*this);
  }

  [[nodiscard]] auto WithWorkspace(
    std::filesystem::path workspace) && -> Builder&&
  {
    config_.workspace_ = std::move(workspace);
    return std::move(*this);
  }

  [[nodiscard]] auto WithCVarsArchivePath(
    std::filesystem::path cvars_archive_path) && -> Builder&&
  {
    config_.cvars_archive_path_ = std::move(cvars_archive_path);
    return std::move(*this);
  }

  [[nodiscard]] auto BuildShared() && -> std::shared_ptr<const PathFinderConfig>
  {
    return std::make_shared<const PathFinderConfig>(std::move(config_));
  }

private:
  PathFinderConfig config_;
};

[[nodiscard]] inline auto PathFinderConfig::Create() -> Builder
{
  return Builder {};
}

} // namespace oxygen
