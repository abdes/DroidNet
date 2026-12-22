//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include <Oxygen/Cooker/test/Support/JsonSchema.h>
#include <Oxygen/Cooker/testing/CookedBytes.h>
#include <Oxygen/Cooker/testing/Materialize.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/TempDirTest.h>

namespace oxygen::content::inspection::testing {

//! A report file and the Inspector schema it must follow.
struct ReportFile final {
  std::string_view name;
  std::string_view schema;
};

//! Runs a report command, which reads a cooked root from disk and writes its
//! report there.
/*!
 A test describes a root in memory, damages its files there, and only then
 writes it; each root gets a folder of its own, beside the reports.
*/
class InspectorReportTest : public oxygen::testing::TempDirTest {
protected:
  //! Writes the root `files`, and returns its folder.
  auto WriteRoot(const cooker::testing::LooseCookedFiles& files)
    -> std::filesystem::path
  {
    auto root = TempDir() / ("root" + std::to_string(root_count_++));
    cooker::testing::Materialize(files, root);
    return root;
  }

  //! Where the report `name` goes, outside every root.
  [[nodiscard]] auto ReportPath(const std::string_view name) const
    -> std::filesystem::path
  {
    return TempDir() / name;
  }

  //! The report `file`, checked against its schema.
  [[nodiscard]] auto ReadJson(const ReportFile& file) const -> nlohmann::json
  {
    auto input = std::ifstream(ReportPath(file.name));
    auto report = nlohmann::json::parse(input);
    EXPECT_THAT(cooker::test::ValidateJson(
                  cooker::test::LoadSchema(
                    "Tools/Inspector/Schemas/" + std::string(file.schema)),
                  report),
      ::testing::IsEmpty());
    return report;
  }

private:
  std::size_t root_count_ = 0U;
};

} // namespace oxygen::content::inspection::testing
