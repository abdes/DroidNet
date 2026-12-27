//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

#include <Oxygen/Content/ContentLoadError.h>
#include <Oxygen/Cooker/testing/AssetDescriptors.h>
#include <Oxygen/Cooker/testing/DescriptorDefects.h>
#include <Oxygen/Cooker/testing/GeometryBuilder.h>
#include <Oxygen/Cooker/testing/MaterialBuilder.h>
#include <Oxygen/Cooker/testing/PhysicsSidecarBuilder.h>
#include <Oxygen/Cooker/testing/ProductRefusal.h>
#include <Oxygen/Cooker/testing/SceneBuilder.h>
#include <Oxygen/Cooker/testing/ScriptBuilder.h>
#include <Oxygen/Cooker/testing/TextureBuilder.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/BufferResource.h>
#include <Oxygen/Data/CookedFormatError.h>
#include <Oxygen/Data/PakFormat_core.h>
#include <Oxygen/Data/PakFormat_physics.h>
#include <Oxygen/Data/SceneAsset.h>
#include <Oxygen/Data/SurfaceId.h>
#include <Oxygen/Testing/GTest.h>

namespace {

namespace data = oxygen::data;
namespace fixtures = oxygen::cooker::testing;
namespace physics = oxygen::data::pak::physics;
using data::CookedDefect;
using fixtures::DescriptorDefects;
using oxygen::content::ContentLoadFailure;

using Bytes = std::vector<std::byte>;

auto Key(const char* path) -> data::AssetKey
{
  return data::AssetKey::FromVirtualPath(path);
}

//! A scene of one node, and the sidecar of a body on it.
struct Paired final {
  Bytes scene;
  Bytes sidecar;
};

auto PairedSidecar() -> Paired
{
  auto main = fixtures::SceneBuilder { "Main" };
  auto bindings = fixtures::PhysicsSidecarBuilder {};
  bindings.RigidBody(
    main.Node("root"), Key("/Game/Crate.ocshape"), Key("/Game/Wood.opmat"));
  auto scene = main.Bytes();
  auto sidecar = bindings.Bytes(Key("/Game/Main.oscene"), scene, "Physics");
  return { .scene = std::move(scene), .sidecar = std::move(sidecar) };
}

auto BallShape() -> Bytes
{
  auto record = physics::CollisionShapeAssetDesc {};
  record.shape_type = physics::ShapeType::kSphere;
  record.material_asset_key = Key("/Game/Wood.opmat");
  return fixtures::CollisionShapeDescriptor("Ball", record).bytes;
}

auto JumpContext() -> Bytes
{
  auto context = fixtures::InputContextBuilder { "Gameplay" };
  context.Mapping(Key("/Game/Input/Jump.oiact"), "Space");
  return context.Bytes();
}

//! Expects `refusal` to accept the descriptor `valid`, and to give the code of
//! its loader for a version the loader does not read.
auto ExpectDescriptorRefusal(const Bytes& valid, const auto& refusal) -> void
{
  auto newer = valid;
  DescriptorDefects::SetVersion(newer, 0xFFU);

  EXPECT_EQ(refusal(valid), std::nullopt);
  EXPECT_EQ(refusal(newer), CookedDefect::kUnsupportedVersion);
}

NOLINT_TEST(ProductRefusalTest, DescriptorRefusalIsTheLoadersDefect)
{
  const auto paired = PairedSidecar();

  ExpectDescriptorRefusal(paired.scene, fixtures::SceneRefusal);
  ExpectDescriptorRefusal(paired.sidecar, fixtures::SidecarRefusal);
  ExpectDescriptorRefusal(fixtures::GeometryBuilder { "Crate" }.Bytes(),
    [](const Bytes& bytes) -> std::optional<CookedDefect> {
      return fixtures::GeometryRefusal(bytes);
    });
  ExpectDescriptorRefusal(
    fixtures::MaterialBuilder { "Wood" }.Bytes(), fixtures::MaterialRefusal);
  ExpectDescriptorRefusal(
    fixtures::ScriptBuilder { "Spin" }.Bytes(), fixtures::ScriptRefusal);
  ExpectDescriptorRefusal(fixtures::PhysicsMaterialDescriptor("Wood").bytes,
    fixtures::PhysicsMaterialRefusal);
  ExpectDescriptorRefusal(BallShape(), fixtures::CollisionShapeRefusal);
  ExpectDescriptorRefusal(fixtures::InputActionDescriptor("Jump").bytes,
    fixtures::InputActionRefusal);
  ExpectDescriptorRefusal(JumpContext(), fixtures::InputContextRefusal);
}

NOLINT_TEST(ProductRefusalTest, ContentHashRefusalIsTheHashChecksDefect)
{
  const auto valid = fixtures::PhysicsMaterialDescriptor("Wood").bytes;
  auto cleared = valid;
  DescriptorDefects::ClearContentHash(cleared);

  EXPECT_EQ(fixtures::ContentHashRefusal(valid), std::nullopt);
  EXPECT_EQ(
    fixtures::ContentHashRefusal(cleared), CookedDefect::kMissingDigest);
}

//! A sidecar that is itself broken pairs with no scene for another reason
//! than its target.
NOLINT_TEST(ProductRefusalTest, SidecarTargetRefusalIsThePairingsDefect)
{
  const auto paired = PairedSidecar();
  const auto scene = data::SceneAsset(Key("/Game/Main.oscene"), paired.scene);
  auto counted = paired.sidecar;
  DescriptorDefects::SetSidecarNodeCount(counted, 2U);
  auto broken = paired.sidecar;
  DescriptorDefects::SetVersion(broken, 0xFFU);

  EXPECT_EQ(
    fixtures::SidecarTargetRefusal(scene, paired.sidecar), std::nullopt);
  EXPECT_EQ(fixtures::SidecarTargetRefusal(scene, counted),
    CookedDefect::kInconsistent);
  EXPECT_THROW(static_cast<void>(fixtures::SidecarTargetRefusal(scene, broken)),
    std::logic_error);
}

//! A descriptor its loader accepts, and one that breaks a rule of the engine.
struct RuleCase final {
  Bytes valid;
  Bytes invalid;
};

//! A descriptor that follows its format and breaks a rule of the engine gives
//! its rule helper the loader's failure, and its format helper no defect to
//! return; a defect of the format is no rule either.
NOLINT_TEST(ProductRefusalTest, RuleRefusalIsTheLoadersFailure)
{
  const auto expect_rule
    = [](const RuleCase& test, const auto& rule, const auto& defect) -> void {
    auto newer = test.valid;
    DescriptorDefects::SetVersion(newer, 0xFFU);
    EXPECT_EQ(rule(test.valid), std::nullopt);
    EXPECT_EQ(rule(test.invalid), ContentLoadFailure::kContentInvalid);
    EXPECT_THROW(static_cast<void>(rule(newer)), std::logic_error);
    EXPECT_THROW(static_cast<void>(defect(test.invalid)), std::logic_error);
  };
  const auto surface = data::SurfaceId::FromStableIdentity("crate");
  auto crate = fixtures::GeometryBuilder { "Crate" };
  crate.Submesh(crate.ProceduralLod(), surface);
  auto nameless_surface = crate.Bytes();
  DescriptorDefects::ClearSurface(nameless_surface, surface);
  auto bare_shape = BallShape();
  auto shape = DescriptorDefects::CollisionShapeAt(bare_shape);
  shape.material_asset_key = {};
  DescriptorDefects::SetCollisionShape(bare_shape, shape);
  const auto jump = fixtures::InputActionDescriptor("Jump").bytes;
  auto nameless_action = jump;
  auto action = DescriptorDefects::InputActionAt(jump);
  action.header.name_offset = 0U;
  DescriptorDefects::SetInputAction(nameless_action, action);
  auto unknown_slot = JumpContext();
  DescriptorDefects::ReplaceString(unknown_slot, "Space", "Spacx");

  expect_rule({ .valid = crate.Bytes(), .invalid = nameless_surface },
    fixtures::GeometryRuleRefusal,
    [](const Bytes& bytes) -> std::optional<CookedDefect> {
      return fixtures::GeometryRefusal(bytes);
    });
  expect_rule({ .valid = BallShape(), .invalid = bare_shape },
    fixtures::CollisionShapeRuleRefusal, fixtures::CollisionShapeRefusal);
  expect_rule({ .valid = jump, .invalid = nameless_action },
    fixtures::InputActionRuleRefusal, fixtures::InputActionRefusal);
  expect_rule({ .valid = JumpContext(), .invalid = unknown_slot },
    fixtures::InputContextRuleRefusal, fixtures::InputContextRefusal);
}

NOLINT_TEST(ProductRefusalTest, TextureRefusalIsTheTextureLoadersDefect)
{
  const auto texture = fixtures::TextureBuilder {};
  const auto payload = texture.Payload();
  const auto valid = texture.Record(payload);
  auto resized = valid;
  resized.size_bytes += 1U;

  EXPECT_EQ(fixtures::TextureRefusal(valid, payload), std::nullopt);
  EXPECT_EQ(
    fixtures::TextureRefusal(resized, payload), CookedDefect::kSizeMismatch);
}

NOLINT_TEST(ProductRefusalTest, BufferRefusalIsTheBufferLoadersDefect)
{
  using data::BufferResource;
  const auto payload = Bytes(16U);
  const auto valid = data::pak::core::BufferResourceDesc {
    .size_bytes = 16U,
    .usage_flags
    = static_cast<uint32_t>(BufferResource::UsageFlags::kVertexBuffer),
    .element_stride = 4U,
  };
  auto partial = valid;
  partial.element_stride = 5U;

  EXPECT_EQ(fixtures::BufferRefusal(valid, payload), std::nullopt);
  EXPECT_EQ(
    fixtures::BufferRefusal(partial, payload), CookedDefect::kSizeMismatch);
}

//! A row's bytes may end early, which only the row helper can show.
NOLINT_TEST(ProductRefusalTest, BufferRowRefusalReadsTheRowsBytes)
{
  const auto empty = data::pak::core::BufferResourceDesc {};
  const auto row = std::as_bytes(std::span { &empty, 1U });

  EXPECT_EQ(fixtures::BufferRowRefusal(row), std::nullopt);
  EXPECT_EQ(fixtures::BufferRowRefusal(row.first(row.size() - 1U)),
    CookedDefect::kTruncated);
}

} // namespace
