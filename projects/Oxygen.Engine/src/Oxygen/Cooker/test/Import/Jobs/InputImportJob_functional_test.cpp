//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Import/Internal/Pipelines/InputImportPipeline.cpp

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include <Oxygen/Content/LooseCookedIndex.h>
#include <Oxygen/Cooker/Import/ImportCodes.h>
#include <Oxygen/Cooker/Import/ImportReport.h>
#include <Oxygen/Cooker/Import/ImportRequest.h>
#include <Oxygen/Cooker/test/Support/AuthoredFiles.h>
#include <Oxygen/Cooker/test/Support/CookedFiles.h>
#include <Oxygen/Cooker/test/Support/Diagnostics.h>
#include <Oxygen/Cooker/test/Support/FileIo.h>
#include <Oxygen/Cooker/test/Support/ImportHarness.h>
#include <Oxygen/Cooker/test/Support/TestPaths.h>
#include <Oxygen/Cooker/testing/DescriptorDefects.h>
#include <Oxygen/Cooker/testing/LooseCookedRoot.h>
#include <Oxygen/Cooker/testing/Materialize.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/PakFormat_input.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::content::import::test {

namespace {

  using nlohmann::json;
  using oxygen::cooker::test::CookedFile;
  using oxygen::cooker::test::HasDiagnosticCode;
  using oxygen::cooker::test::ImportServiceTest;
  using oxygen::cooker::test::InputSource;
  using oxygen::cooker::test::ReadBytes;
  using oxygen::cooker::test::SourceMountPath;
  using oxygen::cooker::test::WriteText;
  using oxygen::cooker::testing::DescriptorDefects;
  using oxygen::cooker::testing::LooseCookedRoot;
  using oxygen::cooker::testing::Materialize;
  using oxygen::data::AssetKey;
  using oxygen::data::AssetType;
  using oxygen::data::pak::input::InputTriggerBehavior;
  using oxygen::data::pak::input::InputTriggerType;

  constexpr auto kPlayer = std::string_view { "/Content/Input/Player.input" };

  //! The key of the product `leaf` of the source `identity`.
  auto ProductKey(const std::string_view identity, const std::string_view leaf)
    -> AssetKey
  {
    return AssetKey::FromVirtualPath(
      std::string(identity) + "/" + std::string(leaf));
  }

  //! A source declaring `Jump` and `Move`, whose context `Gameplay` maps
  //! `Jump` to `Space` with `triggers`.
  auto PlayerSource(json triggers = json::array()) -> InputSource
  {
    auto source = InputSource { std::string(kPlayer) };
    source.Action("Jump", "bool")
      .Action("Move", "axis2d")
      .Context("Gameplay", 7);
    return source.Append("/contexts/0/mappings",
      {
        { "action", "Jump" },
        { "slot", "Space" },
        { "triggers", std::move(triggers) },
      });
  }

  class InputImportJobTest : public ImportServiceTest {
  protected:
    //! Cooks `source` into `cooked_root`; references to other sources resolve
    //! through `context_roots` beneath it.
    auto Cook(const InputSource& source,
      const std::filesystem::path& cooked_root,
      std::vector<std::filesystem::path> context_roots = {})
      -> std::optional<ImportReport>
    {
      const auto file = TempDir() / "sources"
        / (std::filesystem::path(source.Identity()).filename().string()
          + ".json");
      WriteText(file, source.Text());
      auto request = ImportRequest {};
      request.source_path = file;
      request.source_mount_path = SourceMountPath(file);
      request.cooked_root = cooked_root;
      request.cooked_context_roots = std::move(context_roots);
      request.asset_virtual_path = source.Identity();
      request.input.emplace();
      return Import(std::move(request));
    }

    //! The cooked context `Gameplay` of the player source in `cooked_root`.
    [[nodiscard]] static auto Gameplay(const std::filesystem::path& cooked_root)
      -> std::vector<std::byte>
    {
      return ReadBytes(
        CookedFile(cooked_root, "Input/Player.input/Gameplay.oimap"));
    }
  };

  //! Each action and context is cooked under the source's identity, and the
  //! context maps the action its source names.
  NOLINT_TEST_F(InputImportJobTest, CooksEachProductUnderTheSourceIdentity)
  {
    const auto report = Cook(PlayerSource(), CookedRoot());

    ASSERT_HAS_VALUE(report);
    ASSERT_TRUE(report->success);
    const auto index = lc::LooseCookedIndex::LoadFromRoot(CookedRoot());
    EXPECT_EQ(index.FindAssetType(ProductKey(kPlayer, "Jump.oiact")),
      static_cast<uint8_t>(AssetType::kInputAction));
    EXPECT_EQ(index.FindAssetType(ProductKey(kPlayer, "Move.oiact")),
      static_cast<uint8_t>(AssetType::kInputAction));
    EXPECT_EQ(index.FindAssetType(ProductKey(kPlayer, "Gameplay.oimap")),
      static_cast<uint8_t>(AssetType::kInputMappingContext));
    const auto context = Gameplay(CookedRoot());
    EXPECT_EQ(DescriptorDefects::InputContextAt(context).default_priority, 7);
    const auto mapping = DescriptorDefects::InputMappingAt(context, 0U);
    EXPECT_EQ(mapping.action_asset_key, ProductKey(kPlayer, "Jump.oiact"));
    EXPECT_EQ(mapping.trigger_count, 0U);
  }

  //! Every authored trigger field reaches the field the runtime reads.
  NOLINT_TEST_F(InputImportJobTest, CooksEveryTriggerField)
  {
    const auto source = PlayerSource(json::parse(R"([
      { "type": "hold", "hold_time": 0.5, "behavior": "explicit" },
      { "type": "pulse", "interval": 0.25, "actuation_threshold": 0.75 },
      { "type": "tap", "hold_time": 0.2 },
      { "type": "chord", "linked_action": "Move", "behavior": "blocker" },
      {
        "type": "action_chain",
        "linked_action": "Move",
        "max_delay": 0.75,
        "require_prerequisite_held": true
      },
      {
        "type": "combo",
        "combo_actions": [
          { "action": "Move", "completion_states": 2, "time_to_complete": 0.5 }
        ]
      }
    ])"));

    const auto report = Cook(source, CookedRoot());

    ASSERT_HAS_VALUE(report);
    ASSERT_TRUE(report->success);
    const auto context = Gameplay(CookedRoot());
    const auto move = ProductKey(kPlayer, "Move.oiact");
    ASSERT_EQ(DescriptorDefects::InputMappingAt(context, 0U).trigger_count, 6U);

    const auto hold = DescriptorDefects::InputTriggerAt(context, 0U);
    EXPECT_EQ(hold.type, InputTriggerType::kHold);
    EXPECT_EQ(hold.behavior, InputTriggerBehavior::kExplicit);
    EXPECT_FLOAT_EQ(hold.fparams[0], 0.5F);

    const auto pulse = DescriptorDefects::InputTriggerAt(context, 1U);
    EXPECT_EQ(pulse.type, InputTriggerType::kPulse);
    EXPECT_FLOAT_EQ(pulse.actuation_threshold, 0.75F);
    EXPECT_FLOAT_EQ(pulse.fparams[1], 0.25F);

    const auto tap = DescriptorDefects::InputTriggerAt(context, 2U);
    EXPECT_EQ(tap.type, InputTriggerType::kTap);
    EXPECT_FLOAT_EQ(tap.fparams[0], 0.2F);

    const auto chord = DescriptorDefects::InputTriggerAt(context, 3U);
    EXPECT_EQ(chord.type, InputTriggerType::kChord);
    EXPECT_EQ(chord.behavior, InputTriggerBehavior::kBlocker);
    EXPECT_EQ(chord.linked_action_asset_key, move);

    const auto chain = DescriptorDefects::InputTriggerAt(context, 4U);
    EXPECT_EQ(chain.type, InputTriggerType::kActionChain);
    EXPECT_EQ(chain.linked_action_asset_key, move);
    EXPECT_FLOAT_EQ(chain.fparams[2], 0.75F);
    EXPECT_EQ(chain.uparams[0], 1U);

    const auto combo = DescriptorDefects::InputTriggerAt(context, 5U);
    EXPECT_EQ(combo.type, InputTriggerType::kCombo);
    ASSERT_EQ(combo.aux_count, 1U);
    const auto step
      = DescriptorDefects::InputTriggerAuxAt(context, combo.aux_start_index);
    EXPECT_EQ(step.action_asset_key, move);
    EXPECT_EQ(step.completion_states, 2U);
    EXPECT_EQ(step.time_to_complete_ns, 500'000'000U);
  }

  //! An action chain without its options cooks the defaults: no delay limit,
  //! and no prerequisite held.
  NOLINT_TEST_F(InputImportJobTest, CooksTheDefaultsOfAnActionChain)
  {
    const auto source = PlayerSource(json::parse(R"([
      { "type": "action_chain", "linked_action": "Move" }
    ])"));

    const auto report = Cook(source, CookedRoot());

    ASSERT_HAS_VALUE(report);
    ASSERT_TRUE(report->success);
    const auto chain
      = DescriptorDefects::InputTriggerAt(Gameplay(CookedRoot()), 0U);
    EXPECT_FLOAT_EQ(chain.fparams[2], 0.0F);
    EXPECT_EQ(chain.uparams[0], 0U);
  }

  //! A mapping names an action another source cooked into a context root.
  NOLINT_TEST_F(InputImportJobTest, ResolvesAnActionOfAContextRoot)
  {
    const auto shared_identity = std::string { "/Library/Input/Shared.input" };
    auto shared = InputSource { shared_identity };
    shared.Action("Fire", "bool");
    const auto library = TempDir() / "library";
    const auto shared_report = Cook(shared, library);
    ASSERT_HAS_VALUE(shared_report);
    ASSERT_TRUE(shared_report->success);
    const auto source = PlayerSource().Set(
      "/contexts/0/mappings/0/action", shared_identity + "/Fire.oiact");

    const auto unresolved = Cook(source, TempDir() / "alone");
    const auto report = Cook(source, CookedRoot(), { library });

    ASSERT_HAS_VALUE(unresolved);
    EXPECT_FALSE(unresolved->success);
    ASSERT_HAS_VALUE(report);
    ASSERT_TRUE(report->success);
    EXPECT_EQ(DescriptorDefects::InputMappingAt(Gameplay(CookedRoot()), 0U)
                .action_asset_key,
      ProductKey(shared_identity, "Fire.oiact"));
  }

  //! An action of the job's own mount that no index lists is refused as
  //! unresolved, and nothing is cooked.
  NOLINT_TEST_F(InputImportJobTest, RefusesAnActionItsMountLacks)
  {
    const auto source = PlayerSource().Set(
      "/contexts/0/mappings/0/action", "Shared.input/Missing.oiact");

    const auto report = Cook(source, CookedRoot());

    ASSERT_HAS_VALUE(report);
    EXPECT_FALSE(report->success);
    EXPECT_TRUE(HasDiagnosticCode(
      report->diagnostics, import_codes::kInputContextActionUnresolved));
    EXPECT_FALSE(oxygen::cooker::test::HasCookedFile(
      CookedRoot(), "Input/Player.input/Jump.oiact"));
  }

  //! An action outside the job's mount that no context root lists is refused
  //! as unmounted, and nothing is cooked.
  NOLINT_TEST_F(InputImportJobTest, RefusesAnActionTheContextRootLacks)
  {
    auto shared = InputSource { "/Library/Input/Shared.input" };
    shared.Action("Fire", "bool");
    const auto library = TempDir() / "library";
    const auto shared_report = Cook(shared, library);
    ASSERT_HAS_VALUE(shared_report);
    ASSERT_TRUE(shared_report->success);
    const auto source = PlayerSource().Set("/contexts/0/mappings/0/action",
      "/Library/Input/Shared.input/Missing.oiact");

    const auto report = Cook(source, CookedRoot(), { library });

    ASSERT_HAS_VALUE(report);
    EXPECT_FALSE(report->success);
    EXPECT_TRUE(HasDiagnosticCode(
      report->diagnostics, import_codes::kReferenceUnmounted));
    EXPECT_FALSE(oxygen::cooker::test::HasCookedFile(
      CookedRoot(), "Input/Player.input/Jump.oiact"));
  }

  //! A reference that names an asset of another type is refused.
  NOLINT_TEST_F(InputImportJobTest, RefusesAReferenceToAnotherAssetType)
  {
    auto library_root = LooseCookedRoot { "Library" };
    library_root.Material("Input/Shared.input/Fire.oiact");
    const auto library = TempDir() / "library";
    Materialize(library_root.Files(), library);
    const auto source = PlayerSource().Set("/contexts/0/mappings/0/action",
      "/Library/Input/Shared.input/Fire.oiact");

    const auto report = Cook(source, CookedRoot(), { library });

    ASSERT_HAS_VALUE(report);
    EXPECT_FALSE(report->success);
    EXPECT_TRUE(HasDiagnosticCode(
      report->diagnostics, import_codes::kInputContextActionTypeMismatch));
  }

} // namespace

} // namespace oxygen::content::import::test
