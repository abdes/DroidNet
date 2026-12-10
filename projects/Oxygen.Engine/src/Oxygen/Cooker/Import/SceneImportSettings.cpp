//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <stdexcept>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <Oxygen/Cooker/Import/ImportOptions.h>
#include <Oxygen/Cooker/Import/Internal/ImportManifest_schema.h>
#include <Oxygen/Cooker/Import/Internal/Utils/ImportSettingsUtils.h>
#include <Oxygen/Cooker/Import/SceneImportSettings.h>
#include <Oxygen/Cooker/Import/TextureImportSettings.h>

namespace oxygen::content::import {
namespace {

  auto RecipeSchema() -> const nlohmann::json&
  {
    static const auto schema = nlohmann::json::parse(kImportManifestSchema);
    return schema;
  }

  template <typename Value, typename Parser>
  auto TokenFor(const Value value, const char* definition, Parser parse)
    -> std::string
  {
    for (const auto& candidate :
      RecipeSchema().at("definitions").at(definition).at("enum")) {
      const auto token = candidate.template get<std::string>();
      const auto parsed = parse(token);
      if (parsed && parsed.value() == value) {
        return token;
      }
    }
    throw std::invalid_argument(
      std::string("Unsupported model recipe option: ") + definition);
  }

  auto GeometryPolicy(const GeometryAttributePolicy policy) -> std::string_view
  {
    switch (policy) {
    case GeometryAttributePolicy::kNone:
      return "none";
    case GeometryAttributePolicy::kPreserveIfPresent:
      return "preserve";
    case GeometryAttributePolicy::kGenerateMissing:
      return "generate";
    case GeometryAttributePolicy::kAlwaysRecalculate:
      return "recalculate";
    }
    throw std::invalid_argument("Invalid geometry attribute policy");
  }

  auto TextureSettings(const ImportOptions::TextureTuning& tuning)
    -> TextureImportSettings
  {
    if (tuning.placeholder_on_failure) {
      throw std::invalid_argument(
        "Model import records require successful texture cooking");
    }
    if (tuning.import_cubemap || tuning.equirect_to_cubemap) {
      throw std::invalid_argument("A model's textures are 2D");
    }
    TextureImportSettings settings;
    // What applies whether or not the other cooking choices are enabled.
    settings.max_size = tuning.max_size;
    settings.flip_normal_green = tuning.flip_normal_green;
    settings.renormalize_normals = tuning.renormalize_normals_in_mips;
    settings.exposure_ev = tuning.exposure_ev;
    settings.bake_hdr_to_ldr = tuning.bake_hdr_to_ldr;
    if (tuning.hdr_handling != ImportOptions::TextureTuning {}.hdr_handling) {
      settings.hdr_handling = TokenFor(
        tuning.hdr_handling, "hdr_handling", internal::ParseHdrHandling);
    }
    // A material's use of a texture decides these unless they are stated.
    if (tuning.intent_stated) {
      settings.intent
        = TokenFor(tuning.intent, "texture_intent", internal::ParseIntent);
    }
    if (tuning.source_color_space_stated) {
      settings.color_space = TokenFor(
        tuning.source_color_space, "color_space", internal::ParseColorSpace);
    }
    if (!tuning.enabled) {
      return settings;
    }
    settings.output_format = TokenFor(tuning.color_output_format,
      "texture_output_format", internal::ParseFormat);
    settings.data_format = TokenFor(tuning.data_output_format,
      "texture_output_format", internal::ParseFormat);
    settings.mip_policy
      = TokenFor(tuning.mip_policy, "mip_policy", internal::ParseMipPolicy);
    settings.mip_filter
      = TokenFor(tuning.mip_filter, "mip_filter", internal::ParseMipFilter);
    settings.bc7_quality
      = TokenFor(tuning.bc7_quality, "bc7_quality", internal::ParseBc7Quality);
    settings.max_mip_levels = tuning.max_mip_levels;
    settings.packing_policy = tuning.packing_policy_id;
    settings.flip_y = tuning.flip_y_on_decode;
    settings.force_rgba = tuning.force_rgba_on_decode;
    return settings;
  }

} // namespace

auto SceneImportSettings::FromOptions(const ImportOptions& options)
  -> SceneImportSettings
{
  SceneImportSettings settings;
  settings.normals_policy = GeometryPolicy(options.normal_policy);
  settings.tangents_policy = GeometryPolicy(options.tangent_policy);
  switch (options.node_pruning) {
  case NodePruningPolicy::kKeepAll:
    settings.node_pruning = "keep";
    break;
  case NodePruningPolicy::kDropEmptyNodes:
    settings.node_pruning = "drop-empty";
    break;
  default:
    throw std::invalid_argument("Invalid node pruning policy");
  }
  settings.bake_transforms = options.coordinate.bake_transforms_into_meshes;
  settings.omitted_light_range_m = options.omitted_light_range_m;
  settings.gltf_scene = options.gltf_scene;
  switch (options.coordinate.up_axis) {
  case SourceUpAxis::kFromFile:
    break;
  case SourceUpAxis::kY:
    settings.up_axis = "y";
    break;
  case SourceUpAxis::kZ:
    settings.up_axis = "z";
    break;
  default:
    throw std::invalid_argument("Invalid source up axis");
  }
  settings.import_lights = options.import_lights;
  settings.import_cameras = options.import_cameras;
  settings.light_intensity_scale = options.light_intensity_scale;
  settings.normals_smoothing_angle_deg = options.normals_smoothing_angle_deg;
  settings.generate_lods = options.lod_generation.enabled;
  settings.lod_levels = options.lod_generation.levels;
  settings.lod_reduction_percent = options.lod_generation.reduction_percent;
  settings.material_remap.insert(
    options.material_remap.begin(), options.material_remap.end());
  settings.geometry_defaults.insert(
    options.geometry_defaults.begin(), options.geometry_defaults.end());
  switch (options.coordinate.unit_normalization) {
  case UnitNormalizationPolicy::kNormalizeToMeters:
    settings.unit_policy = "normalize";
    break;
  case UnitNormalizationPolicy::kPreserveSource:
    settings.unit_policy = "preserve";
    break;
  case UnitNormalizationPolicy::kApplyCustomFactor:
    settings.unit_policy = "custom";
    settings.unit_scale = options.coordinate.unit_scale;
    settings.unit_scale_set = true;
    break;
  default:
    throw std::invalid_argument("Invalid unit normalization policy");
  }
  if ((options.import_content & ~ImportContentFlags::kAll)
    != ImportContentFlags::kNone) {
    throw std::invalid_argument("Invalid model import content flags");
  }
  const auto selected = [&](ImportContentFlags flag) -> bool {
    return (options.import_content & flag) != ImportContentFlags::kNone;
  };
  settings.import_textures = selected(ImportContentFlags::kTextures);
  settings.import_materials = selected(ImportContentFlags::kMaterials);
  settings.import_geometry = selected(ImportContentFlags::kGeometry);
  settings.import_scene = selected(ImportContentFlags::kScene);
  settings.texture_defaults = TextureSettings(options.texture_tuning);
  for (const auto& [name, tuning] : options.texture_overrides) {
    settings.texture_overrides.emplace(name, TextureSettings(tuning));
  }
  return settings;
}

} // namespace oxygen::content::import
