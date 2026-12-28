//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <system_error>

#include <Oxygen/Base/Hash.h>
#include <Oxygen/Graphics/Direct3D12/Tools/ShaderBake/BuildPaths.h>
#include <Oxygen/Graphics/Direct3D12/Tools/ShaderBake/FileFingerprint.h>
#include <Oxygen/Serio/ByteBuffer.h>

namespace oxygen::graphics::d3d12::tools::shader_bake {

namespace {

  auto GetWriteTimeUtcTicks(const std::filesystem::path& file_path) -> int64_t
  {
    std::error_code ec;
    const auto write_time = std::filesystem::last_write_time(file_path, ec);
    if (ec) {
      throw std::runtime_error("failed to read write time for `"
        + ToUtf8PathString(file_path) + "`: " + ec.message());
    }

    return static_cast<int64_t>(write_time.time_since_epoch().count());
  }

} // namespace

auto CanonicalizeEngineRelativePath(const std::filesystem::path& file_path,
  const std::filesystem::path& engine_root) -> std::string
{
  const auto normalized_file = file_path.lexically_normal();
  const auto normalized_root = engine_root.lexically_normal();
  if (!normalized_file.is_absolute()) {
    throw std::runtime_error("dependency path must be absolute before it is "
                             "made relative to the engine root");
  }
  if (!normalized_root.is_absolute()) {
    throw std::runtime_error(
      "engine root must be absolute before dependency canonicalization");
  }

  const auto relative = normalized_file.lexically_relative(normalized_root);
  if (relative.empty()) {
    throw std::runtime_error(
      "dependency path cannot be relativized against engine root");
  }
  for (const auto& part : relative) {
    if (part == "..") {
      throw std::runtime_error("dependency path escapes engine root");
    }
  }

  const auto generic = relative.generic_string();
  if (generic.empty()) {
    throw std::runtime_error("dependency path cannot normalize to empty");
  }
  return generic;
}

auto ComputeFileFingerprint(const std::filesystem::path& file_path,
  const std::filesystem::path& engine_root) -> DependencyFingerprint
{
  const auto normalized_file = file_path.lexically_normal();

  std::error_code ec;
  const auto file_size = std::filesystem::file_size(normalized_file, ec);
  if (ec) {
    throw std::runtime_error("failed to read file size for `"
      + ToUtf8PathString(normalized_file) + "`: " + ec.message());
  }

  const auto file = ReadFileBytes(normalized_file, "file");
  const auto bytes = file.Bytes();
  return DependencyFingerprint {
    .path = CanonicalizeEngineRelativePath(file_path, engine_root),
    .content_hash = oxygen::ComputeFNV1a64(bytes.data(), bytes.size()),
    .size_bytes = file_size,
    .write_time_utc = GetWriteTimeUtcTicks(normalized_file),
  };
}

} // namespace oxygen::graphics::d3d12::tools::shader_bake
