//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Cooker/Cooked/CookerStorage.h>
#include <Oxygen/Cooker/Import/ImportDiagnostics.h>
#include <Oxygen/Cooker/Import/ImportReport.h>
#include <Oxygen/Cooker/Import/ImportRequest.h>
#include <Oxygen/Cooker/Import/Internal/ImportSessionToken.h>
#include <Oxygen/Cooker/Import/Internal/LooseCookedIndexRegistry.h>
#include <Oxygen/Cooker/Import/Internal/LooseCookedWriter.h>
#include <Oxygen/Cooker/Import/ModelImportState.h>
#include <Oxygen/Cooker/Import/SurfaceProvenance.h>
#include <Oxygen/Cooker/api_export.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/OxCo/Co.h>

namespace oxygen::co {
class Nursery;
class ThreadPool;
} // namespace oxygen::co

namespace oxygen::serio {
class IoDriver;
} // namespace oxygen::serio

namespace oxygen::content::import {

class IAsyncFileReader;
class ResourceTableRegistry;
class TextureEmitter;
class BufferEmitter;
class PhysicsResourceEmitter;
class AssetEmitter;
class ResourceDescriptorEmitter;

namespace detail {
  class ImportSourceSnapshot;
} // namespace detail

//! Per-import-job state including diagnostics and output tracking.
/*!
 The session provides a clean boundary between:
 - AsyncImporter (shared compute infrastructure)
 - Per-job output state (diagnostics, emitters)

 The session collects diagnostics during import and registers what it emits
 with the cooked root's index session (`LooseCookedIndexRegistry`). Its emitters
 start their cooked writes in the nursery the session is given (the job's
 producer nursery), so cancelling the job cancels the writes. Call `Finalize()`
 to wait for all I/O and write the index file.

 ### Key Features

 - **Thread-Safe Diagnostics**: `AddDiagnostic()` is safe to call from any
   thread (ThreadPool workers, I/O callbacks).
 - **Async Finalization**: `Finalize()` is a coroutine that waits for pending
   I/O and writes the container index file.

 ### Thread Safety

 - Diagnostics collection is thread-safe.
 - Emitter access and use is import-thread only.

 ### Usage Patterns

 ```cpp
 ImportSession session(request, file_reader, driver, writes, thread_pool, ...);

 // During import (from ThreadPool workers):
 session.AddDiagnostic({
   .severity = ImportSeverity::kWarning,
   .code = "fbx.missing_texture",
   .message = "Texture not found: diffuse.png",
 });

 // After processing completes:
 auto report = co_await session.Finalize();
 ```

 @see ImportRequest, ImportReport, LooseCookedWriter
*/
class ImportSession final {
public:
  //! Create a session for the given import request.
  /*!
   @param driver The driver of the import loop, which awaits cooked writes.
   @param writes The nursery the emitters start their writes in. It outlives
          the session's emitters; the session never closes it. A session that
          emits nothing may pass none.
  */
  OXGN_COOK_API ImportSession(const ImportRequest& request,
    observer_ptr<IAsyncFileReader> file_reader,
    observer_ptr<serio::IoDriver> driver, observer_ptr<co::Nursery> writes,
    observer_ptr<co::ThreadPool> thread_pool,
    observer_ptr<ResourceTableRegistry> table_registry,
    observer_ptr<LooseCookedIndexRegistry> index_registry,
    observer_ptr<IAsyncFileReader> cooked_reader = {});

  OXGN_COOK_API ~ImportSession();

  OXYGEN_MAKE_NON_COPYABLE(ImportSession)
  OXYGEN_MAKE_NON_MOVABLE(ImportSession)

  //=== Request Access
  //===-----------------------------------------------------//

  //! Get the original import request.
  OXGN_COOK_NDAPI auto Request() const noexcept -> const ImportRequest&;

  //! Get the cooked root path for this session.
  OXGN_COOK_NDAPI auto CookedRoot() const noexcept
    -> const std::filesystem::path&;

  //! Get the async file reader (non-owning).
  OXGN_COOK_NDAPI auto FileReader() const noexcept
    -> observer_ptr<IAsyncFileReader>;

  //! Read derived resources resolved through the cooked-root/mount contract.
  [[nodiscard]] auto CookedReader() const noexcept
    -> observer_ptr<IAsyncFileReader>
  {
    return cooked_reader_;
  }

  //! The driver cooked writes are awaited on (non-owning).
  OXGN_COOK_NDAPI auto Driver() const noexcept -> observer_ptr<serio::IoDriver>;

  //! The storage the session publishes cooked files to (non-owning).
  OXGN_COOK_NDAPI auto Storage() const noexcept
    -> observer_ptr<cooked::ImportStorage>;

  //! Holds the edit lock of the descriptor of `key` in the cooked root
  //! (`LooseCookedIndexRegistry::LockDescriptor`) until this session's
  //! records are registered in the cohort's shared writer, or the session
  //! retires without them. A lock the session holds is not taken again, and
  //! a session holds one at most, so no two sessions wait on each other.
  /*!
   A session that reads a descriptor to write it again takes the lock before
   the read, and reads with `FindCohortAsset`, so it sees every edit of the
   cohort and no edit is lost.
  */
  OXGN_COOK_NDAPI auto LockDescriptor(const data::AssetKey& key) -> co::Co<>;

  //! Whether the session holds the descriptor lock of `key`.
  [[nodiscard]] auto HoldsDescriptorLock(const data::AssetKey& key) const
    -> bool
  {
    return descriptor_locks_.contains(key);
  }

  //! The record of the asset `key` as this session's cohort would commit it
  //! now: the published index's, or the one a session of the cohort
  //! registered since (`LooseCookedIndexRegistry::FindCohortAsset`).
  OXGN_COOK_NDAPI auto FindCohortAsset(const data::AssetKey& key) const
    -> std::optional<LooseCookedAssetRecord>;

  //! The descriptor bytes of `asset`, a record of `FindCohortAsset`, read
  //! from the storage: they are published before the record is registered.
  /*!
   @throw data::CookedFormatError When the descriptor cannot be read, or its
     size is not the one the record lists.
  */
  OXGN_COOK_NDAPI auto ReadCohortDescriptor(
    const LooseCookedAssetRecord& asset) const -> std::vector<std::byte>;

  //! Get the thread pool for CPU-bound work (non-owning).
  OXGN_COOK_NDAPI auto ThreadPool() const noexcept
    -> observer_ptr<co::ThreadPool>;

  //! Get the shared resource-table registry (non-owning).
  OXGN_COOK_NDAPI auto TableRegistry() const noexcept
    -> observer_ptr<ResourceTableRegistry>;

  //=== Emitters
  //===-----------------------------------------------------------//

  //! Get the texture emitter (lazy, import-thread only).
  OXGN_COOK_NDAPI auto TextureEmitter() -> TextureEmitter&;

  //! Get the buffer emitter (lazy, import-thread only).
  OXGN_COOK_NDAPI auto BufferEmitter() -> BufferEmitter&;

  //! Get the physics resource emitter (lazy, import-thread only).
  OXGN_COOK_NDAPI auto PhysicsResourceEmitter() -> PhysicsResourceEmitter&;

  //! Get the asset emitter (lazy, import-thread only).
  OXGN_COOK_NDAPI auto AssetEmitter() -> AssetEmitter&;

  //! Get the resource-descriptor emitter (lazy, import-thread only).
  OXGN_COOK_NDAPI auto ResourceDescriptorEmitter()
    -> ResourceDescriptorEmitter&;

  //=== Telemetry
  //===----------------------------------------------------------//

  //! Accumulate time spent reading source bytes.
  OXGN_COOK_API auto AddIoDuration(std::chrono::microseconds duration) noexcept
    -> void;

  //! Accumulate time spent loading the primary source.
  OXGN_COOK_API auto AddSourceLoadDuration(
    std::chrono::microseconds duration) noexcept -> void;

  //! Accumulate time spent decoding source bytes.
  OXGN_COOK_API auto AddDecodeDuration(
    std::chrono::microseconds duration) noexcept -> void;

  //! Accumulate time spent loading non-source resources.
  OXGN_COOK_API auto AddLoadDuration(
    std::chrono::microseconds duration) noexcept -> void;

  //! Accumulate time spent executing pipeline work.
  OXGN_COOK_API auto AddCookDuration(
    std::chrono::microseconds duration) noexcept -> void;

  //! Get total IO duration accumulated for this session.
  OXGN_COOK_NDAPI auto IoDuration() const noexcept -> std::chrono::microseconds;

  //! Get total source load duration accumulated for this session.
  OXGN_COOK_NDAPI auto SourceLoadDuration() const noexcept
    -> std::chrono::microseconds;

  //! Get total decode duration accumulated for this session.
  OXGN_COOK_NDAPI auto DecodeDuration() const noexcept
    -> std::chrono::microseconds;

  //! Get total non-source load duration accumulated for this session.
  OXGN_COOK_NDAPI auto LoadDuration() const noexcept
    -> std::chrono::microseconds;

  //! Get total cook duration accumulated for this session.
  OXGN_COOK_NDAPI auto CookDuration() const noexcept
    -> std::chrono::microseconds;

  //! Accumulate time spent emitting cooked outputs.
  OXGN_COOK_API auto AddEmitDuration(
    std::chrono::microseconds duration) noexcept -> void;

  //! Get total emit duration accumulated for this session.
  OXGN_COOK_NDAPI auto EmitDuration() const noexcept
    -> std::chrono::microseconds;

  //! Accumulated finalization and drain time, including exceptional exits.
  OXGN_COOK_NDAPI auto FinalizeDuration() const noexcept
    -> std::chrono::microseconds;
  //=== Diagnostics
  //===--------------------------------------------------------//

  //! Add a diagnostic message (thread-safe).
  /*!
   May be called from any thread including ThreadPool workers and
   I/O completion callbacks.

   @param diagnostic The diagnostic to add.
  */
  OXGN_COOK_API auto AddDiagnostic(ImportDiagnostic diagnostic) -> void;

  //! Adds candidate identity metadata for an emitted geometry. Returned only
  //! with a successful final report; source publication remains caller-owned.
  OXGN_COOK_API auto AddSurfaceProvenance(SurfaceGeometryProvenance geometry)
    -> void;

  //! Sets the nodes the model scene emitted. Returned, like the surface
  //! provenance, only with a successful final report of a model import from
  //! its record.
  OXGN_COOK_API auto SetPublishedNodes(ModelNodePublication nodes) -> void;

  //! The complete source geometry set was processed successfully, even if
  //! empty.
  auto MarkSurfaceSourceProcessed() noexcept -> void
  {
    surface_source_processed_ = true;
  }

  //! Get all diagnostics collected so far.
  /*!
   @note This takes a lock and copies the diagnostics vector.
         Prefer calling this only during finalization.

   @return Copy of the diagnostics vector.
  */
  OXGN_COOK_NDAPI auto Diagnostics() const -> std::vector<ImportDiagnostic>;

  //! Check if any error-level diagnostics have been added.
  OXGN_COOK_NDAPI auto HasErrors() const noexcept -> bool;

  //=== Finalization
  //===-------------------------------------------------------//

  //! Wait for all pending I/O and write the container index file.
  /*!
   This method:
    1. Finalizes any lazily-created emitters (if created)
    2. Waits for the emitters' pending async writes to complete
    3. Registers externally-written outputs with `LooseCookedWriter`
    4. Calls `LooseCookedWriter::Finish()` to write `container.index.bin` (last)
    5. Builds and returns an `ImportReport`

   @return Import report with success flag, diagnostics, and asset counts.
  */
  OXGN_COOK_NDAPI auto Finalize() -> co::Co<ImportReport>;

  //! Have `Finalize` verify these observed sources before it commits.
  /*!
   A source that changed fails the import with `import.source_changed` and
   nothing of it is published. A null snapshot verifies nothing.
  */
  OXGN_COOK_API auto VerifySourcesBeforeCommit(
    std::shared_ptr<detail::ImportSourceSnapshot> snapshot) noexcept -> void;
  //! Called after producers join: retires the registry participations. The
  //! writes ended with the producers' nursery.
  OXGN_COOK_NDAPI auto DrainAndRetire() -> co::Co<>;

private:
  [[nodiscard]] auto Producer() const -> LooseCookedProducer;

  //! Releases the descriptor locks the session holds, once its records are
  //! registered or it retires without them, and before any cohort wait.
  auto ReleaseDescriptorLocks() noexcept -> void;

  ImportRequest request_;
  observer_ptr<IAsyncFileReader> file_reader_;
  observer_ptr<IAsyncFileReader> cooked_reader_;
  observer_ptr<serio::IoDriver> driver_;
  observer_ptr<co::Nursery> writes_;
  observer_ptr<co::ThreadPool> thread_pool_;
  observer_ptr<ResourceTableRegistry> table_registry_;
  observer_ptr<LooseCookedIndexRegistry> index_registry_;
  //! The file system of the index registry, which the service shares.
  observer_ptr<cooked::ImportStorage> storage_;
  std::filesystem::path cooked_root_;

  std::optional<std::unique_ptr<import::TextureEmitter>> texture_emitter_;
  std::optional<std::unique_ptr<import::BufferEmitter>> buffer_emitter_;
  std::optional<std::unique_ptr<import::PhysicsResourceEmitter>>
    physics_resource_emitter_;
  std::optional<std::unique_ptr<import::AssetEmitter>> asset_emitter_;
  std::optional<std::unique_ptr<import::ResourceDescriptorEmitter>>
    resource_descriptor_emitter_;

  mutable std::mutex diagnostics_mutex_;
  std::mutex surface_provenance_mutex_;
  std::vector<SurfaceGeometryProvenance> surface_provenance_;
  ModelNodePublication published_nodes_;
  bool surface_source_processed_ = false;
  std::optional<ImportSessionToken> table_participation_;
  std::optional<ImportSessionToken> index_participation_;
  //! The descriptor locks the session holds (`LockDescriptor`).
  std::unordered_map<data::AssetKey,
    LooseCookedIndexRegistry::DescriptorEditGuard>
    descriptor_locks_;
  std::shared_ptr<detail::ImportSourceSnapshot> source_snapshot_;
  std::vector<ImportDiagnostic> diagnostics_;
  std::unordered_set<std::string> diagnostic_keys_;
  bool has_errors_ = false;
  std::chrono::microseconds io_duration_ { 0 };
  std::chrono::microseconds source_load_duration_ { 0 };
  std::chrono::microseconds decode_duration_ { 0 };
  std::chrono::microseconds load_duration_ { 0 };
  std::chrono::microseconds cook_duration_ { 0 };
  std::chrono::microseconds emit_duration_ { 0 };
  std::chrono::microseconds finalize_duration_ { 0 };
};

} // namespace oxygen::content::import
