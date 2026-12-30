
#include <cstdint>
#include <optional>

#include <glm/vector_relational.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Core/Transforms/IsFinite.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/MaterialDomain.h>
#include <Oxygen/Data/PakFormat_render.h>
#include <Oxygen/Vortex/Resources/DrawPasses.h>
#include <Oxygen/Vortex/Types/DrawFlags.h>
#include <Oxygen/Vortex/Types/PassMask.h>

namespace {

auto ClassifyMaterialPassMask(const oxygen::data::MaterialAsset* mat)
  -> oxygen::vortex::PassMask
{
  if (mat == nullptr) {
    return oxygen::vortex::PassMask { oxygen::vortex::PassMaskBit::kOpaque };
  }
  const auto domain = mat->GetMaterialDomain();

  namespace d = oxygen::data;
  namespace v = oxygen::vortex;
  oxygen::vortex::PassMask mask {};
  switch (domain) {
  case d::MaterialDomain::kUnknown:
  case d::MaterialDomain::kOpaque:
    mask.Set(v::PassMaskBit::kOpaque);
    break;
  case d::MaterialDomain::kAlphaBlended:
    mask.Set(v::PassMaskBit::kTransparent);
    break;
  case d::MaterialDomain::kMasked:
    mask.Set(v::PassMaskBit::kMasked);
    break;
  case d::MaterialDomain::kDecal:
  case d::MaterialDomain::kUserInterface:
  case d::MaterialDomain::kPostProcess:
    // These material domains do not have dedicated rendering paths yet in the
    // example render-graph. Classify them as transparent to avoid writing depth
    // for alpha-blended style content and to keep them out of the opaque depth
    // pre-pass.
    mask.Set(v::PassMaskBit::kTransparent);
    break;
  default:
    LOG_F(WARNING,
      "Material '{}' has unsupported domain {} (flags=0x{:08X}); "
      "classifying as Opaque",
      mat->GetAssetName(), static_cast<int>(domain), mat->GetFlags());
    mask.Set(v::PassMaskBit::kOpaque);
    break;
  }

  const bool alpha_test_enabled
    = (mat->GetFlags() & oxygen::data::pak::render::kMaterialFlag_AlphaTest)
    != 0U;
  if (alpha_test_enabled && !mask.IsSet(v::PassMaskBit::kTransparent)) {
    mask.Unset(v::PassMaskBit::kOpaque);
    mask.Set(v::PassMaskBit::kMasked);
  }

  // Double-sided is explicit and data-driven via the PAK material flag.
  // Render passes use it to pick appropriate cull mode.
  if (mat->IsDoubleSided()) {
    mask.Set(v::PassMaskBit::kDoubleSided);
  }

  DLOG_F(2, "Material classify: name='{}' domain={} flags=0x{:08X} -> {}",
    mat->GetAssetName(), static_cast<int>(domain), mat->GetFlags(), mask);
  return mask;
}

auto ApplyShadowCasterPassRouting(oxygen::vortex::PassMask mask,
  const bool cast_shadows) -> oxygen::vortex::PassMask
{
  if (!cast_shadows) {
    return mask;
  }

  // TODO(post-v0.1, EV01-SHADOW-BLEND): Add blended shadow transmission
  // semantics; routing Blend through the opaque/masked depth path would give
  // wrong shadows. Scope:
  // ROADMAP.md#ev01-shadow-blend
  const bool supports_shadow_casting
    = mask.IsSet(oxygen::vortex::PassMaskBit::kOpaque)
    || mask.IsSet(oxygen::vortex::PassMaskBit::kMasked);
  if (supports_shadow_casting) {
    mask.Set(oxygen::vortex::PassMaskBit::kShadowCaster);
  }
  return mask;
}

} // namespace

namespace oxygen::vortex::resources {

auto PassesOf(const data::MaterialAsset* const material,
  const DrawTraits& traits) -> PassMask
{
  auto passes = ApplyShadowCasterPassRouting(
    ClassifyMaterialPassMask(material), traits.casts_shadows);
  if (traits.dissolves && passes.IsSet(PassMaskBit::kOpaque)) {
    // Its pipeline has to be one that can leave out pixels.
    passes.Unset(PassMaskBit::kOpaque);
    passes.Set(PassMaskBit::kMasked);
  }
  if (traits.mirrored) {
    passes.Set(PassMaskBit::kReverseWinding);
  }
  return passes;
}

auto PrimitiveFlagsOf(const DrawTraits& traits) -> std::uint32_t
{
  auto flags = 0U;
  if (!traits.receives_shadows) {
    flags |= static_cast<std::uint32_t>(
      DrawPrimitiveFlagBits::kDisableShadowReception);
  }
  if (traits.is_static) {
    flags
      |= static_cast<std::uint32_t>(DrawPrimitiveFlagBits::kStaticShadowCaster);
  }
  return flags;
}

auto FindBox(const data::MeshView& view) -> std::optional<DrawBox>
{
  const auto min = view.BoundingBoxMin();
  const auto max = view.BoundingBoxMax();
  if (!transforms::IsFinite(min) || !transforms::IsFinite(max)
    || !glm::all(glm::lessThanEqual(min, max))) {
    return std::nullopt;
  }
  return DrawBox {
    .center = 0.5F * (min + max),
    .extent = 0.5F * (max - min),
  };
}

} // namespace oxygen::vortex::resources
