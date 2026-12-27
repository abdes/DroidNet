//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Tools/Inspector/SceneMetadata.cpp

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <Oxygen/Base/NoStd.h>
#include <Oxygen/Cooker/Tools/Common/ToolApp.h>
#include <Oxygen/Cooker/Tools/Inspector/SceneMetadata.h>
#include <Oxygen/Cooker/Tools/Inspector/test/InspectorReportTest.h>
#include <Oxygen/Cooker/testing/CookedBytes.h>
#include <Oxygen/Cooker/testing/DescriptorDefects.h>
#include <Oxygen/Cooker/testing/LooseCookedRoot.h>
#include <Oxygen/Cooker/testing/SceneBuilder.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/PakFormat_world.h>
#include <Oxygen/Data/SceneChangeValues.h>
#include <Oxygen/Data/SceneIds.h>
#include <Oxygen/Data/SceneRecordFields.h>
#include <Oxygen/Data/Schema/Generated.SceneChanges.h>
#include <Oxygen/Data/Schema/Generated.SceneComponents.h>
#include <Oxygen/Testing/GTest.h>

namespace {

namespace world = oxygen::data::pak::world;
using oxygen::content::inspection::SceneMetadataOptions;

//! `RunSceneMetadataReport` as the tool runs it: the error, if any, goes to
//! stderr, and the result is the process exit code.
auto RunSceneMetadataReport(const SceneMetadataOptions& options) -> int
{
  return oxygen::content::toolkit::ExitCodeOf(std::cerr, [&] {
    return oxygen::content::inspection::RunSceneMetadataReport(options);
  });
}

using oxygen::cooker::testing::DescriptorDefects;
using oxygen::cooker::testing::LooseCookedFiles;
using oxygen::cooker::testing::LooseCookedRoot;
using oxygen::cooker::testing::NodeFlags;
using oxygen::cooker::testing::NodeTransform;
using oxygen::cooker::testing::SceneBuilder;
using oxygen::cooker::testing::SceneNode;
using oxygen::data::schema::OverrideId;
using oxygen::data::schema::SchemaValue;

//! The library every inspected root is written from: the `Content` root.
auto ContentRoot() -> LooseCookedRoot { return LooseCookedRoot { "Content" }; }

constexpr auto kInspectionLeaf = "Scenes/Inspection.oscene";

//! The scene of one node, `Root`, with the flags `flags`.
struct InspectionScene {
  SceneBuilder builder;
  SceneNode root;
};

auto MakeInspectionScene(const NodeFlags flags = {}) -> InspectionScene
{
  auto builder = SceneBuilder { "Inspection" };
  const auto root = builder.Node("Root");
  builder.Flags(root, flags);
  return { .builder = std::move(builder), .root = root };
}

//! The library that holds `scene` as the inspection scene.
auto LibraryOf(const InspectionScene& scene) -> LooseCookedRoot
{
  auto library = ContentRoot();
  library.Scene(kInspectionLeaf, scene.builder);
  return library;
}

//! A property of a component kind.
struct PropertyName {
  std::string_view kind;
  std::string_view key;
};

//! The property `name` of a report node, or null.
auto Property(const nlohmann::json& node, const PropertyName& name)
  -> nlohmann::json
{
  for (const auto& component : node.at("components")) {
    if (component.at("kind").get<std::string>() != name.kind) {
      continue;
    }
    for (const auto& property : component.at("properties")) {
      if (property.at("key").get<std::string>() == name.key) {
        return property;
      }
    }
  }
  return nullptr;
}

//! The value of the property `key` of the component `kind`, or null.
auto Value(const nlohmann::json& node, const PropertyName& name)
  -> nlohmann::json
{
  const auto property = Property(node, name);
  return property.is_null() ? property : property.at("value");
}

//! The report node of `row` with the node ID `id` in occurrence `occurrence`.
auto FindNode(const nlohmann::json& row, const std::size_t occurrence,
  const oxygen::data::NodeId& id) -> nlohmann::json
{
  for (const auto& node : row.at("nodes")) {
    if (node.at("occurrence") == occurrence
      && node.at("node_id") == nostd::to_string(id)) {
      return node;
    }
  }
  return nullptr;
}

//! The report row of the scene with the virtual path `virtual_path`.
auto FindScene(const nlohmann::json& report,
  const std::string_view virtual_path) -> nlohmann::json
{
  for (const auto& row : report.at("scenes")) {
    if (row.at("virtual_path").get<std::string>() == virtual_path) {
      return row;
    }
  }
  return nullptr;
}

constexpr float kModelX = 1.0F;
constexpr float kCarX = 2.0F;
constexpr float kStreetX = 3.0F;
constexpr float kCarRange = 7.0F;
constexpr auto kBodyAngles = std::array { 10.0F, 20.0F, 30.0F };

constexpr auto kModelPath = "/Content/Scenes/Model.oscene";
constexpr auto kCarPath = "/Content/Scenes/Car.oscene";
constexpr auto kStreetPath = "/Content/Scenes/Street.oscene";
constexpr auto kLonelyPath = "/Content/Scenes/Lonely.oscene";
constexpr auto kGonePath = "/Content/Scenes/Gone.oscene";

auto KeyOf(const std::string_view virtual_path) -> oxygen::data::AssetKey
{
  return oxygen::data::AssetKey::FromVirtualPath(virtual_path);
}

auto UnknownNode() -> oxygen::data::NodeId
{
  return oxygen::data::NodeId::FromStableIdentity("/test/node/none");
}

//! The change value of `override_id` set to `value`.
auto Encoded(const OverrideId override_id, const SchemaValue& value)
  -> world::OverrideValue
{
  const auto encoded = oxygen::data::schema::EncodeChange(override_id, value);
  if (!encoded.has_value()) {
    throw std::runtime_error("The test change does not encode");
  }
  return *encoded;
}

//! A scene whose root `root` has a child `holder` that instances `source`.
struct InstancingScene {
  SceneBuilder builder;
  SceneNode holder;
};

struct InstancingSpec {
  std::string_view root;
  std::string_view holder;
  oxygen::data::AssetKey source;
};

auto Instancing(const InstancingSpec& spec) -> InstancingScene
{
  auto builder = SceneBuilder { spec.root };
  const auto top = builder.Node(spec.root);
  const auto child = builder.Node(spec.holder, top);
  builder.Instance(child, spec.source);
  return { .builder = std::move(builder), .holder = child };
}

//! `Body` (rotated) with a child `Wheel` at x = 1 that holds a point light.
struct ModelFixture {
  SceneBuilder builder;
  SceneNode wheel;
};

auto Model() -> ModelFixture
{
  auto builder = SceneBuilder { "Model" };
  const auto body = builder.Node("Body");
  const auto wheel = builder.Node("Wheel", body);
  auto rotated = NodeTransform {};
  std::ranges::copy(
    world::EulerXyzDegreesToQuaternion(kBodyAngles), rotated.rotation.begin());
  builder.Place(body, rotated);
  builder.Place(wheel, { .translation = { kModelX, 0.0F, 0.0F } });
  builder.PointLight(wheel);
  return { .builder = std::move(builder), .wheel = wheel };
}

//! Street instances Car, which instances Model. Car moves the wheel to x = 2
//! and sets its light's range; Street moves it to x = 3 and changes a node
//! Car does not have. Lonely instances a scene the root does not hold.
struct NestedScenes {
  ModelFixture model;
  InstancingScene car;
  InstancingScene street;
  InstancingScene lonely;

  [[nodiscard]] auto WheelId() const -> oxygen::data::NodeId
  {
    return model.builder.IdOf(model.wheel);
  }

  [[nodiscard]] auto CarHolderId() const -> oxygen::data::NodeId
  {
    return car.builder.IdOf(car.holder);
  }
};

auto MakeNestedScenes() -> NestedScenes
{
  auto scenes = NestedScenes {
    .model = Model(),
    .car = Instancing(
      { .root = "Car", .holder = "CarHolder", .source = KeyOf(kModelPath) }),
    .street = Instancing({
      .root = "Street",
      .holder = "StreetHolder",
      .source = KeyOf(kCarPath),
    }),
    .lonely = Instancing({
      .root = "Lonely",
      .holder = "LonelyHolder",
      .source = KeyOf(kGonePath),
    }),
  };
  scenes.car.builder
    .Change(scenes.car.holder, { scenes.WheelId() },
      OverrideId::kTransformPositionX,
      Encoded(OverrideId::kTransformPositionX, kCarX))
    .Change(scenes.car.holder, { scenes.WheelId() },
      OverrideId::kPointLightRange,
      Encoded(OverrideId::kPointLightRange, kCarRange));
  scenes.street.builder
    .Change(scenes.street.holder, { scenes.CarHolderId(), scenes.WheelId() },
      OverrideId::kTransformPositionX,
      Encoded(OverrideId::kTransformPositionX, kStreetX))
    .Change(scenes.street.holder, { UnknownNode() },
      OverrideId::kTransformPositionY,
      Encoded(OverrideId::kTransformPositionY, 1.0F));
  return scenes;
}

//! The library that holds every scene of `scenes`.
auto LibraryOf(const NestedScenes& scenes) -> LooseCookedRoot
{
  constexpr auto leaf = [](const std::string_view virtual_path) -> auto {
    return virtual_path.substr(std::string_view { "/Content/" }.size());
  };
  auto library = ContentRoot();
  library.Scene(leaf(kModelPath), scenes.model.builder);
  library.Scene(leaf(kCarPath), scenes.car.builder);
  library.Scene(leaf(kStreetPath), scenes.street.builder);
  library.Scene(leaf(kLonelyPath), scenes.lonely.builder);
  return library;
}

class InspectorSceneMetadataTest
  : public oxygen::content::inspection::testing::InspectorReportTest {
protected:
  //! Reports the root `files`, or only its scene `virtual_path`; returns the
  //! exit code.
  auto Report(const LooseCookedFiles& files,
    const std::string_view virtual_path = {}) -> int
  {
    return RunSceneMetadataReport({
      .cooked_root = WriteRoot(files).string(),
      .output = ReportPath("scenes.json").string(),
      .virtual_path = std::string(virtual_path),
    });
  }

  [[nodiscard]] auto ReadReport() const -> nlohmann::json
  {
    auto report = ReadJson({
      .name = "scenes.json",
      .schema = "oxygen.cooked-scenes.schema.json",
    });
    EXPECT_EQ(report.at("schema_version"),
      oxygen::content::inspection::kSceneMetadataSchemaVersion);
    return report;
  }
};

//! A scene that cannot be read is an incomplete row that says why, and fails
//! the report.
NOLINT_TEST_F(InspectorSceneMetadataTest, UnreadableSceneIsAnIncompleteRow)
{
  // Arrange
  constexpr uint8_t kRetiredVersion = 4U;
  auto retired = MakeInspectionScene().builder.Bytes();
  DescriptorDefects::SetVersion(retired, kRetiredVersion);
  auto old_library = ContentRoot();
  old_library.Add({
    .type = oxygen::data::AssetType::kScene,
    .leaf = std::string(kInspectionLeaf),
    .descriptor = std::move(retired),
  });
  const auto library = LibraryOf(MakeInspectionScene());
  auto truncated = library.Files();
  truncated.at(library.StoredPath(kInspectionLeaf)).pop_back();

  for (const auto& files : { old_library.Files(), truncated }) {
    // Act
    const auto exit_code = Report(files);

    // Assert
    EXPECT_EQ(exit_code, 2);
    const auto report = ReadReport();
    EXPECT_EQ(report.at("complete"), false);
    ASSERT_EQ(report.at("scenes").size(), 1U);
    const auto& row = report.at("scenes").front();
    EXPECT_EQ(row.at("virtual_path"), "/Content/Scenes/Inspection.oscene");
    EXPECT_EQ(row.at("complete"), false);
    EXPECT_FALSE(row.at("diagnostic").get<std::string>().empty());
    EXPECT_THAT(row.at("nodes"), testing::IsEmpty());
  }
}

NOLINT_TEST_F(
  InspectorSceneMetadataTest, ReportsNativeIdentityAndEverySourceMode)
{
  using oxygen::data::schema::ShadowSource;
  using oxygen::data::schema::VisibilitySource;
  struct FlagsCase {
    uint32_t values;
    uint32_t inherited;
    VisibilitySource visible;
    ShadowSource shadows;
  };
  constexpr auto cases = std::array {
    FlagsCase {
      .values = 0U,
      .inherited = 0U,
      .visible = VisibilitySource::kHidden,
      .shadows = ShadowSource::kOff,
    },
    FlagsCase {
      .values = world::kSceneNodeFlags_Inheritable,
      .inherited = 0U,
      .visible = VisibilitySource::kShown,
      .shadows = ShadowSource::kOn,
    },
    FlagsCase {
      .values = 0U,
      .inherited = world::kSceneNodeFlags_Inheritable,
      .visible = VisibilitySource::kInherit,
      .shadows = ShadowSource::kInherit,
    },
  };
  for (const auto& test : cases) {
    const auto visible = static_cast<int>(std::to_underlying(test.visible));
    const auto shadows = static_cast<int>(std::to_underlying(test.shadows));
    SCOPED_TRACE(visible);
    const auto scene = MakeInspectionScene({
      .values = test.values,
      .inherited = test.inherited,
    });
    ASSERT_EQ(Report(LibraryOf(scene).Files()), 0);
    const auto report = ReadReport();
    EXPECT_EQ(report.at("complete"), true);
    ASSERT_EQ(report.at("scenes").size(), 1U);
    const auto& row = report.at("scenes").front();
    EXPECT_EQ(row.at("descriptor_version"), world::kSceneAssetVersion);
    EXPECT_EQ(row.at("asset_key"),
      nostd::to_string(oxygen::data::AssetKey::FromVirtualPath(
        "/Content/Scenes/Inspection.oscene")));
    ASSERT_EQ(row.at("nodes").size(), 1U);
    const auto& node = row.at("nodes").front();
    EXPECT_EQ(node.at("index"), 0U);
    EXPECT_EQ(node.at("parent"), nullptr);
    EXPECT_EQ(node.at("name"), "Root");
    const auto id = nostd::to_string(scene.builder.IdOf(scene.root));
    EXPECT_EQ(node.at("node_id"), id);
    EXPECT_EQ(node.at("root"), id);
    EXPECT_THAT(node.at("node_path"), testing::IsEmpty());
    EXPECT_EQ(
      Value(node, { .kind = "node-flags", .key = "/visible" }), visible);
    EXPECT_EQ(
      Value(node, { .kind = "node-flags", .key = "/casts_shadows" }), shadows);
    EXPECT_EQ(Value(node, { .kind = "node-flags", .key = "/receives_shadows" }),
      shadows);
  }
}

//! The outermost scene's change wins two levels down, each value names the
//! occurrence that supplies it, and each instanced scene's roots hang under
//! its instance root. Street's nodes come first (Street, StreetHolder), then
//! Car's (Car, CarHolder), then Model's (Body, Wheel).
NOLINT_TEST_F(InspectorSceneMetadataTest, ComposesNestedInstances)
{
  const auto scenes = MakeNestedScenes();

  ASSERT_EQ(Report(LibraryOf(scenes).Files()), 0);

  const auto report = ReadReport();
  EXPECT_EQ(report.at("complete"), true);
  const auto street = FindScene(report, kStreetPath);
  ASSERT_FALSE(street.is_null());
  EXPECT_EQ(street.at("complete"), true);
  const auto& occurrences = street.at("occurrences");
  ASSERT_EQ(occurrences.size(), 3U);
  EXPECT_EQ(occurrences.at(0).at("parent"), nullptr);
  EXPECT_EQ(occurrences.at(1).at("virtual_path"), kCarPath);
  EXPECT_EQ(occurrences.at(1).at("parent"), 0U);
  EXPECT_EQ(occurrences.at(1).at("instance_root"), 1U);
  EXPECT_EQ(occurrences.at(2).at("virtual_path"), kModelPath);
  EXPECT_EQ(occurrences.at(2).at("parent"), 1U);
  EXPECT_EQ(occurrences.at(2).at("instance_root"), 3U);
  const auto& nodes = street.at("nodes");
  ASSERT_EQ(nodes.size(), 6U);

  const auto wheel = FindNode(street, 2U, scenes.WheelId());
  ASSERT_FALSE(wheel.is_null());
  EXPECT_EQ(
    nodes.at(1).at("instance").at("source"), nostd::to_string(KeyOf(kCarPath)));
  EXPECT_EQ(nodes.at(3).at("instance").at("source"),
    nostd::to_string(KeyOf(kModelPath)));
  EXPECT_EQ(nodes.at(0).at("parent"), nullptr);
  EXPECT_EQ(nodes.at(2).at("parent"), 1U);
  EXPECT_EQ(nodes.at(3).at("parent"), 2U);
  EXPECT_EQ(nodes.at(4).at("parent"), 3U);
  EXPECT_EQ(wheel.at("parent"), 4U);
  EXPECT_EQ(wheel.at("defining_scene"), nostd::to_string(KeyOf(kModelPath)));
  EXPECT_EQ(wheel.at("root"), nodes.at(1).at("node_id"));
  EXPECT_EQ(wheel.at("node_path"),
    nlohmann::json::array({
      nostd::to_string(scenes.CarHolderId()),
      nostd::to_string(scenes.WheelId()),
    }));

  const auto x
    = Property(wheel, { .kind = "transform", .key = "/local_position/0" });
  ASSERT_FALSE(x.is_null());
  EXPECT_EQ(x.at("value"), kStreetX);
  EXPECT_EQ(x.at("supplier"), 0U);
  const auto range
    = Property(wheel, { .kind = "point-light", .key = "/range" });
  ASSERT_FALSE(range.is_null());
  EXPECT_EQ(range.at("value"), kCarRange);
  EXPECT_EQ(range.at("supplier"), 1U);
  const auto y
    = Property(wheel, { .kind = "transform", .key = "/local_position/1" });
  ASSERT_FALSE(y.is_null());
  EXPECT_EQ(y.at("value"), 0.0F);
  EXPECT_EQ(y.at("supplier"), 2U);
  const auto rotation = Value(nodes.at(4),
    { .kind = "transform", .key = "/local_rotation_euler_degrees" });
  ASSERT_EQ(rotation.size(), kBodyAngles.size());
  for (auto i = 0U; i < kBodyAngles.size(); ++i) {
    EXPECT_NEAR(rotation.at(i).get<float>(), kBodyAngles.at(i), 1e-3F);
  }
}

//! Each scene composes alone: Car's own change supplies its wheel's position,
//! and a scene without instances composes to itself.
NOLINT_TEST_F(InspectorSceneMetadataTest, ComposesEveryScene)
{
  const auto scenes = MakeNestedScenes();

  ASSERT_EQ(Report(LibraryOf(scenes).Files()), 0);

  const auto report = ReadReport();
  EXPECT_EQ(report.at("scenes").size(), 4U);
  const auto car = FindScene(report, kCarPath);
  const auto model = FindScene(report, kModelPath);
  ASSERT_FALSE(car.is_null() || model.is_null());
  const auto wheel = FindNode(car, 1U, scenes.WheelId());
  ASSERT_FALSE(wheel.is_null());
  const auto x
    = Property(wheel, { .kind = "transform", .key = "/local_position/0" });
  ASSERT_FALSE(x.is_null());
  EXPECT_EQ(x.at("value"), kCarX);
  EXPECT_EQ(x.at("supplier"), 0U);
  EXPECT_EQ(model.at("occurrences").size(), 1U);
  const auto own = FindNode(model, 0U, scenes.WheelId());
  ASSERT_FALSE(own.is_null());
  EXPECT_EQ(
    Value(own, { .kind = "transform", .key = "/local_position/0" }), kModelX);
  EXPECT_THAT(own.at("node_path"), testing::IsEmpty());
  EXPECT_THAT(model.at("unresolved"), testing::IsEmpty());
  EXPECT_THAT(model.at("issues"), testing::IsEmpty());
}

//! A change that names no node is reported, addressed as its scene made it.
NOLINT_TEST_F(InspectorSceneMetadataTest, ReportsUnresolvedChanges)
{
  const auto files = LibraryOf(MakeNestedScenes()).Files();

  ASSERT_EQ(Report(files, kStreetPath), 0);

  const auto street = FindScene(ReadReport(), kStreetPath);
  ASSERT_FALSE(street.is_null());
  ASSERT_EQ(street.at("unresolved").size(), 1U);
  const auto& change = street.at("unresolved").front();
  EXPECT_EQ(change.at("supplier"), 0U);
  EXPECT_EQ(change.at("instance_root"), 1U);
  EXPECT_EQ(change.at("node_path"),
    nlohmann::json::array({ nostd::to_string(UnknownNode()) }));
  EXPECT_EQ(change.at("property").at("key"), "/local_position/1");
}

//! An instanced scene the root does not hold is an issue of its instance
//! root; the scene still composes.
NOLINT_TEST_F(InspectorSceneMetadataTest, ReportsMissingInstancedScene)
{
  const auto files = LibraryOf(MakeNestedScenes()).Files();

  ASSERT_EQ(Report(files, kLonelyPath), 0);

  const auto lonely = FindScene(ReadReport(), kLonelyPath);
  ASSERT_FALSE(lonely.is_null());
  EXPECT_EQ(lonely.at("complete"), true);
  EXPECT_EQ(lonely.at("nodes").size(), 2U);
  ASSERT_EQ(lonely.at("issues").size(), 1U);
  const auto& issue = lonely.at("issues").front();
  EXPECT_EQ(issue.at("code"), "scene.instance.missing");
  EXPECT_EQ(issue.at("node"), 1U);
  EXPECT_EQ(issue.at("scene"), nostd::to_string(KeyOf(kGonePath)));
}

//! A virtual path composes that scene alone; one the root does not hold
//! reports no scene.
NOLINT_TEST_F(InspectorSceneMetadataTest, VirtualPathSelectsOneScene)
{
  const auto files = LibraryOf(MakeNestedScenes()).Files();

  ASSERT_EQ(Report(files, kCarPath), 0);
  const auto report = ReadReport();
  ASSERT_EQ(report.at("scenes").size(), 1U);
  EXPECT_EQ(report.at("scenes").front().at("virtual_path"), kCarPath);

  ASSERT_EQ(Report(files, "/Content/Scenes/Unknown.oscene"), 0);
  EXPECT_THAT(ReadReport().at("scenes"), testing::IsEmpty());
}

} // namespace
