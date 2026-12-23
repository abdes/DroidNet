//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <fmt/format.h>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Cooker/Cooked/CookerStorage.h>
#include <Oxygen/Cooker/Import/ImportDiagnostics.h>
#include <Oxygen/Cooker/api_export.h>

namespace oxygen::content::import {

/*!
 A diagnostic of the source mount contract: its stable id, its severity and
 its message, defined once. The message is a format checked at compile time
 against `Args`, the facts each case supplies. The file and field a diagnostic
 is about are not part of the message: they are its `source_path` and
 `object_path`.
*/
template <typename... Args> struct MountCode final {
  std::string_view id;
  ImportSeverity severity = ImportSeverity::kError;
  fmt::format_string<Args...> message;
};

//! The diagnostic codes of the source mount contract.
//! The version a `.mounts.json` file states in `schema_version`.
inline constexpr uint32_t kMountsSchemaVersion = 2;

namespace mount_codes {
  inline constexpr auto kNameInvalid
    = MountCode<std::string_view, std::string_view> {
        .id = "mount.name_invalid",
        .severity = ImportSeverity::kError,
        .message = "mount name '{}' is invalid: {}",
      };
  inline constexpr auto kNameDuplicate
    = MountCode<std::string_view, std::string_view> {
        .id = "mount.name_duplicate",
        .severity = ImportSeverity::kError,
        .message
        = "mount name '{}' duplicates '{}': names are unique, ignoring case",
      };
  inline constexpr auto kNameConflict = MountCode<std::string_view,
    std::string_view, std::string_view, std::string_view> {
    .id = "mount.name_conflict",
    .severity = ImportSeverity::kError,
    .message = "mount '{}' names '{}' here but '{}' in {}: one batch maps a "
               "name to one folder",
  };
  inline constexpr auto kAbsoluteCommitted = MountCode<std::string_view> {
    .id = "path.absolute_committed",
    .severity = ImportSeverity::kError,
    .message = "absolute path '{}': only .mounts.json may hold absolute paths",
  };
  inline constexpr auto kFolderOverlap = MountCode<std::string_view,
    std::string_view, std::string_view, std::string_view, std::string_view> {
    .id = "mount.folder_overlap",
    .severity = ImportSeverity::kError,
    .message = "mount '{}' ('{}') overlaps mount '{}' ('{}', from {}): a file "
               "would have two mount paths",
  };
  inline constexpr auto kFolderInOutput
    = MountCode<std::string_view, std::string_view> {
        .id = "mount.folder_in_output",
        .severity = ImportSeverity::kError,
        .message = "mount '{}' folder '{}' lies in an output folder (a "
                   "dot-named folder below the project root)",
      };
  inline constexpr auto
    kFolderMissing = MountCode<std::string_view, std::string_view> {
      .id = "mount.folder_missing",
      .severity = ImportSeverity::kWarning,
      .message
      = "mount '{}' folder '{}' does not exist; a source needed from it fails",
    };
  inline constexpr auto kKindUnknown
    = MountCode<std::string_view, std::string_view> {
        .id = "mount.kind_unknown",
        .severity = ImportSeverity::kError,
        .message = "mount '{}' has kind '{}': a mount is Source or Cooked",
      };
  inline constexpr auto kPathKind
    = MountCode<std::string_view, std::string_view> {
        .id = "mount.path_kind",
        .severity = ImportSeverity::kError,
        .message = "Source mount '{}' names a file: '{}'",
      };
  inline constexpr auto kCookedFormatUnsupported
    = MountCode<std::string_view, std::string_view, std::string_view> {
        .id = "mount.cooked_format_unsupported",
        .severity = ImportSeverity::kWarning,
        .message = "Cooked mount '{}' ('{}') cannot be read: {}; it "
                   "contributes no assets",
      };
  inline constexpr auto kCookedRootMismatch
    = MountCode<std::string_view, std::string_view, std::string_view> {
        .id = "mount.cooked_root_mismatch",
        .severity = ImportSeverity::kWarning,
        .message = "Cooked mount '{}' ('{}') holds the root '{}': a cooked "
                   "source's one root is its mount name; it contributes no "
                   "assets",
      };
  inline constexpr auto kCookedRootMultiple
    = MountCode<std::string_view, std::string_view, std::string_view> {
        .id = "mount.cooked_root_multiple",
        .severity = ImportSeverity::kWarning,
        .message = "Cooked mount '{}' ('{}') holds the roots {}: a cooked "
                   "source has one root; it contributes no assets",
      };
  inline constexpr auto kCookedExternalScript
    = MountCode<std::string_view, std::string_view, std::string_view> {
        .id = "mount.cooked_external_script",
        .severity = ImportSeverity::kWarning,
        .message = "Cooked mount '{}' ('{}') holds the script '{}' with an "
                   "external source: only a Source mount supplies one; it "
                   "contributes no assets",
      };
  inline constexpr auto kCookedDependencyMissing = MountCode<std::string_view,
    std::string_view, std::string_view, std::string_view> {
    .id = "mount.cooked_dependency_missing",
    .severity = ImportSeverity::kWarning,
    .message = "Cooked mount '{}' ('{}') requires {} of mount '{}', which no "
               "mount below it provides",
  };
  inline constexpr auto kParentIgnored = MountCode<std::string_view> {
    .id = "mount.parent_ignored",
    .severity = ImportSeverity::kWarning,
    .message = "a parent mounts file cannot retarget mount '{}', which the "
               "project commits a path for; the committed path is used",
  };
  inline constexpr auto kUnbound = MountCode<std::string_view> {
    .id = "mount.unbound",
    .severity = ImportSeverity::kWarning,
    .message = "placeholder mount '{}' is unbound: no mounts file binds it; a "
               "source needed from it fails",
  };
  inline constexpr auto kFileVersion = MountCode<std::string_view> {
    .id = "mount.file_version",
    .severity = ImportSeverity::kError,
    .message
    = "unsupported mounts file schema version {}; the file binds nothing",
  };
  inline constexpr auto kFileInvalid = MountCode<std::string_view> {
    .id = "mount.file_invalid",
    .severity = ImportSeverity::kError,
    .message = "invalid mounts file: {}; the file binds nothing",
  };
  inline constexpr auto kSourceOutsideMount = MountCode<std::string_view> {
    .id = "import.source_outside_mount",
    .severity = ImportSeverity::kError,
    .message = "source '{}' lies in no source mount: a recorded source is "
               "its mount path",
  };
  inline constexpr auto kSourceMountUnbound
    = MountCode<std::string_view, std::string_view> {
        .id = "import.mount_unbound",
        .severity = ImportSeverity::kError,
        .message = "source '{}' needs mount '{}', which no mounts file binds "
                   "on this machine",
      };
  inline constexpr auto kSourceMountMisspelled
    = MountCode<std::string_view, std::string_view, std::string_view> {
        .id = "import.mount_misspelled",
        .severity = ImportSeverity::kError,
        .message = "source '{}' names mount '{}', which is spelled '{}': a "
                   "mount name is case-sensitive",
      };
  inline constexpr auto kSourceCrossesMount
    = MountCode<std::string_view, std::string_view> {
        .id = "import.source_crosses_mount",
        .severity = ImportSeverity::kError,
        .message = "source '{}' leads through a link to '{}', in another "
                   "mount: name the file by that mount path",
      };
  inline constexpr auto kDerivedFromNotDerived = MountCode<std::string_view> {
    .id = "import.derived_from_not_derived",
    .severity = ImportSeverity::kError,
    .message = "source '{}' is not in an output folder: only a derived file "
               "names the source it derives from",
  };
  inline constexpr auto kDerivedFromInvalid = MountCode<std::string_view> {
    .id = "import.derived_from_invalid",
    .severity = ImportSeverity::kError,
    .message = "derived_from '{}' is not a mount path in a source mount",
  };
} // namespace mount_codes

//! The file name of a mounts file, at the project root or above it.
inline constexpr std::string_view kMountsFileName = ".mounts.json";

//! The mount name reserved for the engine content build.
inline constexpr std::string_view kEngineMountName = "Engine";

//! What a mount's path names.
enum class MountKind : uint8_t {
  //! A folder of source files.
  kSource = 0,
  //! A cooked source: a loose cooked root (a folder holding
  //! `container.index.bin`) or a `.pak` file.
  kCooked,
};

//! Whether a mount has a folder for this run.
enum class MountState : uint8_t {
  //! Its folder (or pak file) exists.
  kBound = 0,
  //! A placeholder nothing binds.
  kUnbound,
  //! Its folder (or pak file) does not exist.
  kMissing,
  //! A `Cooked` mount whose cooked source breaks a mount rule (its
  //! `findings`): it contributes no assets.
  kInvalid,
};

//! Whose content a mount holds.
enum class MountRole : uint8_t {
  //! A `Source` mount whose canonical folder lies inside the project root.
  kOwn = 0,
  //! Any other mount; a `Cooked` mount always.
  kShared,
};

//! Which source gave a mount its folder.
enum class MountOrigin : uint8_t {
  kNone = 0,
  //! The mounts file named by `--mounts`.
  kMountsOption,
  //! A `.mounts.json`, the project's own or a parent one.
  kMountsFile,
  //! The committed declaration (manifest `mounts` or `--mount` options).
  kCommitted,
};

//! Whether the committed declaration names a mount.
enum class MountScope : uint8_t {
  //! Declared by the committed declaration, with a path or as a placeholder.
  kDeclared = 0,
  //! Added by a `.mounts.json` only: available on this machine alone.
  kLocal,
};

//! How the committed declaration states its paths.
enum class MountDeclarationForm : uint8_t {
  //! A committed file (an import manifest's `mounts`): relative paths only,
  //! against the project root.
  kCommittedFile = 0,
  //! `--mount <Name>=<dir>` options: absolute, or relative to the working
  //! directory.
  kCommandLine,
};

//! Whose mount table is resolved: only the engine content build may declare
//! the `Engine` mount.
enum class MountTableOwner : uint8_t {
  kProject = 0,
  kEngineContent,
};

[[nodiscard]] inline auto to_string(MountKind kind) -> std::string_view
{
  switch (kind) {
  case MountKind::kSource:
    return "Source";
  case MountKind::kCooked:
    return "Cooked";
  }
  return "Unknown";
}

//! The kind `text` names, `Source` or `Cooked`, or nothing for any other
//! text (`mount_codes::kKindUnknown`).
[[nodiscard]] inline auto ParseMountKind(const std::string_view text)
  -> std::optional<MountKind>
{
  for (const auto kind : { MountKind::kSource, MountKind::kCooked }) {
    if (text == to_string(kind)) {
      return kind;
    }
  }
  return std::nullopt;
}

[[nodiscard]] inline auto to_string(MountState state) -> std::string_view
{
  switch (state) {
  case MountState::kBound:
    return "Bound";
  case MountState::kUnbound:
    return "Unbound";
  case MountState::kMissing:
    return "Missing";
  case MountState::kInvalid:
    return "Invalid";
  }
  return "Unknown";
}

[[nodiscard]] inline auto to_string(MountRole role) -> std::string_view
{
  switch (role) {
  case MountRole::kOwn:
    return "Own";
  case MountRole::kShared:
    return "Shared";
  }
  return "Unknown";
}

[[nodiscard]] inline auto to_string(MountOrigin origin) -> std::string_view
{
  switch (origin) {
  case MountOrigin::kNone:
    return "none";
  case MountOrigin::kMountsOption:
    return "--mounts";
  case MountOrigin::kMountsFile:
    return ".mounts.json";
  case MountOrigin::kCommitted:
    return "committed";
  }
  return "Unknown";
}

[[nodiscard]] inline auto to_string(MountScope scope) -> std::string_view
{
  switch (scope) {
  case MountScope::kDeclared:
    return "declared";
  case MountScope::kLocal:
    return "local";
  }
  return "Unknown";
}

//! What a mount table reads from the file system: what paths name, their
//! canonical spelling, and the bytes of mounts files and cooked sources. It
//! cannot publish.
class IMountFileSystem : public virtual cooked::CookerStorageReader {
public:
  //! `path` resolved to its final spelling; a path that does not exist yet
  //! resolves through its deepest existing parent, and one with no existing
  //! parent keeps its text form.
  [[nodiscard]] virtual auto Canonical(const std::filesystem::path& path) const
    -> std::filesystem::path = 0;
};

//! The real file system.
OXGN_COOK_NDAPI auto RealMountFileSystem() -> const IMountFileSystem&;

//! One mount of the committed declaration.
struct MountDeclaration final {
  std::string name;
  MountKind kind = MountKind::kSource;
  //! The declared path; absent for a placeholder.
  std::optional<std::string> path;
};

//! The inputs of one mount table.
struct MountTableRequest final {
  //! The project root: the folder relative committed paths and the project's
  //! own `.mounts.json` belong to. Made absolute against `working_directory`.
  std::filesystem::path project_root;
  //! The committed declaration.
  std::vector<MountDeclaration> declarations;
  MountDeclarationForm form = MountDeclarationForm::kCommittedFile;
  //! The file or option that holds the declaration, named by diagnostics.
  std::string declared_in;
  //! The base of relative `--mount` paths and of a relative project root.
  std::filesystem::path working_directory;
  //! The mounts file named by `--mounts`, if any.
  std::optional<std::filesystem::path> mounts_option;
  MountTableOwner owner = MountTableOwner::kProject;
  //! The file system the table reads; the table keeps it for its lookups.
  observer_ptr<const IMountFileSystem> file_system
    = make_observer(&RealMountFileSystem());
};

//! One mount of a resolved table. Calculated values are local facts of one
//! run: they are logged, never stored.
struct Mount final {
  std::string name;
  MountKind kind = MountKind::kSource;
  MountScope scope = MountScope::kDeclared;
  //! The committed path text; absent for a placeholder or a local mount.
  std::optional<std::string> declared_path;
  //! The canonical folder (or pak file); empty when unbound.
  std::filesystem::path folder;
  MountOrigin origin = MountOrigin::kNone;
  //! The mounts file that gave the folder; empty for other origins.
  std::filesystem::path origin_file;
  MountState state = MountState::kUnbound;
  MountRole role = MountRole::kShared;
  //! The cooked source rules a `Cooked` mount breaks, which make it `Invalid`;
  //! each is also in the table's diagnostics.
  std::vector<ImportDiagnostic> findings;
};

//! A path a committed file holds, and the field that holds it.
struct CommittedPath final {
  std::string_view text;
  //! The RFC 6901 pointer to the field, such as `/jobs/0/source`, named by
  //! diagnostics.
  std::string_view json_pointer;
};

//! A source file located through a mount table.
struct MountedSource final {
  //! The canonical file.
  std::filesystem::path file;
  //! Its mount path, `/<Mount>/<path in mount>`: the source the loose cooked
  //! index records for what it produces.
  std::string mount_path;
};

//! A resolved mount table and every diagnostic its checks produced.
struct MountTable final {
  //! The canonical project root.
  std::filesystem::path project_root;
  //! The file or option that holds the committed declaration.
  std::string declared_in;
  std::vector<Mount> mounts;
  std::vector<ImportDiagnostic> diagnostics;
  //! The file system the table was resolved over and its lookups read.
  observer_ptr<const IMountFileSystem> file_system
    = make_observer(&RealMountFileSystem());

  //! True when no diagnostic is an error.
  OXGN_COOK_NDAPI auto IsValid() const -> bool;

  //! The mount with exactly this name, or null.
  OXGN_COOK_NDAPI auto Find(std::string_view name) const
    -> observer_ptr<const Mount>;

  /*!
   Locates a file through the `Source` mounts: its mount path takes the
   mount's name and the file's canonical spelling below the mount's folder, so
   two spellings of one file give one mount path.

   @param file The file: absolute, or relative to the project root.
   @param findings Receives `import.source_outside_mount` when no `Source`
     mount holds the file.
   @return The located source, or nothing.
  */
  OXGN_COOK_NDAPI auto MountPathOf(const std::filesystem::path& file,
    std::vector<ImportDiagnostic>& findings) const
    -> std::optional<MountedSource>;

  //! True when `file` lies in an output folder: a dot-named folder below the
  //! project root.
  OXGN_COOK_NDAPI auto IsInOutputFolder(const std::filesystem::path& file) const
    -> bool;

  /*!
   Locates a source a committed file names: a mount path (`/Content/...`), or
   a path relative to the project root that lies in a `Source` mount. A mount
   path names its mount exactly as declared, follows the virtual path rules
   (`content::VirtualPathRuleSet::kCooked`, which accepts source media) and
   names a file that lies in that mount, links resolved.

   @param source The path and the field that holds it.
   @param findings Receives `path.absolute_committed` for an absolute path,
     `import.reference_invalid`, naming the `vpath.*` code, for a mount path
     the rules refuse, `import.mount_misspelled` for a mount name spelled in
     another case, `import.source_crosses_mount` for a file a link puts in
     another mount, `import.mount_unbound` for a mount with no folder and
     `import.source_outside_mount` for a source in no `Source` mount.
   @return The located source, or nothing.
  */
  OXGN_COOK_NDAPI auto LocateSource(
    const CommittedPath& source, std::vector<ImportDiagnostic>& findings) const
    -> std::optional<MountedSource>;

  /*!
   Locates a file that a source file references, such as the image of a
   texture descriptor: a reference (`content::ResolveReference`) anchored at
   the referring file's mount path, relative within its mount and the mount
   path of a file in another mount. Source media and derived content are
   accepted.

   @param referrer The file that holds the reference: absolute, or relative to
     the project root. It lies in a `Source` mount.
   @param reference The text and the field that holds it.
   @param findings Receives `path.absolute_committed` for a machine's absolute
     path, `import.source_outside_mount` for a referrer in no `Source` mount,
     `import.reference_invalid`, naming the `vpath.*` code, for text the
     grammar refuses, and what `LocateSource` reports for the resolved path.
   @return The located file, or nothing.
  */
  OXGN_COOK_NDAPI auto LocateReference(const std::filesystem::path& referrer,
    const CommittedPath& reference,
    std::vector<ImportDiagnostic>& findings) const
    -> std::optional<MountedSource>;
};

/*!
 Builds the mount table of one run and checks it.

 Each name takes its folder from the first source that provides it: the
 `--mounts` file, the project's own `.mounts.json`, the committed declaration,
 then parent `.mounts.json` files nearest first. The walk over mounts files
 stops after a file with `"root": true`. A parent file only binds placeholders
 and adds local mounts; naming a mount with a committed path is ignored with
 `mount.parent_ignored`.

 Folders are made canonical before they are checked. Folders overlap
 whatever their kind: a `Source` folder and a `Cooked` folder, a loose cooked
 root, are compared like two `Source` folders. The output folder rule applies
 to `Source` mounts: cooked roots and paks live in output folders by design
 and are never read as sources.

 Every bound `Cooked` mount's summary is read (`cooked::ReadCookedSummary`): a
 cooked source that cannot be read, holds a mount other than the mount's name
 or more than one mount, or holds a script with an external source is
 `Invalid` with that finding, a warning. So is a pak with a requirement no
 mount below it provides; a loose root with one stays `Bound` with the finding.

 Every mount's folder and origin is logged.
*/
OXGN_COOK_NDAPI auto ResolveMountTable(const MountTableRequest& request)
  -> MountTable;

//! Checks the tables of one batch against each other, as if they were one
//! table.
/*!
 Reports a name two tables map to two folders with `mount.name_conflict`, and
 mounts of two names whose folders overlap with `mount.folder_overlap`, once
 for each two names. Each table was checked on its own when it was resolved.
*/
OXGN_COOK_NDAPI auto CheckMountConflicts(std::span<const MountTable> tables)
  -> std::vector<ImportDiagnostic>;

} // namespace oxygen::content::import
