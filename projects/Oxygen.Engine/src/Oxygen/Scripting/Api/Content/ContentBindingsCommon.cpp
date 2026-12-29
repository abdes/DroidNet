//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <lua.h>
#include <lualib.h>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Core/Types/DescriptorExtensions.h>
#include <Oxygen/Data/BufferResource.h>
#include <Oxygen/Data/CollisionShapeAsset.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/InputActionAsset.h>
#include <Oxygen/Data/InputMappingContextAsset.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Data/TextureResource.h>
#include <Oxygen/Engine/IAsyncEngine.h>
#include <Oxygen/Scripting/Api/Content/ContentBindingsCommon.h>
#include <Oxygen/Scripting/Bindings/LuaBindingCommon.h>

namespace oxygen::scripting::bindings {

namespace {

  //! Owner of the assets scripts create procedurally (see FromCodePath).
  constexpr std::string_view kProceduralOwner = "Scripting/Procedural";

  //! `name` as one path segment: anything but [A-Za-z0-9_-] becomes `_`.
  auto ToPathSegment(const std::string_view name) -> std::string
  {
    auto segment = std::string {};
    segment.reserve(name.size());
    for (const auto ch : name) {
      if (std::isalnum(static_cast<unsigned char>(ch)) != 0 || ch == '_'
        || ch == '-') {
        segment.push_back(ch);
      } else {
        segment.push_back('_');
      }
    }
    if (segment.empty()) {
      segment = "unnamed";
    }
    return segment;
  }

  // NOLINTNEXTLINE(bugprone-easily-swappable-parameters): both are texts.
  auto MakeProceduralKey(const std::string_view name,
    const std::string_view extension) -> data::AssetKey
  {
    auto code_path = std::string { kProceduralOwner };
    code_path.push_back('/');
    code_path.append(ToPathSegment(name));
    code_path.append(extension);
    return data::AssetKey::FromCodePath(code_path);
  }

  constexpr auto kUuidTextLength = size_t { 36U };
  constexpr auto kUuidByteLength = size_t { 16U };
  constexpr auto kHyphenPos0 = size_t { 8U };
  constexpr auto kHyphenPos1 = size_t { 13U };
  constexpr auto kHyphenPos2 = size_t { 18U };
  constexpr auto kHyphenPos3 = size_t { 23U };

  constexpr auto IsHyphenPosition(const size_t index) noexcept -> bool
  {
    return index == kHyphenPos0 || index == kHyphenPos1 || index == kHyphenPos2
      || index == kHyphenPos3;
  }

  auto DecodeHexNibble(const char ch) noexcept -> std::optional<uint8_t>
  {
    if (ch >= '0' && ch <= '9') {
      return static_cast<uint8_t>(ch - '0');
    }
    if (ch >= 'a' && ch <= 'f') {
      return static_cast<uint8_t>(10U + (ch - 'a'));
    }
    if (ch >= 'A' && ch <= 'F') {
      return static_cast<uint8_t>(10U + (ch - 'A'));
    }
    return std::nullopt;
  }

  auto ParseCanonicalUuidBytes(const std::string_view text)
    -> std::optional<std::array<uint8_t, kUuidByteLength>>
  {
    if (text.size() != kUuidTextLength) {
      return std::nullopt;
    }

    auto bytes = std::array<uint8_t, kUuidByteLength> {};
    size_t byte_index = 0;
    std::optional<uint8_t> high_nibble {};

    for (size_t char_index = 0; char_index < text.size(); ++char_index) {
      const auto ch = text.at(char_index);
      if (IsHyphenPosition(char_index)) {
        if (ch != '-') {
          return std::nullopt;
        }
        continue;
      }

      const auto nibble = DecodeHexNibble(ch);
      if (!nibble.has_value()) {
        return std::nullopt;
      }
      if (!high_nibble.has_value()) {
        high_nibble = *nibble;
        continue;
      }
      if (byte_index >= bytes.size()) {
        return std::nullopt;
      }
      bytes.at(byte_index++)
        = static_cast<uint8_t>((uint32_t { *high_nibble } << 4U) | *nibble);
      high_nibble.reset();
    }

    if (high_nibble.has_value() || byte_index != bytes.size()) {
      return std::nullopt;
    }
    return bytes;
  }

  //! Pushes `value` as a userdata that Lua owns. The destructor of `tag` ends
  //! it.
  template <typename Userdata>
  auto PushUserdata(lua_State* state, const int tag, const char* metatable,
    Userdata value) -> int
  {
    void* const memory = lua_newuserdatatagged(state, sizeof(Userdata), tag);
    std::construct_at(static_cast<Userdata*>(memory), std::move(value));
    luaL_getmetatable(state, metatable);
    lua_setmetatable(state, -2);
    return 1;
  }

  template <typename Asset>
  auto PushAsset(lua_State* state, const AssetUserdataKind kind,
    const char* metatable,
    std::shared_ptr<const Asset> AssetUserdata::* const member,
    std::shared_ptr<const Asset> asset) -> int
  {
    auto userdata = AssetUserdata {};
    userdata.kind = kind;
    userdata.*member = std::move(asset);
    return PushUserdata(state, kTagAsset, metatable, std::move(userdata));
  }
} // namespace

auto PushTextureResource(lua_State* state, const content::ResourceKey key,
  std::shared_ptr<const data::TextureResource> resource) -> int
{
  return PushUserdata(state, kTagTextureResource, kTextureResourceMetatableName,
    TextureResourceUserdata { .key = key, .resource = std::move(resource) });
}

auto PushBufferResource(lua_State* state, const content::ResourceKey key,
  std::shared_ptr<const data::BufferResource> resource) -> int
{
  return PushUserdata(state, kTagBufferResource, kBufferResourceMetatableName,
    BufferResourceUserdata { .key = key, .resource = std::move(resource) });
}

auto PushMaterialAsset(
  lua_State* state, std::shared_ptr<const data::MaterialAsset> asset) -> int
{
  return PushAsset(state, AssetUserdataKind::kMaterial,
    kMaterialAssetMetatableName, &AssetUserdata::material, std::move(asset));
}

auto PushGeometryAsset(
  lua_State* state, std::shared_ptr<const data::GeometryAsset> asset) -> int
{
  return PushAsset(state, AssetUserdataKind::kGeometry,
    kGeometryAssetMetatableName, &AssetUserdata::geometry, std::move(asset));
}

auto PushCollisionShapeAsset(lua_State* state,
  std::shared_ptr<const data::CollisionShapeAsset> asset) -> int
{
  return PushAsset(state, AssetUserdataKind::kCollisionShape,
    kCollisionShapeAssetMetatableName, &AssetUserdata::collision_shape,
    std::move(asset));
}

auto PushScriptAsset(
  lua_State* state, std::shared_ptr<const data::ScriptAsset> asset) -> int
{
  return PushAsset(state, AssetUserdataKind::kScript, kScriptAssetMetatableName,
    &AssetUserdata::script, std::move(asset));
}

auto PushInputActionAsset(
  lua_State* state, std::shared_ptr<const data::InputActionAsset> asset) -> int
{
  return PushAsset(state, AssetUserdataKind::kInputAction,
    kInputActionAssetMetatableName, &AssetUserdata::input_action,
    std::move(asset));
}

auto PushInputMappingContextAsset(lua_State* state,
  std::shared_ptr<const data::InputMappingContextAsset> asset) -> int
{
  return PushAsset(state, AssetUserdataKind::kInputMappingContext,
    kInputMappingContextAssetMetatableName,
    &AssetUserdata::input_mapping_context, std::move(asset));
}

auto RequireResourceKey(lua_State* state, const int arg_index)
  -> content::ResourceKey
{
  const auto raw = luaL_checkinteger(state, arg_index);
  if (raw < 0) {
    luaL_argerror(state, arg_index, "resource_key must be >= 0");
  }
  return content::ResourceKey { static_cast<uint64_t>(raw) };
}

auto TryParseAssetGuid(const std::string_view text)
  -> std::optional<data::AssetKey>
{
  if (const auto bytes = ParseCanonicalUuidBytes(text); bytes.has_value()) {
    return data::AssetKey::FromBytes(*bytes);
  }
  return std::nullopt;
}

auto RequireAssetGuid(lua_State* state, const int arg_index) -> data::AssetKey
{
  size_t len = 0;
  const char* guid = luaL_checklstring(state, arg_index, &len);
  const auto parsed = TryParseAssetGuid(std::string_view(guid, len));
  if (!parsed.has_value()) {
    luaL_argerror(state, arg_index, "asset_guid must be canonical UUID string");
  }
  return *parsed;
}

auto MakeProceduralGeometryKey(const std::string_view name) -> data::AssetKey
{
  return MakeProceduralKey(name, data::kGeometryDescriptorExtension);
}

auto MakeProceduralMaterialKey(const std::string_view name) -> data::AssetKey
{
  return MakeProceduralKey(name, data::kMaterialDescriptorExtension);
}

auto GetAssetLoader(lua_State* state) noexcept
  -> observer_ptr<content::IAssetLoader>
{
  const auto engine = GetActiveEngine(state);
  if (engine == nullptr) {
    return {};
  }
  return engine->GetAssetLoader();
}

auto IsAssetLoaderEnabled(lua_State* state) -> bool
{
  const auto engine = GetActiveEngine(state);
  if (engine == nullptr) {
    return false;
  }
  return engine->GetEngineConfig().enable_asset_loader;
}

} // namespace oxygen::scripting::bindings
