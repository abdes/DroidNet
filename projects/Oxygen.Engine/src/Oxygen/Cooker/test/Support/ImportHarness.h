//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

#include <Oxygen/Cooker/Cooked/CookedContent.h>
#include <Oxygen/Cooker/Import/AsyncImportService.h>
#include <Oxygen/Cooker/Import/ImportReport.h>
#include <Oxygen/Cooker/Import/ImportRequest.h>
#include <Oxygen/Testing/TempDirTest.h>

namespace oxygen::cooker::test {

//! An import submitted and not awaited yet (`SubmitPending`), so several
//! imports run at once.
/*!
 State shared with the completion callback lives in a shared_ptr, so a late
 callback after a timeout never touches a dead stack frame.
*/
class PendingImport final {
public:
  struct State;

  explicit PendingImport(std::shared_ptr<State> state)
    : state_(std::move(state))
  {
  }

  //! Waits at most `timeout` for the report. Returns nullopt and records a
  //! non-fatal failure if the timeout expires.
  [[nodiscard]] auto Wait(
    std::chrono::seconds timeout = std::chrono::seconds { 120 }) const
    -> std::optional<content::import::ImportReport>;

private:
  std::shared_ptr<State> state_;
};

//! Submits without waiting. Returns nullopt and records a non-fatal failure
//! if submission is rejected.
[[nodiscard]] auto SubmitPending(content::import::AsyncImportService& service,
  content::import::ImportRequest request) -> std::optional<PendingImport>;

//! Submits without waiting, the job made by `job_factory`.
[[nodiscard]] auto SubmitPending(content::import::AsyncImportService& service,
  content::import::ImportRequest request,
  const content::import::ImportJobFactory& job_factory)
  -> std::optional<PendingImport>;

//! Runs `call` in the import loop of `service`, and waits at most `timeout`
//! for it: a test on another thread reaches the loop's objects with it, such
//! as a `HoldingStorage` to release. Returns whether `call` ran.
/*!
 The job that runs it writes nothing; `scratch_root` is its cooked root, which
 no other import of the test may use, since a job waits for the cohort of its
 root to finish writing.
*/
[[nodiscard]] auto RunInImportLoop(content::import::AsyncImportService& service,
  const std::filesystem::path& scratch_root, std::function<void()> call,
  std::chrono::seconds timeout = std::chrono::seconds { 120 }) -> bool;

//! Submits and waits at most `timeout`. Returns nullopt and records a
//! non-fatal failure if submission is rejected or the timeout expires.
//! State shared with the completion callback lives in a shared_ptr, so a late
//! callback after a timeout never touches a dead stack frame.
[[nodiscard]] auto SubmitAndWait(content::import::AsyncImportService& service,
  content::import::ImportRequest request,
  std::chrono::seconds timeout = std::chrono::seconds { 120 })
  -> std::optional<content::import::ImportReport>;

//! TempDir-backed fixture owning a lazily created AsyncImportService.
class ImportServiceTest : public oxygen::testing::TempDirTest {
protected:
  //! Override to change worker counts etc. Default: the values most job tests
  //! use today.
  [[nodiscard]] virtual auto ServiceConfig() const
    -> content::import::AsyncImportService::Config;
  //! The fixture service, created on first use and stopped on teardown.
  [[nodiscard]] auto Service() -> content::import::AsyncImportService&;
  //! TempDir() / "cooked".
  [[nodiscard]] auto CookedRoot() const -> std::filesystem::path;
  //! SubmitAndWait(Service(), ...).
  [[nodiscard]] auto Import(content::import::ImportRequest request)
    -> std::optional<content::import::ImportReport>;
  //! Opens the loose cooked root at `cooked_root`.
  [[nodiscard]] static auto LoadInspection(
    const std::filesystem::path& cooked_root) -> content::cooked::CookedContent;

  void TearDown() override;

private:
  std::unique_ptr<content::import::AsyncImportService> service_;
};

} // namespace oxygen::cooker::test
