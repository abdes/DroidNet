//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Import/Internal/LooseCookedIndexRegistry.cpp (descriptor locks, the
// records of a cohort), Import/Internal/ImportSession.cpp,
// Import/Internal/SidecarSceneResolver.cpp,
// Import/Internal/Pipelines/ScriptingSidecarImportPipeline.cpp,
// Import/Internal/SceneScripts.cpp

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ScriptImportTestSupport.h"
#include <nlohmann/json.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Cooker/Cooked/CookerStorage.h>
#include <Oxygen/Cooker/Import/ImportReport.h>
#include <Oxygen/Cooker/Import/ImportRequest.h>
#include <Oxygen/Cooker/test/Support/HoldingStorage.h>
#include <Oxygen/Cooker/test/Support/ImportHarness.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Core/Types/DescriptorExtensions.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/PakFormat.h>
#include <Oxygen/Data/SceneAsset.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::content::import::test {

namespace {

  namespace script = data::pak::scripting;
  using oxygen::cooker::test::PendingImport;
  using oxygen::cooker::test::RunInImportLoop;
  using oxygen::cooker::test::SubmitPending;

  constexpr auto kRoot
    = std::string_view { "00000000-0000-4000-8000-000000000001" };
  constexpr auto kDoor
    = std::string_view { "00000000-0000-4000-8000-000000000002" };
  constexpr auto kLamp
    = std::string_view { "00000000-0000-4000-8000-000000000003" };
  constexpr auto kWindow
    = std::string_view { "00000000-0000-4000-8000-000000000004" };
  constexpr auto kWaitTimeout = std::chrono::seconds { 60 };

  //! Whether `path` is the file of a scene descriptor.
  auto IsSceneDescriptor(const std::filesystem::path& path) -> bool
  {
    return path.extension() == data::kSceneDescriptorExtension;
  }

  //! The scene `Hall` of a cooked root, edited by imports that run at once.
  /*!
   An import of the script `holder` keeps the cohort of the root open: its
   descriptor is held in flight until each edit has started to publish its
   scene. The edits are so sessions of one cohort, and none of them finds
   another's edit in the index on disk, which the cohort writes when it ends.
  */
  class SceneEditCohortTest : public ScriptingImportTestBase {
  protected:
    void SetUp() override
    {
      config_.cooked_storage = make_observer(&storage_);
      config_.max_in_flight_jobs = 4U;
      ScriptingImportTestBase::SetUp();
      root_ = temp_.Path() / "cohort";
    }

    void TearDown() override
    {
      // A held publication ends only once released, in the loop of the
      // imports: a failed edit must not leave the holder in flight.
      EXPECT_TRUE(RunInImportLoop(Service(), temp_.Path() / "release",
        [this] -> void { storage_.Release(); }));
      ScriptingImportTestBase::TearDown();
    }

    //! Cooks the embedded script `name`.
    auto CookScript(const std::string_view name) -> bool
    {
      const auto source = root_ / "input" / (std::string(name) + ".luau");
      WriteText(source, SpeedScriptSource(name));
      return Submit(MakeScriptRequest({
                      .source_path = source,
                      .cooked_root = root_,
                    }))
        .success;
    }

    //! The import of `Hall` with `nodes`.
    [[nodiscard]] auto HallRequest(
      const std::vector<SceneNodeSpec>& nodes) const -> ImportRequest
    {
      return MakeAuthoredSceneRequest(root_, "Hall", nodes);
    }

    //! The sidecar of `Hall`, in the file `file_stem`, that runs the script
    //! `script` on the node `node`.
    [[nodiscard]] auto HallSidecar(const std::string_view file_stem,
      const uint32_t node, const std::string_view script) const -> ImportRequest
    {
      return WriteSidecarRequest({
        .cooked_root = root_,
        .scene = "Hall",
        .bindings = nlohmann::json::array({
          {
            { "node_index", node },
            { "slot_id", kMainSlotId },
            {
              "script_virtual_path",
              SpellReference(CanonicalSceneVirtualPath("Hall"),
                CanonicalScriptVirtualPath(script)),
            },
          },
        }),
        .file_stem = file_stem,
      });
    }

    //! Cooks the scripts `door` and `lamp`, and `Hall` with a root, the door
    //! and the lamp.
    auto CookHall() -> void
    {
      ASSERT_TRUE(CookScript("door"));
      ASSERT_TRUE(CookScript("lamp"));
      ASSERT_TRUE(Submit(HallRequest({
                           { .id = kRoot, .name = "Root" },
                           { .id = kDoor, .name = "Door" },
                           { .id = kLamp, .name = "Lamp" },
                         }))
          .success);
    }

    //! Runs `edits` at once, in one cohort of the root, and returns their
    //! reports, in order.
    auto EditInOneCohort(std::vector<ImportRequest> edits)
      -> std::vector<ImportReport>
    {
      const auto holder = root_ / "input" / "holder.luau";
      WriteText(holder, "return 1\n");
      storage_.ReleaseAfter(IsSceneDescriptor, edits.size());
      const auto held = SubmitPending(Service(),
        MakeScriptRequest({
          .source_path = holder,
          .cooked_root = root_,
        }));
      auto reports = std::vector<ImportReport> {};
      if (!held.has_value() || !storage_.WaitUntilHeld(kWaitTimeout)) {
        ADD_FAILURE() << "The descriptor of the holder was not held";
        return reports;
      }
      auto pending = std::vector<PendingImport> {};
      for (auto& edit : edits) {
        if (auto submitted = SubmitPending(Service(), std::move(edit));
          submitted.has_value()) {
          pending.push_back(std::move(*submitted));
        }
      }
      for (const auto& edit : pending) {
        reports.push_back(edit.Wait(kWaitTimeout).value_or(ImportReport {}));
      }
      const auto holder_report = held->Wait(kWaitTimeout);
      EXPECT_TRUE(holder_report.has_value() && holder_report->success);
      return reports;
    }

    //! The cooked scene `Hall`.
    [[nodiscard]] auto LoadHall() const -> data::SceneAsset
    {
      return { HallKey(), ReadCurrentDescriptor(root_, HallKey()) };
    }

    //! The nodes of `Hall` that run scripts.
    [[nodiscard]] auto ScriptedNodes() const -> std::set<uint32_t>
    {
      auto nodes = std::set<uint32_t> {};
      for (const auto& component :
        LoadHall().GetComponents<script::ScriptingComponentRecord>()) {
        nodes.insert(component.node_index);
      }
      return nodes;
    }

    //! Whether the index of the root lists `Hall` referencing the script
    //! `name`.
    [[nodiscard]] auto HallReferences(const std::string_view name) const -> bool
    {
      const auto content = LoadInspection(root_);
      const auto* const hall = content.FindAsset(HallKey());
      if (hall == nullptr) {
        ADD_FAILURE() << "The index of the root does not list Hall";
        return false;
      }
      const auto script
        = data::AssetKey::FromVirtualPath(CanonicalScriptVirtualPath(name));
      return std::ranges::any_of(hall->references.Keys(),
        [&](const data::KeyReference& reference) -> bool {
          return reference.key == script;
        });
    }

    [[nodiscard]] static auto HallKey() -> data::AssetKey
    {
      return data::AssetKey::FromVirtualPath(CanonicalSceneVirtualPath("Hall"));
    }

    ScopedTempDir temp_;
    std::filesystem::path root_;
    oxygen::cooker::testing::HoldingStorage storage_ {
      cooked::RealCookerStorage(),
      [](const std::filesystem::path& path) -> bool {
        return path.filename().string().starts_with("holder.");
      },
    };
  };

  //! Two sidecars of one scene in one cohort both keep their scripts: the
  //! second reads the scene the first wrote, not the one on disk.
  NOLINT_TEST_F(SceneEditCohortTest, SidecarsOfOneSceneKeepBothEdits)
  {
    CookHall();

    const auto reports = EditInOneCohort({
      HallSidecar("HallDoor", 1U, "door"),
      HallSidecar("HallLamp", 2U, "lamp"),
    });

    ASSERT_EQ(reports.size(), 2U);
    EXPECT_TRUE(reports.at(0).success);
    EXPECT_TRUE(reports.at(1).success);
    EXPECT_EQ(ScriptedNodes(), (std::set<uint32_t> { 1U, 2U }));
    EXPECT_TRUE(HallReferences("door"));
    EXPECT_TRUE(HallReferences("lamp"));
  }

  //! A re-cook of a scene and a sidecar of it in one cohort keep both edits,
  //! whichever writes the scene first: the re-cooked node and the sidecar's
  //! script, with the scripts the scene had.
  NOLINT_TEST_F(SceneEditCohortTest, RecookAndSidecarKeepBothEdits)
  {
    CookHall();
    ASSERT_TRUE(Submit(HallSidecar("HallDoor", 1U, "door")).success);

    const auto reports = EditInOneCohort({
      HallRequest({
        { .id = kRoot, .name = "Root" },
        { .id = kDoor, .name = "Door" },
        { .id = kLamp, .name = "Lamp" },
        { .id = kWindow, .name = "Window" },
      }),
      HallSidecar("HallLamp", 2U, "lamp"),
    });

    ASSERT_EQ(reports.size(), 2U);
    EXPECT_TRUE(reports.at(0).success);
    EXPECT_TRUE(reports.at(1).success);
    EXPECT_EQ(LoadHall().GetNodes().size(), 4U);
    EXPECT_EQ(ScriptedNodes(), (std::set<uint32_t> { 1U, 2U }));
    EXPECT_TRUE(HallReferences("door"));
    EXPECT_TRUE(HallReferences("lamp"));
  }

} // namespace

} // namespace oxygen::content::import::test
