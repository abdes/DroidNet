# Loose cooked content in the editor

- **Purpose:** What the editor does so that the engine can run a project from
  its loose cooked files.
- **Status:** Partly built. A failed load names the asset, but not the sources
  that were searched.
- **Reviewed:** 2026-12-23

The format, the mounts and the precedence are in the engine's
[loose cooked content](../../../Oxygen.Engine/design/content/loose-cooked-content.md).

## 1) Mount points and namespace management

- Maintain a mount registry mapping `virtual_root -> physical_root` for
  authoring.
- Maintain a runtime mount list of cooked sources to register at PIE startup:
  - loose cooked roots (directories)
  - `.pak` containers when desired
- Normalize physical roots to avoid duplicates (absolute/canonical/normalized
  separators).
- Give each mount name one folder or pak. A name declared twice is refused
  (`mount.name_duplicate`).

## 2) Canonical virtual path rules

- Validate virtual paths with the rules of
  [virtual paths](../../../Oxygen.Engine/design/content/virtual-paths.md), which
  also state the case policy: identity is case-sensitive and case-only siblings
  are refused.

## 3) Cook pipeline must produce a valid loose cooked root

- Provide a Cook action that writes a deterministic cooked root containing:
  - `container.index.bin`
  - cooked descriptors at their virtual paths below the mount
  - cooked resource tables/data under `Resources/` and `Physics/Resources/`
- Ensure directory layout and naming are stable and mirror the virtual-path
  hierarchy for descriptors.
- Support incremental cook (regenerate only impacted outputs).
- Support atomic cook updates (stage then swap; avoid partial roots).
- Ensure internal container consistency:
  - descriptors reference valid rows in the corresponding resource tables
  - resource data offsets are valid for the referenced `*.data` files

## 4) Deterministic identity assignment and lookup

- Assign `AssetKey` deterministically from virtual identity (per the project’s
  canonical hashing scheme).
- Persist or regenerate mappings via `container.index.bin` so they are
  authoritative and reproducible.
- Provide lookup in both directions:
  - `VirtualPath -> AssetKey`
  - `AssetKey -> VirtualPath`

## 5) Build and validate `container.index.bin`

- Write a versioned index with required mappings and metadata:
  - `AssetKey -> descriptor relative path`
  - virtual-path mapping
  - resource file names and metadata
  - per-file size metadata and SHA-256 digests (none for resource data files)
- Enforce index correctness at cook time (fail early):
  - header flags consistent with included sections
  - no overlapping/invalid section ranges
  - no duplicate records
  - reject unknown/unsupported file-kind values
  - referenced paths are container-relative and canonical
- Provide an editor-facing validation command that:
  - verifies referenced files exist
  - verifies recorded sizes
  - verifies every indexed digest during full integrity validation, and each
    resource of a data file against its table row's SHA-256
  - reports actionable diagnostics

## 6) Runtime provisioning for PIE

- Register cooked sources with the runtime asset loader at PIE startup.
- Register sources in a deterministic order (to keep override behavior stable).
- Never keep a source id across mounts: every mount and every refresh takes a
  new one. `SourceKey` is the identity that lasts.
- Surface the registered source list in editor diagnostics (debug name, id,
  path).

## 7) Descriptor and resource I/O expectations

- Descriptors are readable as independent streams (one cooked descriptor per
  file).
- Resource tables are readable as independent streams (`*.table`).
- Resource data is readable as independent streams (`*.data`).
- Offsets encoded in descriptors must be meaningful relative to the `AnyReader`
  streams the runtime opens.

## 8) Content Browser integration

- Provide hierarchical browsing of cooked assets based on virtual paths.
- For loose cooked, browse using virtual-path mappings in `container.index.bin`
  (not filesystem scans).
- For `.pak`, browse using embedded browse/trace indexes (container-relative
  paths; no physical paths).

## 9) Override/overlap policy and collision diagnostics

- Implement deterministic last-mounted-wins resolution across sources.
- Two mounts of a project cannot override each other: each name has one mount,
  and a cooked mount holds only the root of its name
  (`mount.cooked_root_mismatch`, `mount.cooked_root_multiple`).

## 10) Dependencies on other mounts

- A cooked root records what its assets require of other mounts.
- Report what no mount below it provides (`mount.cooked_dependency_missing`).

## 11) Error handling and developer-facing diagnostics

- Present mount-time errors with:
  - cooked root path
  - index schema/version
  - which validation rule failed
- For asset load misses during PIE:
  - show missing `AssetKey` (and, when available, the originating virtual path)
  - list searched sources in the order tried
- Provide a “validate cooked root” action usable without launching PIE.

## 12) Minimal PIE flow enabled by these capabilities

- Persist scene references as virtual paths.
- Ensure referenced assets are cooked into a loose cooked root.
- Resolve `VirtualPath -> AssetKey` using the cooked index.
- Start PIE with deterministic source registration.
- Request runtime loads by `AssetKey` and let the runtime resolve bytes via the
  mounted content sources.

---

## Editor checklist (PIE with loose cooked)

- Mounts: virtual roots are registered; physical roots are canonicalized.
- Virtual paths: normalization and case policy are enforced everywhere.
- Cook outputs: `container.index.bin`, the descriptors, the resource tables and
  their data are present and complete.
- Index correctness: required sections present; header flags match; no
  duplicates.
- Path hygiene: recorded paths are canonical (container-relative, `/`
  separators, no dot segments).
- Integrity: recorded sizes match; every member other than a resource data file
  has a digest; full validation compares it with the file bytes and verifies
  each data-file resource against its table row.
- Dependencies: what a cooked root requires of other mounts is recorded, and
  reported when missing.
- Registration order: sources register deterministically.
- Resolution: virtual-path lookup uses cooked index.
- Diagnostics: mount failures and asset misses report searched sources (and
  virtual path when available).
