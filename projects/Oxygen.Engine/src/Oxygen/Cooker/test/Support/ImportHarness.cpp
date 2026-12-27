//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>

#include <Oxygen/Composition/TypedObject.h>
#include <Oxygen/Cooker/Cooked/CookedContent.h>
#include <Oxygen/Cooker/Cooked/CookerStorage.h>
#include <Oxygen/Cooker/Import/AsyncImportService.h>
#include <Oxygen/Cooker/Import/ImportJobId.h>
#include <Oxygen/Cooker/Import/ImportReport.h>
#include <Oxygen/Cooker/Import/ImportRequest.h>
#include <Oxygen/Cooker/Import/Internal/ImportJob.h>
#include <Oxygen/Cooker/Import/Internal/ImportJobParams.h>
#include <Oxygen/Cooker/test/Support/ImportHarness.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/TempDirTest.h>

namespace oxygen::cooker::test {

namespace {

  //! A job that runs a function in the import loop, and writes nothing.
  class LoopCallJob final : public content::import::detail::ImportJob {
    OXYGEN_TYPED(LoopCallJob)
  public:
    LoopCallJob(content::import::detail::ImportJobParams params,
      std::function<void()> call)
      : ImportJob(std::move(params))
      , call_(std::move(call))
    {
    }

  protected:
    [[nodiscard]] auto ExecuteAsync()
      -> co::Co<content::import::ImportReport> override
    {
      call_();
      auto report = content::import::ImportReport {};
      report.cooked_root = Request().ResolveCookedRoot();
      report.success = true;
      co_return report;
    }

  private:
    std::function<void()> call_;
  };

} // namespace

struct PendingImport::State final {
  std::mutex mutex;
  std::condition_variable cv;
  bool done = false;
  content::import::ImportReport report {};
};

auto PendingImport::Wait(const std::chrono::seconds timeout) const
  -> std::optional<content::import::ImportReport>
{
  std::unique_lock lock(state_->mutex);
  if (!state_->cv.wait_for(
        lock, timeout, [this] -> bool { return state_->done; })) {
    ADD_FAILURE() << "Import did not complete within " << timeout.count()
                  << " seconds";
    return std::nullopt;
  }
  return state_->report;
}

auto SubmitPending(content::import::AsyncImportService& service,
  content::import::ImportRequest request) -> std::optional<PendingImport>
{
  return SubmitPending(service, std::move(request), nullptr);
}

auto SubmitPending(content::import::AsyncImportService& service,
  content::import::ImportRequest request,
  const content::import::ImportJobFactory& job_factory)
  -> std::optional<PendingImport>
{
  auto state = std::make_shared<PendingImport::State>();
  const auto submitted = service.SubmitImport(
    std::move(request),
    [state](const content::import::ImportJobId /*job_id*/,
      const content::import::ImportReport& completed) -> void {
      {
        const std::scoped_lock lock(state->mutex);
        state->report = completed;
        state->done = true;
      }
      state->cv.notify_all();
    },
    nullptr, job_factory);
  if (!submitted.has_value()) {
    ADD_FAILURE() << "Import submission was rejected";
    return std::nullopt;
  }
  return PendingImport(std::move(state));
}

auto RunInImportLoop(content::import::AsyncImportService& service,
  const std::filesystem::path& scratch_root, std::function<void()> call,
  const std::chrono::seconds timeout) -> bool
{
  auto request = content::import::ImportRequest {};
  request.source_path = scratch_root / "loop_call";
  request.cooked_root = scratch_root;
  const auto pending = SubmitPending(service, std::move(request),
    [call = std::move(call)](content::import::detail::ImportJobParams params)
      -> std::shared_ptr<content::import::detail::ImportJob> {
      return std::make_shared<LoopCallJob>(std::move(params), call);
    });
  if (!pending.has_value()) {
    return false;
  }
  const auto report = pending->Wait(timeout);
  return report.has_value() && report->success;
}

auto SubmitAndWait(content::import::AsyncImportService& service,
  content::import::ImportRequest request, const std::chrono::seconds timeout)
  -> std::optional<content::import::ImportReport>
{
  const auto pending = SubmitPending(service, std::move(request));
  if (!pending.has_value()) {
    return std::nullopt;
  }
  return pending->Wait(timeout);
}

auto ImportServiceTest::ServiceConfig() const
  -> content::import::AsyncImportService::Config
{
  return content::import::AsyncImportService::Config {
    .thread_pool_size = 2U,
  };
}

auto ImportServiceTest::Service() -> content::import::AsyncImportService&
{
  if (service_ == nullptr) {
    service_
      = std::make_unique<content::import::AsyncImportService>(ServiceConfig());
  }
  return *service_;
}

auto ImportServiceTest::CookedRoot() const -> std::filesystem::path
{
  return TempDir() / "cooked";
}

auto ImportServiceTest::Import(content::import::ImportRequest request)
  -> std::optional<content::import::ImportReport>
{
  return SubmitAndWait(Service(), std::move(request));
}

auto ImportServiceTest::LoadInspection(const std::filesystem::path& cooked_root)
  -> content::cooked::CookedContent
{
  return content::cooked::CookedContent::Open(
    content::cooked::RealCookerStorage(), cooked_root);
}

void ImportServiceTest::TearDown()
{
  if (service_ != nullptr) {
    service_->Stop();
  }
  oxygen::testing::TempDirTest::TearDown();
}

} // namespace oxygen::cooker::test
