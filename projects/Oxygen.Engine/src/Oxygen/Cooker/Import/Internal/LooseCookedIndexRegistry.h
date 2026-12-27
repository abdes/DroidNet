//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <exception>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Cooker/Cooked/CookerStorage.h>
#include <Oxygen/Cooker/Import/Internal/ImportSessionToken.h>
#include <Oxygen/Cooker/Import/Internal/LooseCookedWriter.h>
#include <Oxygen/Cooker/api_export.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/SourceKey.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Event.h>
#include <Oxygen/OxCo/Semaphore.h>

namespace oxygen::content::import {

//! Registry that aggregates loose cooked index updates per cooked root.
/*!
 Keeps a shared `LooseCookedWriter` per cooked root so that multiple
 concurrent import sessions can register assets and files without clobbering
 `container.index.bin`. The index is written only when the last session
 finishes.

 @see LooseCookedWriter
*/
//! A participant of the cohort was interrupted, so the cohort published
//! nothing.
class LooseCookedPublicationAborted final : public std::runtime_error {
public:
  using std::runtime_error::runtime_error;
};

class LooseCookedIndexRegistry final {
public:
  class DescriptorEditGuard;
  struct Publication {
    data::SourceKey source_key {};
    std::optional<LooseCookedWriteResult> write_result;
  };

  //! Keeps the writers of cooked roots held by `storage`.
  OXGN_COOK_API explicit LooseCookedIndexRegistry(
    observer_ptr<cooked::ImportStorage> storage);

  ~LooseCookedIndexRegistry() = default;

  //! The file system every writer of this registry goes through.
  OXGN_COOK_NDAPI auto Storage() const noexcept
    -> observer_ptr<cooked::ImportStorage>;

  OXYGEN_MAKE_NON_COPYABLE(LooseCookedIndexRegistry)
  OXYGEN_MAKE_NON_MOVABLE(LooseCookedIndexRegistry)

  //! Serialize read/modify/write of the descriptor of `key` across import
  //! sessions.
  /*!
   A session that edits a descriptor holds the guard until its records are
   registered in the shared writer, and releases it before `EndSession`: the
   next editor then reads the edit with `FindCohortAsset`, and no cohort
   waits on a guard.
  */
  OXGN_COOK_NDAPI auto LockDescriptor(std::filesystem::path cooked_root,
    data::AssetKey key) -> co::Co<DescriptorEditGuard>;

  //! The record of the asset `key` as the open cohort of `cooked_root` would
  //! commit it now (`LooseCookedWriter::FindAsset`): it includes what the
  //! cohort's sessions registered and the index on disk does not list yet.
  /*!
   Asked by a participant of the cohort, so the cohort is open.
  */
  OXGN_COOK_NDAPI auto FindCohortAsset(const std::filesystem::path& cooked_root,
    const data::AssetKey& key) -> std::optional<LooseCookedAssetRecord>;

  //! Register a new session for the cooked root.
  OXGN_COOK_NDAPI auto BeginSession(const std::filesystem::path& cooked_root,
    const std::optional<data::SourceKey>& source_key) -> ImportSessionToken;

  //! Register a file record in the shared index writer.
  /*! @see LooseCookedWriter::RegisterExternalFile */
  OXGN_COOK_API auto RegisterExternalFile(
    const std::filesystem::path& cooked_root, data::loose_cooked::FileKind kind,
    std::string_view relpath, const LooseCookedFileDigest& produced) -> void;

  //! Register a resource data file record in the shared index writer.
  /*! @see LooseCookedWriter::RegisterExternalDataFile */
  OXGN_COOK_API auto RegisterExternalDataFile(
    const std::filesystem::path& cooked_root, data::loose_cooked::FileKind kind,
    std::string_view relpath) -> void;

  //! Register a texture descriptor record under its virtual path.
  /*! @see LooseCookedWriter::RegisterExternalTextureDescriptor */
  OXGN_COOK_API auto RegisterExternalTextureDescriptor(
    const std::filesystem::path& cooked_root, std::string_view relpath,
    std::string_view virtual_path, const LooseCookedProducer& producer,
    const LooseCookedFileDigest& produced) -> void;

  //! Register an auxiliary file record its producer produces.
  /*! @see LooseCookedWriter::RegisterExternalAuxiliaryFile */
  OXGN_COOK_API auto RegisterExternalAuxiliaryFile(
    const std::filesystem::path& cooked_root, std::string_view relpath,
    std::string_view virtual_path, const LooseCookedProducer& producer,
    const LooseCookedFileDigest& produced) -> void;

  //! Retire the outputs a complete re-cook no longer writes.
  /*! @see LooseCookedWriter::RetireUnwrittenOutputs */
  OXGN_COOK_API auto RetireUnwrittenOutputs(
    const std::filesystem::path& cooked_root, const LooseCookedRecook& recook)
    -> void;

  //! Registers an asset descriptor a producer wrote, validated and hashed, in
  //! the shared index writer
  //! (`LooseCookedWriter::RegisterProducedAssetDescriptor`).
  OXGN_COOK_API auto RegisterProducedAssetDescriptor(
    const std::filesystem::path& cooked_root, const data::AssetKey& key,
    data::AssetType asset_type, std::string_view virtual_path,
    std::string_view descriptor_relpath, const LooseCookedFileDigest& produced,
    const data::AssetReferences& references,
    const LooseCookedProducer& producer,
    std::span<const data::loose_cooked::IndexedRequirement> requirements = {})
    -> void;

  //! Retire participation and await the cohort's index publication.
  /*! All participants receive the published identity. Only the writing session
      receives the full write result. Publication failure reaches every waiter.
   */
  /*! @throw LooseCookedPublicationAborted When a participant aborted. */
  OXGN_COOK_API auto EndSession(ImportSessionToken& participation)
    -> co::Co<Publication>;

  //! Retire participation of a session that contributes nothing.
  /*!
   Commits nothing of its own, leaves the other participants' commit as it is,
   and does not wait for it. A cohort no session ends leaves the published index
   untouched.
  */
  OXGN_COOK_API auto LeaveSession(ImportSessionToken& participation) -> void;

  //! Abandon the cohort: a session whose work was interrupted may leave rows
  //! with no bytes behind, so no participant publishes.
  OXGN_COOK_API auto AbortSession(ImportSessionToken& participation) -> void;

private:
  struct Completion {
    co::Event ready;
    data::SourceKey source_key {};
    std::exception_ptr failure;
    bool aborted = false;
  };

  struct Entry {
    std::mutex mutex;
    std::unique_ptr<LooseCookedWriter> writer;
    uint32_t active_sessions = 0;
    bool aborted = false;
    //! Whether a participant of the cohort asked for its commit.
    bool commit_requested = false;
    std::optional<data::SourceKey> source_key;
    std::shared_ptr<Completion> completion;
    std::unordered_map<data::AssetKey, std::shared_ptr<co::Semaphore>>
      descriptor_locks;
  };

  //! Close a cohort its last participant has retired, under its entry's lock.
  [[nodiscard]] static auto CloseCohort(Entry& state)
    -> std::optional<LooseCookedWriteResult>;

  [[nodiscard]] auto NormalizeKey(
    const std::filesystem::path& cooked_root) const -> std::string;

  auto GetEntry(const std::filesystem::path& cooked_root)
    -> std::shared_ptr<Entry>;

  observer_ptr<cooked::ImportStorage> storage_;
  std::mutex mutex_;
  std::unordered_map<std::string, std::shared_ptr<Entry>> entries_;
};

class [[nodiscard]] LooseCookedIndexRegistry::DescriptorEditGuard final {
public:
  ~DescriptorEditGuard() = default;
  OXYGEN_MAKE_NON_COPYABLE(DescriptorEditGuard)
  DescriptorEditGuard(DescriptorEditGuard&&) noexcept = default;
  auto operator=(DescriptorEditGuard&&) -> DescriptorEditGuard& = delete;

private:
  friend class LooseCookedIndexRegistry;
  DescriptorEditGuard(std::shared_ptr<co::Semaphore> owner,
    co::Semaphore::LockGuard lock) noexcept
    : owner_(std::move(owner))
    , lock_(std::move(lock))
  {
  }

  std::shared_ptr<co::Semaphore> owner_;
  co::Semaphore::LockGuard lock_;
};

} // namespace oxygen::content::import
