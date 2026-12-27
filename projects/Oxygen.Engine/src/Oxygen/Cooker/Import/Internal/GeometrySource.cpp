//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <nlohmann/json-schema.hpp>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <Oxygen/Cooker/Import/ImportCodes.h>
#include <Oxygen/Cooker/Import/ImportDiagnostics.h>
#include <Oxygen/Cooker/Import/Internal/BufferSource.h>
#include <Oxygen/Cooker/Import/Internal/GeometryDefaults.h>
#include <Oxygen/Cooker/Import/Internal/GeometrySource.h>
#include <Oxygen/Cooker/Import/Internal/ImportManifest_schema.h>
#include <Oxygen/Cooker/Import/Internal/Utils/CookedNumbers.h>
#include <Oxygen/Cooker/Import/Internal/Utils/JsonSchemaValidation.h>
#include <Oxygen/Cooker/Import/SourceMounts.h>
#include <Oxygen/Data/ProceduralMeshDefaults.h>
#include <Oxygen/Data/ResourceDescriptor.h>
#include <Oxygen/Data/SurfaceId.h>
#include <Oxygen/Serio/MemoryStream.h>
#include <Oxygen/Serio/Writer.h>

namespace oxygen::content::import::internal {
namespace {
  using nlohmann::json;
  using nlohmann::json_schema::json_validator;
  namespace recipe = oxygen::data::procedural;

  auto AddDiagnostic(std::vector<ImportDiagnostic>& diagnostics,
    const std::filesystem::path& source_path, const ImportSeverity severity,
    std::string code, std::string message,
    const json::json_pointer& pointer = json::json_pointer {}) -> void
  {
    diagnostics.push_back({
      .severity = severity,
      .code = std::move(code),
      .message = std::move(message),
      .source_path = source_path.string(),
      .json_pointer = pointer.to_string(),
    });
  }

  auto GetGeometryDescriptorValidator() -> json_validator&
  {
    static auto validator
      = MakeJsonSchemaValidator(json::parse(kGeometryDescriptorSchema));
    return validator;
  }

  auto ValidateDescriptorSchema(std::vector<ImportDiagnostic>& diagnostics,
    const std::filesystem::path& source_path,
    const nlohmann::json& descriptor_doc) -> bool
  {
    const auto config = internal::JsonSchemaValidationDiagnosticConfig {
      .validation_failed_code
      = import_codes::kGeometryDescriptorSchemaValidationFailed,
      .validation_failed_prefix = "Geometry descriptor validation failed: ",
      .validator_failure_code
      = import_codes::kGeometryDescriptorSchemaValidatorFailure,
      .validator_failure_prefix
      = "Geometry descriptor schema validator failed: ",
    };

    return internal::ValidateJsonSchemaWithDiagnostics(
      GetGeometryDescriptorValidator(), descriptor_doc, config,
      [&](const std::string_view code, const std::string& message,
        const std::string& json_pointer) -> void {
        AddDiagnostic(diagnostics, source_path, ImportSeverity::kError,
          std::string(code), message, json::json_pointer { json_pointer });
      });
  }

  template <typename T>
  auto WritePod(serio::AnyWriter& writer, const T& value) -> bool
  {
    return static_cast<bool>(
      writer.WriteBlob(std::as_bytes(std::span<const T, 1>(&value, 1))));
  }

  auto BuildProceduralParamBlob(const json& lod_doc,
    std::string& full_mesh_name, std::vector<std::byte>& out_blob) -> bool
  {
    if (!lod_doc.contains("procedural")
      || !lod_doc.at("procedural").is_object()) {
      return false;
    }
    const auto& proc = lod_doc.at("procedural");
    const auto generator = proc.at("generator").get<std::string>();
    const auto mesh_name = proc.at("mesh_name").get<std::string>();
    full_mesh_name = generator + "/" + mesh_name;

    out_blob.clear();
    auto stream = serio::MemoryStream {};
    auto writer = serio::Writer(stream);
    const auto pack = writer.ScopedAlignment(1);

    const auto has_params
      = proc.contains("params") && proc.at("params").is_object();
    const auto& params = has_params ? proc.at("params") : json::object();

    const auto write_u32 = [&writer](const std::string& key, const json& obj,
                             const uint32_t default_value) -> bool {
      const auto value
        = obj.contains(key) ? obj.at(key).get<uint32_t>() : default_value;
      return WritePod(writer, value);
    };
    const auto write_f32 = [&writer](const std::string& key, const json& obj,
                             const float default_value) -> bool {
      if (!obj.contains(key)) {
        return WritePod(writer, default_value);
      }
      const auto value = ToCookedFloat(obj.at(key).get<double>());
      return value.has_value() && WritePod(writer, *value);
    };

    auto ok = true;
    if (generator == "Sphere") {
      ok = write_u32(
             "latitude_segments", params, recipe::kSphereLatitudeSegments)
        && write_u32(
          "longitude_segments", params, recipe::kSphereLongitudeSegments);
    } else if (generator == "SubdividedCube") {
      ok = write_u32("segments", params, recipe::kSubdividedCubeSegments);
    } else if (generator == "IcoSphere") {
      ok = write_u32(
        "subdivision_level", params, recipe::kIcoSphereSubdivisionLevel);
    } else if (generator == "Plane") {
      ok = write_u32("x_segments", params, recipe::kPlaneXSegments)
        && write_u32("y_segments", params, recipe::kPlaneYSegments)
        && write_f32("size", params, recipe::kPlaneSize);
    } else if (generator == "Cylinder") {
      ok = write_u32("segments", params, recipe::kCylinderSegments)
        && write_f32("height", params, recipe::kCylinderHeight)
        && write_f32("radius", params, recipe::kCylinderRadius);
    } else if (generator == "Cone") {
      ok = write_u32("segments", params, recipe::kConeSegments)
        && write_f32("height", params, recipe::kConeHeight)
        && write_f32("radius", params, recipe::kConeRadius);
    } else if (generator == "Capsule") {
      ok = write_u32(
             "hemisphere_segments", params, recipe::kCapsuleHemisphereSegments)
        && write_u32("radial_segments", params, recipe::kCapsuleRadialSegments)
        && write_f32("height", params, recipe::kCapsuleHeight)
        && write_f32("radius", params, recipe::kCapsuleRadius);
    } else if (generator == "Torus") {
      ok = write_u32("major_segments", params, recipe::kTorusMajorSegments)
        && write_u32("minor_segments", params, recipe::kTorusMinorSegments)
        && write_f32("major_radius", params, recipe::kTorusMajorRadius)
        && write_f32("minor_radius", params, recipe::kTorusMinorRadius);
    } else if (generator == "Quad") {
      ok = write_f32("width", params, recipe::kQuadWidth)
        && write_f32("height", params, recipe::kQuadHeight);
    } else {
      // Cube and ArrowGizmo do not consume params.
      ok = true;
    }

    if (!ok) {
      return false;
    }

    const auto bytes = stream.Data();
    out_blob.assign(bytes.begin(), bytes.end());
    return true;
  }

  //! Reads `document` as bounds; nothing when a corner holds a number a float
  //! cannot hold.
  auto ReadBounds(const json& document) -> std::optional<GeometrySource::Bounds>
  {
    auto bounds = GeometrySource::Bounds {};
    for (size_t axis = 0; axis < bounds.min.size(); ++axis) {
      const auto min = ToCookedFloat(document.at("min").at(axis).get<double>());
      const auto max = ToCookedFloat(document.at("max").at(axis).get<double>());
      if (!min.has_value() || !max.has_value()) {
        return std::nullopt;
      }
      bounds.min.at(axis) = *min;
      bounds.max.at(axis) = *max;
    }
    return bounds;
  }

  //! Reads the `bounds` of `owner` into `out`, or takes `inherited` when it has
  //! none. Refuses with `code` when they hold a number a float cannot hold.
  auto ReadOptionalBounds(const json& owner,
    const json::json_pointer& owner_pointer,
    const std::optional<GeometrySource::Bounds>& inherited,
    const std::filesystem::path& source_path, const std::string_view code,
    std::vector<ImportDiagnostic>& diagnostics,
    std::optional<GeometrySource::Bounds>& out) -> bool
  {
    if (!owner.contains("bounds")) {
      out = inherited;
      return true;
    }
    out = ReadBounds(owner.at("bounds"));
    if (out.has_value()) {
      return true;
    }
    AddDiagnostic(diagnostics, source_path, ImportSeverity::kError,
      std::string(code), "Bounds must be numbers within the range of a float",
      owner_pointer / "bounds");
    return false;
  }

  //! Reads `surfaces` and `lod_policy` into `source`, whose LODs are read.
  auto ReadAssetDefaults(const json& document,
    const std::filesystem::path& source_path,
    std::vector<ImportDiagnostic>& diagnostics, GeometrySource& source) -> bool
  {
    if (document.contains("surfaces")) {
      const auto declared = source.DeclaredSurfaces();
      const auto& surfaces = document.at("surfaces");
      for (size_t index = 0; index < surfaces.size(); ++index) {
        const auto& surface_doc = surfaces.at(index);
        const auto surface_pointer = json::json_pointer { "/surfaces" } / index;
        const auto id = data::SurfaceId::FromString(
          surface_doc.at("surface_id").get<std::string>());
        if (!id || std::ranges::find(declared, id.value()) == declared.end()) {
          AddDiagnostic(diagnostics, source_path, ImportSeverity::kError,
            std::string(import_codes::kGeometryDescriptorSurfaceUnknown),
            "Surface defaults name a surface no submesh declares",
            surface_pointer / "surface_id");
          return false;
        }
        if (std::ranges::find(
              source.surfaces, id.value(), &AuthoredSurfaceDefaults::surface_id)
          != source.surfaces.end()) {
          AddDiagnostic(diagnostics, source_path, ImportSeverity::kError,
            std::string(import_codes::kGeometryDescriptorSurfaceDuplicate),
            "Surface defaults name a surface more than once",
            surface_pointer / "surface_id");
          return false;
        }
        auto entry = AuthoredSurfaceDefaults { .surface_id = id.value() };
        if (surface_doc.contains("visible")) {
          entry.visible = surface_doc.at("visible").get<bool>();
        }
        if (surface_doc.contains("casts_shadows")) {
          entry.casts_shadows = surface_doc.at("casts_shadows").get<bool>();
        }
        source.surfaces.push_back(entry);
      }
    }
    if (document.contains("lod_policy")) {
      source.lod_policy = ReadLodPolicy(document.at("lod_policy"));
      if (!source.lod_policy.has_value()) {
        AddDiagnostic(diagnostics, source_path, ImportSeverity::kError,
          std::string(import_codes::kGeometryDescriptorLodPolicyInvalid),
          "LOD policy distance thresholds must not decrease, its "
          "screen-space error lists must not increase and must have equal "
          "lengths, and every number must lie within the range of a float",
          json::json_pointer { "/lod_policy" });
        return false;
      }
    }
    return true;
  }

  auto ReadSource(const json& document,
    const std::filesystem::path& source_path, const std::string_view anchor,
    const MountTable& mounts, std::vector<ImportDiagnostic>& diagnostics)
    -> std::optional<GeometrySource>
  {
    auto source = GeometrySource {};
    source.name = document.at("name").get<std::string>();
    if (!ReadOptionalBounds(document, json::json_pointer {}, std::nullopt,
          source_path, import_codes::kGeometryDescriptorBoundsInvalid,
          diagnostics, source.bounds)) {
      return std::nullopt;
    }
    if (document.contains("buffers")) {
      auto buffers = BufferSource::FromDeclarations(
        document.at("buffers"), source_path, anchor, mounts, diagnostics);
      if (!buffers.has_value()) {
        return std::nullopt;
      }
      source.buffers = std::move(*buffers);
    }
    const auto& lods = document.at("lods");
    source.lods.reserve(lods.size());
    for (size_t lod_index = 0; lod_index < lods.size(); ++lod_index) {
      const auto& lod_doc = lods.at(lod_index);
      const auto lod_pointer = json::json_pointer { "/lods" } / lod_index;
      auto lod = GeometrySource::Lod {};
      lod.name = lod_doc.at("name").get<std::string>();
      const auto type = lod_doc.at("mesh_type").get<std::string>();
      if (type == "standard" || type == "skinned") {
        if (!ReadOptionalBounds(lod_doc, lod_pointer, std::nullopt, source_path,
              import_codes::kGeometryDescriptorBoundsInvalid, diagnostics,
              lod.bounds)) {
          return std::nullopt;
        }
        auto buffers = GeometrySource::Buffers {
          .vertex = lod_doc.at("buffers").at("vb_ref").get<std::string>(),
          .index = lod_doc.at("buffers").at("ib_ref").get<std::string>(),
        };
        if (type == "skinned") {
          const auto& skin = lod_doc.at("skinning");
          auto skinned = GeometrySource::Skinned {
            .buffers = std::move(buffers),
            .joint_index = skin.at("joint_index_ref").get<std::string>(),
            .joint_weight = skin.at("joint_weight_ref").get<std::string>(),
            .inverse_bind = skin.at("inverse_bind_ref").get<std::string>(),
            .joint_remap = skin.at("joint_remap_ref").get<std::string>(),
            .skeleton = std::nullopt,
            .joint_count = skin.at("joint_count").get<uint16_t>(),
            .influences_per_vertex
            = skin.at("influences_per_vertex").get<uint16_t>(),
            .flags = skin.value("flags", uint32_t { 0 }),
          };
          if (skin.contains("skeleton_ref")) {
            skinned.skeleton = skin.at("skeleton_ref").get<std::string>();
          }
          lod.mesh = std::move(skinned);
        } else {
          lod.mesh = std::move(buffers);
        }
      } else {
        auto procedural = GeometrySource::Procedural {};
        if (!BuildProceduralParamBlob(
              lod_doc, procedural.name, procedural.parameters)) {
          AddDiagnostic(diagnostics, source_path, ImportSeverity::kError,
            std::string(import_codes::kGeometryProceduralParamsInvalid),
            "Failed encoding procedural parameter blob; a parameter may be "
            "outside the range of a float",
            lod_pointer / "procedural" / "params");
          return std::nullopt;
        }
        lod.mesh = std::move(procedural);
      }
      const auto& submeshes = lod_doc.at("submeshes");
      lod.submeshes.reserve(submeshes.size());
      for (size_t submesh_index = 0; submesh_index < submeshes.size();
        ++submesh_index) {
        const auto& submesh_doc = submeshes.at(submesh_index);
        const auto submesh_pointer = lod_pointer / "submeshes" / submesh_index;
        const auto surface = data::SurfaceId::FromString(
          submesh_doc.at("surface_id").get<std::string>());
        if (!surface || surface.value().IsNil()) {
          AddDiagnostic(diagnostics, source_path, ImportSeverity::kError,
            std::string(import_codes::kGeometryDescriptorSurfaceIdInvalid),
            "Submesh requires a non-nil canonical surface identity",
            submesh_pointer / "surface_id");
          return std::nullopt;
        }
        auto submesh = GeometrySource::Submesh {
          .name = submesh_doc.value(
            "name", "submesh_" + std::to_string(submesh_index)),
          .surface_id = surface.value(),
          .material = submesh_doc.at("material_ref").get<std::string>(),
          .bounds = std::nullopt,
          .views = {},
        };
        if (!ReadOptionalBounds(submesh_doc, submesh_pointer, lod.bounds,
              source_path,
              import_codes::kGeometryDescriptorSubmeshBoundsInvalid,
              diagnostics, submesh.bounds)) {
          return std::nullopt;
        }
        if (lod.bounds.has_value() && submesh.bounds.has_value()
          && !lod.bounds->Contains(*submesh.bounds)) {
          AddDiagnostic(diagnostics, source_path, ImportSeverity::kError,
            std::string(import_codes::kGeometryDescriptorSubmeshBoundsInvalid),
            "Submesh bounds must be ordered and lie inside the LOD bounds",
            submesh_pointer / "bounds");
          return std::nullopt;
        }
        const auto& views = submesh_doc.at("views");
        submesh.views.reserve(views.size());
        for (size_t view_index = 0; view_index < views.size(); ++view_index) {
          const auto& view_doc = views.at(view_index);
          const auto view_pointer = submesh_pointer / "views" / view_index;
          auto view = GeometrySource::View {
            .view_ref = view_doc.at("view_ref").get<std::string>(),
            .bounds = std::nullopt,
          };
          if (!ReadOptionalBounds(view_doc, view_pointer, submesh.bounds,
                source_path, import_codes::kGeometryDescriptorViewBoundsInvalid,
                diagnostics, view.bounds)) {
            return std::nullopt;
          }
          if (std::holds_alternative<GeometrySource::Procedural>(lod.mesh)
            && view.view_ref != data::kWholeBufferViewName) {
            AddDiagnostic(diagnostics, source_path, ImportSeverity::kError,
              std::string(import_codes::kGeometryProceduralViewRefInvalid),
              "Procedural submesh view_ref must be '__all__'",
              view_pointer / "view_ref");
            return std::nullopt;
          }
          if (submesh.bounds.has_value() && view.bounds.has_value()
            && !submesh.bounds->Contains(*view.bounds)) {
            AddDiagnostic(diagnostics, source_path, ImportSeverity::kError,
              std::string(import_codes::kGeometryDescriptorViewBoundsInvalid),
              "Mesh view bounds must be ordered and lie inside the submesh "
              "bounds",
              view_pointer / "bounds");
            return std::nullopt;
          }
          submesh.views.push_back(std::move(view));
        }
        lod.submeshes.push_back(std::move(submesh));
      }
      source.lods.push_back(std::move(lod));
    }
    if (!ReadAssetDefaults(document, source_path, diagnostics, source)) {
      return std::nullopt;
    }
    return source;
  }
} // namespace

auto GeometrySource::Bounds::Contains(const Bounds& inner) const -> bool
{
  for (size_t axis = 0; axis < inner.min.size(); ++axis) {
    if (!(inner.min.at(axis) <= inner.max.at(axis))
      || !(inner.min.at(axis) >= min.at(axis))
      || !(inner.max.at(axis) <= max.at(axis))) {
      return false;
    }
  }
  return true;
}

auto GeometrySource::Bounds::Union(const Bounds& other) const -> Bounds
{
  auto both = *this;
  for (size_t axis = 0; axis < both.min.size(); ++axis) {
    both.min.at(axis) = std::min(both.min.at(axis), other.min.at(axis));
    both.max.at(axis) = std::max(both.max.at(axis), other.max.at(axis));
  }
  return both;
}

auto GeometrySource::DeclaredSurfaces() const -> std::vector<data::SurfaceId>
{
  auto declared = std::vector<data::SurfaceId> {};
  for (const auto& lod : lods) {
    for (const auto& submesh : lod.submeshes) {
      if (std::ranges::find(declared, submesh.surface_id) == declared.end()) {
        declared.push_back(submesh.surface_id);
      }
    }
  }
  return declared;
}

auto GeometrySource::FromDescriptor(const std::string_view bytes,
  const std::filesystem::path& source_path, const std::string_view anchor,
  const MountTable& mounts, std::vector<ImportDiagnostic>& diagnostics)
  -> std::optional<GeometrySource>
{
  try {
    const auto document = json::parse(bytes);
    if (!ValidateDescriptorSchema(diagnostics, source_path, document)) {
      return std::nullopt;
    }
    return ReadSource(document, source_path, anchor, mounts, diagnostics);
  } catch (const json::exception& error) {
    AddDiagnostic(diagnostics, source_path, ImportSeverity::kError,
      std::string(import_codes::kGeometryDescriptorRequestInvalidJson),
      error.what());
    return std::nullopt;
  }
}

} // namespace oxygen::content::import::internal
