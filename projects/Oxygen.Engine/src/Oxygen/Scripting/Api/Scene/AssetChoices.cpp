//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include <fmt/format.h>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Content/IAssetLoader.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/PakFormat_geometry.h>
#include <Oxygen/Data/ProceduralMeshes.h>
#include <Oxygen/Engine/IAsyncEngine.h>
#include <Oxygen/Scripting/Analysis/SimilarName.h>
#include <Oxygen/Scripting/Api/Content/ContentBindingsCommon.h>
#include <Oxygen/Scripting/Api/Scene/AssetChoices.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

namespace oxygen::scripting::api::scene {

namespace {

  //! A simple form: what a script calls it, and who makes its mesh.
  struct Form {
    std::string_view word;
    std::string_view generator;
  };
  constexpr auto kForms = std::to_array<Form>({
    { .word = "cube", .generator = "Cube" },
    { .word = "subdivided_cube", .generator = "SubdividedCube" },
    { .word = "sphere", .generator = "Sphere" },
    { .word = "icosphere", .generator = "IcoSphere" },
    { .word = "capsule", .generator = "Capsule" },
    { .word = "cylinder", .generator = "Cylinder" },
    { .word = "cone", .generator = "Cone" },
    { .word = "torus", .generator = "Torus" },
    { .word = "plane", .generator = "Plane" },
    { .word = "quad", .generator = "Quad" },
    { .word = "arrow_gizmo", .generator = "ArrowGizmo" },
  });

  constexpr auto kFormWords = [] consteval {
    auto words = std::array<std::string_view, kForms.size()> {};
    std::ranges::transform(kForms, words.begin(), &Form::word);
    return words;
  }();

  auto MakeForm(const Form& form) -> GeometryPtr
  {
    auto mesh = std::shared_ptr<data::Mesh>(
      data::GenerateMesh(fmt::format("{}/script", form.generator), {}));
    if (mesh == nullptr) {
      return nullptr;
    }
    auto description = data::pak::geometry::GeometryAssetDesc {};
    description.header.asset_type
      = static_cast<std::uint8_t>(data::AssetType::kGeometry);
    description.lod_count = 1;
    const auto& least = mesh->BoundingBoxMin();
    const auto& most = mesh->BoundingBoxMax();
    std::ranges::copy(std::array { least.x, least.y, least.z },
      std::begin(description.bounding_box_min));
    std::ranges::copy(std::array { most.x, most.y, most.z },
      std::begin(description.bounding_box_max));
    return std::make_shared<const data::GeometryAsset>(
      bindings::MakeProceduralGeometryKey(fmt::format("proc/{}", form.word)),
      description, std::vector { std::move(mesh) });
  }

  //! The geometry of a form, which is made once. Null for another word.
  auto FindForm(const std::string_view word) -> GeometryPtr
  {
    // Scripts run on one thread.
    static auto made = std::unordered_map<std::string_view, GeometryPtr> {};
    const auto form = std::ranges::find(kForms, word, &Form::word);
    if (form == kForms.end()) {
      return nullptr;
    }
    auto& geometry = made[form->word];
    if (geometry == nullptr) {
      geometry = MakeForm(*form);
    }
    return geometry;
  }

  template <typename AssetPtr>
  auto KeyOfAsset(const std::variant<std::string, AssetPtr>& choice,
    const std::string_view kind) -> Result<data::AssetKey, Mistake>
  {
    if (const auto* const asset = std::get_if<AssetPtr>(&choice)) {
      return Ok((*asset)->GetAssetKey());
    }
    const auto& text = std::get<std::string>(choice);
    const auto key = bindings::TryParseAssetGuid(text);
    if (!key) {
      return Err(Mistake {
        .subject = {},
        .message = fmt::format(
          "must be {} or its reference, and not \"{}\"", kind, text),
      });
    }
    return Ok(*key);
  }

  auto NotLoaded(const std::string_view kind) -> Mistake
  {
    return {
      .subject = {},
      .message
      = fmt::format("is a {0} that is not loaded. Load it before, with "
                    "'oxygen.assets.load_{0}_async'",
        kind),
    };
  }

} // namespace

auto FindGeometry(const EngineAccess& engine, const GeometryChoice& choice)
  -> Result<GeometryPtr, Mistake>
{
  if (const auto* const geometry = std::get_if<GeometryPtr>(&choice)) {
    return Ok(*geometry);
  }
  const auto& text = std::get<std::string>(choice);
  if (auto form = FindForm(text)) {
    return Ok(std::move(form));
  }
  const auto key = bindings::TryParseAssetGuid(text);
  if (!key) {
    const auto meant = FindSimilarName(text, kFormWords);
    return Err(Mistake {
      .subject = {},
      .message
      = fmt::format("must be a form or a geometry, and not \"{}\"{}", text,
        meant.empty() ? "" : fmt::format(". Did you mean \"{}\"?", meant)),
    });
  }
  const auto loader = engine.Engine().GetAssetLoader();
  auto geometry = loader ? loader->GetGeometryAsset(*key) : nullptr;
  if (geometry == nullptr) {
    return Err(NotLoaded("geometry"));
  }
  return Ok(GeometryPtr { std::move(geometry) });
}

auto KeyOf(const MaterialChoice& choice) -> Result<data::AssetKey, Mistake>
{
  return KeyOfAsset(choice, "a material");
}

auto KeyOf(const ScriptChoice& choice) -> Result<data::AssetKey, Mistake>
{
  return KeyOfAsset(choice, "a script");
}

auto FindScript(const EngineAccess& engine, const ScriptChoice& choice)
  -> ScriptPtr
{
  if (const auto* const script = std::get_if<ScriptPtr>(&choice)) {
    return *script;
  }
  const auto key = KeyOf(choice);
  const auto loader = engine.Engine().GetAssetLoader();
  return key && loader ? loader->GetScriptAsset(*key) : nullptr;
}

auto FindMaterial(const EngineAccess& engine, const MaterialChoice& choice)
  -> Result<MaterialPtr, Mistake>
{
  if (const auto* const material = std::get_if<MaterialPtr>(&choice)) {
    return Ok(*material);
  }
  const auto key = KeyOf(choice);
  if (!key) {
    return Err(key.error());
  }
  const auto loader = engine.Engine().GetAssetLoader();
  auto material = loader ? loader->GetMaterialAsset(*key) : nullptr;
  if (material == nullptr) {
    return Err(NotLoaded("material"));
  }
  return Ok(MaterialPtr { std::move(material) });
}

} // namespace oxygen::scripting::api::scene
