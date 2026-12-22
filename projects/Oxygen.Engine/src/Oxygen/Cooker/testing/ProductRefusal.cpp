//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Content/ContentLoadError.h>
#include <Oxygen/Content/LoaderContext.h>
#include <Oxygen/Content/Loaders/BufferLoader.h>
#include <Oxygen/Content/Loaders/GeometryLoader.h>
#include <Oxygen/Content/Loaders/InputActionLoader.h>
#include <Oxygen/Content/Loaders/InputMappingContextLoader.h>
#include <Oxygen/Content/Loaders/MaterialLoader.h>
#include <Oxygen/Content/Loaders/PhysicsAssetLoader.h>
#include <Oxygen/Content/Loaders/PhysicsSceneLoader.h>
#include <Oxygen/Content/Loaders/SceneLoader.h>
#include <Oxygen/Content/Loaders/ScriptLoader.h>
#include <Oxygen/Content/Loaders/TextureLoader.h>
#include <Oxygen/Content/LooseCookedIndex.h>
#include <Oxygen/Content/PakFile.h>
#include <Oxygen/Cooker/testing/ProductRefusal.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/CookedFormatError.h>
#include <Oxygen/Data/DescriptorHash.h>
#include <Oxygen/Data/PakFormat_core.h>
#include <Oxygen/Data/PhysicsSceneAsset.h>
#include <Oxygen/Data/SceneAsset.h>
#include <Oxygen/Serio/AnyDevice.h>
#include <Oxygen/Serio/ByteBuffer.h>
#include <Oxygen/Serio/MemoryFile.h>
#include <Oxygen/Serio/MemoryStream.h>
#include <Oxygen/Serio/Reader.h>

namespace oxygen::cooker::testing {

namespace {

  //! The defect `read` refuses with, none when it accepts.
  template <typename Read>
  auto RefusalOf(const std::string_view reader, const Read& read)
    -> std::optional<data::CookedDefect>
  {
    try {
      read();
    } catch (const data::CookedFormatError& refused) {
      return refused.Defect();
    } catch (const content::ContentLoadError& refused) {
      throw std::logic_error(std::string(reader)
        + " refuses for a rule of the engine, not of the format: "
        + refused.what());
    } catch (const std::exception& failed) {
      throw std::logic_error(
        std::string(reader) + " refuses without a defect: " + failed.what());
    }
    return std::nullopt;
  }

  //! The engine rule `read` refuses with, none when it accepts.
  template <typename Read>
  auto RuleRefusalOf(const std::string_view reader, const Read& read)
    -> std::optional<content::ContentLoadFailure>
  {
    try {
      read();
    } catch (const content::ContentLoadError& refused) {
      return refused.Failure();
    } catch (const std::exception& failed) {
      throw std::logic_error(std::string(reader)
        + " refuses for no rule of the engine: " + failed.what());
    }
    return std::nullopt;
  }

  //! Reads the descriptor `bytes` with the loader `load`, as a mount does.
  template <typename Load>
  auto ReadWith(const std::span<const std::byte> bytes, const Load& load,
    const observer_ptr<const data::AssetReferences> references = {}) -> void
  {
    auto stream = serio::ReadOnlyMemoryStream { bytes };
    auto reader = serio::Reader<serio::ReadOnlyMemoryStream> { stream };
    static_cast<void>(load(content::LoaderContext {
      .desc_reader = &reader,
      .asset_references = references,
      .work_offline = true,
      .parse_only = true,
    }));
  }

  //! The defect `load` refuses the resource row `desc` and its `payload`
  //! with, read as a mount reads them: the row from the descriptor stream,
  //! the payload already read into its buffer.
  template <typename Desc, typename Load>
  auto ResourceRefusal(const std::string_view loader, const Desc& desc,
    const std::span<const std::byte> payload, const Load& load)
    -> std::optional<data::CookedDefect>
  {
    auto buffer = serio::ByteBuffer::CopyOf(payload).value();
    return RefusalOf(loader, [&desc, &buffer, &load] -> void {
      auto stream = serio::ReadOnlyMemoryStream {
        std::as_bytes(std::span { &desc, 1U }),
      };
      auto reader = serio::Reader<serio::ReadOnlyMemoryStream> { stream };
      load(content::LoaderContext {
        .desc_reader = &reader,
        .payload = observer_ptr<serio::ByteBuffer> { &buffer },
        .work_offline = true,
        .parse_only = true,
      });
    });
  }

  //! Opens the pak `bytes` hold, from memory, without checking its CRC.
  auto OpenPak(const std::span<const std::byte> bytes) -> content::PakFile
  {
    return {
      serio::AnyDevice(serio::MemoryFile::FromBytes(bytes).value()),
      "memory.pak",
    };
  }

} // namespace

auto ContentHashRefusal(const std::span<const std::byte> bytes)
  -> std::optional<data::CookedDefect>
{
  return RefusalOf("the content hash check",
    [bytes] -> void { data::CheckDescriptorHash(bytes); });
}

auto SceneRefusal(const std::span<const std::byte> bytes)
  -> std::optional<data::CookedDefect>
{
  const auto by_reader = RefusalOf("the scene reader", [bytes] -> void {
    static_cast<void>(data::SceneAsset(data::AssetKey {}, bytes));
  });
  const auto by_loader = RefusalOf("the scene loader",
    [bytes] -> void { ReadWith(bytes, content::loaders::LoadSceneAsset); });
  if (by_reader != by_loader) {
    throw std::logic_error(
      "the scene reader and the scene loader refuse the scene differently");
  }
  return by_reader;
}

auto SidecarRefusal(const std::span<const std::byte> bytes)
  -> std::optional<data::CookedDefect>
{
  const auto by_reader = RefusalOf("the sidecar reader", [bytes] -> void {
    static_cast<void>(data::PhysicsSceneAsset(data::AssetKey {}, bytes));
  });
  const auto by_loader = RefusalOf("the sidecar loader", [bytes] -> void {
    ReadWith(bytes, content::loaders::LoadPhysicsSceneAsset);
  });
  if (by_reader != by_loader) {
    throw std::logic_error("the sidecar reader and the sidecar loader refuse "
                           "the sidecar differently");
  }
  return by_reader;
}

auto SidecarTargetRefusal(const data::SceneAsset& scene,
  const std::span<const std::byte> sidecar) -> std::optional<data::CookedDefect>
{
  if (SidecarRefusal(sidecar).has_value()) {
    throw std::logic_error("the sidecar reader refuses the sidecar itself");
  }
  const auto asset = data::PhysicsSceneAsset(data::AssetKey {}, sidecar);
  return RefusalOf("the sidecar's target check",
    [&asset, &scene] -> void { asset.CheckTarget(scene); });
}

auto GeometryRefusal(const std::span<const std::byte> bytes,
  const observer_ptr<const data::AssetReferences> references)
  -> std::optional<data::CookedDefect>
{
  return RefusalOf("the geometry loader", [bytes, references] -> void {
    ReadWith(bytes, content::loaders::LoadGeometryAsset, references);
  });
}

auto GeometryRuleRefusal(const std::span<const std::byte> bytes)
  -> std::optional<content::ContentLoadFailure>
{
  return RuleRefusalOf("the geometry loader",
    [bytes] -> void { ReadWith(bytes, content::loaders::LoadGeometryAsset); });
}

auto MaterialRefusal(const std::span<const std::byte> bytes)
  -> std::optional<data::CookedDefect>
{
  return RefusalOf("the material loader",
    [bytes] -> void { ReadWith(bytes, content::loaders::LoadMaterialAsset); });
}

auto ScriptRefusal(const std::span<const std::byte> bytes)
  -> std::optional<data::CookedDefect>
{
  return RefusalOf("the script loader",
    [bytes] -> void { ReadWith(bytes, content::loaders::LoadScriptAsset); });
}

auto PhysicsMaterialRefusal(const std::span<const std::byte> bytes)
  -> std::optional<data::CookedDefect>
{
  return RefusalOf("the physics material loader", [bytes] -> void {
    ReadWith(bytes, content::loaders::LoadPhysicsMaterialDescriptor);
  });
}

auto CollisionShapeRefusal(const std::span<const std::byte> bytes)
  -> std::optional<data::CookedDefect>
{
  return RefusalOf("the collision shape loader", [bytes] -> void {
    ReadWith(bytes, content::loaders::LoadCollisionShapeDescriptor);
  });
}

auto CollisionShapeRuleRefusal(const std::span<const std::byte> bytes)
  -> std::optional<content::ContentLoadFailure>
{
  return RuleRefusalOf("the collision shape loader", [bytes] -> void {
    ReadWith(bytes, content::loaders::LoadCollisionShapeDescriptor);
  });
}

auto InputActionRefusal(const std::span<const std::byte> bytes)
  -> std::optional<data::CookedDefect>
{
  return RefusalOf("the input action loader", [bytes] -> void {
    ReadWith(bytes, content::loaders::LoadInputActionAsset);
  });
}

auto InputActionRuleRefusal(const std::span<const std::byte> bytes)
  -> std::optional<content::ContentLoadFailure>
{
  return RuleRefusalOf("the input action loader", [bytes] -> void {
    ReadWith(bytes, content::loaders::LoadInputActionAsset);
  });
}

auto InputContextRefusal(const std::span<const std::byte> bytes)
  -> std::optional<data::CookedDefect>
{
  return RefusalOf("the input mapping context loader", [bytes] -> void {
    ReadWith(bytes, content::loaders::LoadInputMappingContextAsset);
  });
}

auto InputContextRuleRefusal(const std::span<const std::byte> bytes)
  -> std::optional<content::ContentLoadFailure>
{
  return RuleRefusalOf("the input mapping context loader", [bytes] -> void {
    ReadWith(bytes, content::loaders::LoadInputMappingContextAsset);
  });
}

auto TextureRefusal(const data::pak::core::TextureResourceDesc& desc,
  const std::span<const std::byte> payload) -> std::optional<data::CookedDefect>
{
  return ResourceRefusal("the texture loader", desc, payload,
    [](const content::LoaderContext& context) -> void {
      static_cast<void>(content::loaders::LoadTextureResource(context));
    });
}

auto BufferRefusal(const data::pak::core::BufferResourceDesc& desc,
  const std::span<const std::byte> payload) -> std::optional<data::CookedDefect>
{
  return ResourceRefusal("the buffer loader", desc, payload,
    [](const content::LoaderContext& context) -> void {
      static_cast<void>(content::loaders::LoadBufferResource(context));
    });
}

auto BufferRowRefusal(const std::span<const std::byte> row)
  -> std::optional<data::CookedDefect>
{
  auto buffer = serio::ByteBuffer {};
  return RefusalOf("the buffer loader", [row, &buffer] -> void {
    auto stream = serio::ReadOnlyMemoryStream { row };
    auto reader = serio::Reader<serio::ReadOnlyMemoryStream> { stream };
    static_cast<void>(
      content::loaders::LoadBufferResource(content::LoaderContext {
        .desc_reader = &reader,
        .payload = observer_ptr<serio::ByteBuffer> { &buffer },
        .work_offline = true,
        .parse_only = true,
      }));
  });
}

auto PakRefusal(const std::span<const std::byte> bytes)
  -> std::optional<data::CookedDefect>
{
  return RefusalOf(
    "the pak reader", [bytes] -> void { static_cast<void>(OpenPak(bytes)); });
}

auto PakCrcRefusal(const std::span<const std::byte> bytes)
  -> std::optional<data::CookedDefect>
{
  const auto pak = OpenPak(bytes);
  return RefusalOf(
    "the pak's CRC check", [&pak] -> void { pak.ValidateCrc32Integrity(); });
}

auto BrowseIndexRefusal(const std::span<const std::byte> bytes,
  const uint32_t texture_count) -> std::optional<data::CookedDefect>
{
  return RefusalOf("the browse index decoder", [bytes, texture_count] -> void {
    static_cast<void>(
      content::PakFile::DecodeBrowseIndex(bytes, texture_count));
  });
}

auto LooseIndexRefusal(const std::span<const std::byte> bytes)
  -> std::optional<data::CookedDefect>
{
  return RefusalOf("the loose cooked index reader", [bytes] -> void {
    static_cast<void>(content::lc::LooseCookedIndex::LoadFromBytes(bytes));
  });
}

} // namespace oxygen::cooker::testing
