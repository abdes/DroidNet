//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include <fmt/format.h>
#include <fmt/ranges.h>
#include <nlohmann/json-schema.hpp>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Content/ContentMounts.h>
#include <Oxygen/Player/GameContent.h>
#include <Oxygen/Player/Internal/LaunchFile_schema.h>
#include <Oxygen/Player/LaunchFile.h>
#include <Oxygen/Player/PlayerConfig.h>
#include <Oxygen/Serio/AtomicFile.h>
#include <Oxygen/Serio/ByteBuffer.h>
#include <Oxygen/Serio/Types.h>

namespace oxygen::player {

namespace {

  using content::ContentMount;
  using nlohmann::json;

  constexpr serio::ByteCount kMaxLaunchFileBytes {
    std::uint64_t { 1024 } * 1024,
  };

  //! Collects each violation as `<json pointer>: <message>`.
  class Violations final : public nlohmann::json_schema::error_handler {
  public:
    auto error(const json::json_pointer& place, const json& value,
      const std::string& message) -> void override
    {
      list_.push_back(fmt::format("{}: {}{}",
        place.empty() ? "<root>" : place.to_string(), message,
        value.is_primitive() ? fmt::format(" (value {})", value.dump())
                             : std::string {}));
    }

    [[nodiscard]] auto List() const noexcept -> const std::vector<std::string>&
    {
      return list_;
    }

  private:
    std::vector<std::string> list_;
  };

  auto CheckSchema(const json& document) -> std::vector<std::string>
  {
    static const auto validator = [] -> nlohmann::json_schema::json_validator {
      auto result = nlohmann::json_schema::json_validator {};
      result.set_root_schema(json::parse(kPlayerLaunchSchema));
      return result;
    }();
    auto violations = Violations {};
    static_cast<void>(validator.validate(document, violations));
    return violations.List();
  }

  //! The content of the file, once it matches the schema.
  auto ReadDocument(const std::filesystem::path& path)
    -> Result<json, std::string>
  {
    const auto bytes = serio::ReadPublishedFile(path, kMaxLaunchFileBytes);
    if (!bytes) {
      return Err(fmt::format("cannot read launch file '{}': {}", path.string(),
        bytes.error().message()));
    }
    const auto text = bytes->Unsigned();
    auto document = json::parse(text.begin(), text.end(), nullptr, false);
    if (document.is_discarded()) {
      return Err(
        fmt::format("{}: the launch file is not valid JSON", path.string()));
    }
    if (const auto errors = CheckSchema(document); !errors.empty()) {
      return Err(fmt::format("{}: the launch file does not match "
                             "oxygen.player-launch.schema.json:\n  {}",
        path.string(), fmt::join(errors, "\n  ")));
    }
    return Ok(std::move(document));
  }

  auto Resolve(const std::filesystem::path& folder, const std::string& text)
    -> std::filesystem::path
  {
    return (folder / text).lexically_normal();
  }

  auto IsPakFile(const std::filesystem::path& path) -> bool
  {
    auto extension = path.extension().string();
    std::ranges::transform(
      extension, extension.begin(), [](const unsigned char c) -> char {
        return static_cast<char>(std::tolower(c));
      });
    return extension == ".pak";
  }

  auto ToMount(std::filesystem::path path) -> ContentMount
  {
    const auto kind = IsPakFile(path) ? ContentMount::Kind::kPakFile
                                      : ContentMount::Kind::kLooseCookedRoot;
    return { .kind = kind, .path = std::move(path) };
  }

  auto ToWindow(const json& window) -> PlayerConfig::Window
  {
    const auto defaults = PlayerConfig::Window {};
    return {
      .title = window.value("title", defaults.title),
      .mode = window.value("mode", std::string {}) == "borderless"
        ? PlayerConfig::Window::Mode::kBorderless
        : PlayerConfig::Window::Mode::kWindowed,
      .width = window.value("width", defaults.width),
      .height = window.value("height", defaults.height),
    };
  }

  auto ToControl(const json& control) -> PlayerConfig::Control
  {
    const auto defaults = PlayerConfig::Control {};
    return {
      .port = control.value("port", defaults.port),
      .exit_when_owner_leaves = control.value(
        "exit_when_owner_leaves", defaults.exit_when_owner_leaves),
    };
  }

} // namespace

LaunchFile::LaunchFile(const std::filesystem::path& path)
  : path_(std::filesystem::absolute(path))
{
}

auto LaunchFile::ReadConfig() const -> Result<PlayerConfig, std::string>
{
  const auto document = ReadDocument(path_);
  if (!document) {
    return Err(document.error());
  }

  auto config = PlayerConfig {};
  config.recording = document->value("recording", false);
  if (const auto it = document->find("window"); it != document->end()) {
    config.window = ToWindow(*it);
  }
  if (const auto it = document->find("control"); it != document->end()) {
    config.control = ToControl(*it);
  }
  if (const auto it = document->find("source_mounts"); it != document->end()) {
    for (const auto& [name, entry] : it->items()) {
      auto folder = Resolve(path_.parent_path(), entry.get<std::string>());
      auto error = std::error_code {};
      if (!std::filesystem::is_directory(folder, error)) {
        return Err(
          fmt::format("{}: source mount '{}' folder '{}' is not a folder",
            path_.string(), name, folder.string()));
      }
      config.source_mounts.emplace(name, std::move(folder));
    }
  }
  return Ok(std::move(config));
}

auto LaunchFile::ReadContent() const -> Result<GameContent, std::string>
{
  const auto document = ReadDocument(path_);
  if (!document) {
    return Err(document.error());
  }

  auto game = GameContent {
    .mounts = {},
    .scene = document->at("scene").get<std::string>(),
    .next_levels = {},
  };
  for (const auto& entry : document->at("mounts")) {
    game.mounts.push_back(
      ToMount(Resolve(path_.parent_path(), entry.get<std::string>())));
  }
  if (const auto it = document->find("next_levels"); it != document->end()) {
    for (const auto& level : *it) {
      game.next_levels.push_back({
        .scene = level.at("scene").get<std::string>(),
        .loading_screen = level.value("loading_screen", std::string {}),
      });
    }
  }
  return Ok(std::move(game));
}

} // namespace oxygen::player
