# PakTool Technical Design

Start with [purpose](#1-purpose); the implemented reference-table packaging is
in [M08.F1 reference-table packaging](#reference-table-packaging-m08f1).

This document defines the release-target design for
`src/Oxygen/Cooker/Tools/PakTool`, the native Oxygen CLI for building `.pak`
archives from cooked content and for emitting the metadata required to manage
those archives across build, patch, and publishing workflows.

The design is intentionally anchored to the existing native pak pipeline in
`Oxygen/Cooker/Pak`. `PakTool` is a productization layer over that pipeline. It
must complete the current native contracts, expose them safely through a CLI,
and emit durable metadata artifacts that fit the rest of the Oxygen content
toolset.

## 1. Purpose

`PakTool` must provide one authoritative native entry point for:

- full pak builds from cooked sources,
- patch pak builds from cooked sources plus ordered base PAKs,
- deterministic diagnostics and exit behavior for CI,
- durable sidecar artifacts for later patch, audit, and publishing stages.

The tool must not introduce a second packaging algorithm, a second patch
planner, or a second metadata model. Its job is to:

1. parse tool inputs,
2. load/validate external metadata,
3. call `oxygen::content::pak::PakBuilder`,
4. stage and publish artifacts safely,
5. report results to humans and automation.

## 2. Repository Baseline

The repository already contains the native packaging pipeline that the tool must
reuse directly:

- `PakBuilder`
- `PakPlanBuilder`
- `PakValidation`
- `PakWriter`
- `PakManifestWriter`
- `PakBuildRequest`
- `PakBuildResult`
- `data::PakCatalog`

Current request/result contracts:

- `PakBuildRequest` already models the required build inputs:
  - `BuildMode`
  - `std::vector<data::CookedSource>`
  - output pak/manifest paths
  - `content_version`
  - `source_key`
  - `base_catalogs` (patch baseline)
  - `base_textures` (textures the patch baseline holds, with their digests)
  - `dependencies` (paks the output references without containing: each catalog
    with the texture keys of its browse index)
  - `PakBuildOptions`
- `PakBuildResult` already exposes:
  - `output_catalog`
  - optional `patch_manifest`
  - `file_size`
  - `pak_crc32`
  - diagnostics
  - summary
  - telemetry

Current format baseline:

- The pak binary format is the current version of the version catalog,
  [PakFormatVersions.inc](../../../Data/PakFormatVersions.inc).

Design consequence:

- `PakTool` must wrap the current builder contracts faithfully.
- Any contract gap that prevents a complete tool workflow must be fixed in the
  native pak library first.
- Any new persisted interchange artifact must be versioned, schema-backed, and
  placed under the correct domain ownership.

## 3. Scope

### 3.1 In Scope

- A native CLI application named `Oxygen.Cooker.PakTool`.
- `build` and `patch` commands mapped directly to `BuildMode`.
- CLI parsing into `PakBuildRequest`.
- Loading persisted pak catalog sidecars for patch mode.
- Persisting output catalog sidecars for both build modes.
- Persisting manifest outputs through the existing native manifest writer path.
- Staged sealing of loose-cooked external script assets into embedded-source
  script assets before PAK build publication.
- Emitting a structured build report file for automation when requested.
- Deterministic console diagnostics and stable exit codes.
- Safe output staging/publish semantics for final artifacts.
- Automated coverage for CLI parsing, catalog IO, report IO, and tool end-to-end
  behavior.

### 3.2 Out of Scope For This Release

- Pak binary format changes.
- New chunking/compression/container features.
- Replacing the existing plan/writer pipeline with a different execution model.
- GUI/editor integration.
- Rich terminal UI.
- Additional command modes such as `plan-only` or `validate-only`.

Rich TUI support is explicitly deferred. This release must not expose UI flags
that have no runtime effect.

## 4. Non-Negotiable Fit Requirements

`PakTool` is only acceptable as an Oxygen-grade content-management tool if all
of the following are true:

1. There is one native packaging pipeline, owned by `Oxygen/Cooker/Pak`.
2. The persisted catalog contract is library-owned, not tool-local.
3. New JSON artifacts are schema-backed, versioned, and deterministically
   serialized.
4. Build outputs are staged before publication so failed builds do not publish
   authoritative partial metadata.
5. Tool contracts align with existing Oxygen tooling conventions:
   - `oxygen::clap` command model
   - CMake module wiring
   - installable schemas
   - deterministic diagnostics/reporting
6. No dead CLI surface is introduced for hypothetical future features.

## 5. Architecture Principles

### 5.1 Single Native Packaging Pipeline

All real build work must flow through `PakBuilder`. Tool code may:

- parse CLI options,
- load sidecars,
- validate filesystem inputs,
- stage/publish outputs,
- format diagnostics and reports.

Tool code must not duplicate:

- patch classification,
- planning,
- low-level pak writing,
- manifest generation,
- digest computation already owned by pak domain code.

### 5.2 PAK Script Sealing

PakTool owns one staged content transform before invoking `PakBuilder`:

- loose-cooked script assets that still require runtime external source files
  must be sealed into embedded-source script assets for the staged build input.

This transform is intentionally narrow:

- `ImportTool` remains unchanged.
- Loose-cooked authoring workflows may still emit script assets with
  `kAllowExternalSource`.
- PakTool must not mutate the source cooked root.
- Runtime loading for mounted PAKs remains embedded-only; PakTool must not
  expand the runtime contract to support external script resolution from PAKs.

Sealing rules:

- if a script asset already has embedded source and/or bytecode, preserve those
  embedded payloads.
- if a script asset advertises `kAllowExternalSource` and lacks embedded source,
  resolve the external source file and append it to staged `scripts.table` /
  `scripts.data`.
- never compile during pak build.
- never invent bytecode when the cooked content did not already provide it.
- final staged PAK inputs must not retain `kAllowExternalSource`.

Path resolution rules:

- stored external script paths are mount paths, `/<Mount>/<path in mount>`,
  resolved in the folder of the named source mount (`--mount`, `--mounts`,
  `--root`), one folder per name with no search.
- paths that are not mount paths, or that escape their mount, must be rejected.
- failed resolution is a hard pak-build error and must identify the script
  descriptor path, stored external path, and resolved filesystem path when
  available.

Planning consequence:

- patch planning, catalog generation, and manifests must observe the sealed
  staged content, not the raw loose-cooked descriptor form.
- mounted PAK runtime resolution remains patch-stack based:
  - the last mounted source wins for subsequent asset loads
  - cache identity for explicitly resolved assets must use mounted-instance
    identity, not `SourceKey` alone, so mounting a patch after the base source
    has already been used still reloads patched content correctly

### 5.3 Domain Ownership First

Artifact contracts belong where their semantics belong:

- `data::PakCatalog` sidecar IO belongs in `Oxygen/Cooker/Pak` because it is a
  reusable content-management contract used by patch planning.
- `PakTool` structured build-report emission belongs in `Tools/PakTool` because
  it is a tool-local automation/reporting contract.

This split keeps domain artifacts reusable without turning the tool into a
general-purpose library.

### 5.4 Schema-Backed Persistence

Every new persisted JSON artifact introduced here must have:

- a schema file in source control,
- an explicit schema version,
- deterministic field ordering,
- install/deployment wiring,
- tests for valid and invalid payloads.

### 5.5 Deterministic Behavior

Every build is deterministic; no option turns it off. The tool preserves:

- CLI source ordering into `PakBuildRequest`,
- deterministic catalog/report serialization,
- deterministic diagnostics ordering,
- deterministic publish behavior and filenames.

### 5.6 Safe Artifact Publication

The tool must stage output artifacts before publishing them to their final
paths. This applies to:

- output pak,
- output catalog,
- output manifest.

For loose-cooked inputs, PakTool may also allocate staged source roots used only
for content sealing during the current build. Those staged source roots are
ephemeral tool-owned inputs and must not be published as authoritative
artifacts.

The diagnostics/build report is different: it describes the publication outcome
of the authoritative artifacts above. Because of that, it must be emitted only
after the publish result is known rather than being part of the same
transactional publish set.

Release-grade consequence:

- builder-facing output paths for pak/manifest should be temporary sibling paths
  in the destination directory,
- the final publish step must happen only after the build result is known,
- a failed build publishes nothing and leaves the earlier pak, catalog and
  manifest whole, so the final files always form one release,
- a publication that fails rolls back what it replaced; a backup it cannot
  restore is kept and reported, never deleted,
- paths that name one file, relative or absolute, are refused before building,
- the optional diagnostics/build report is written last, after publication
  outcome is known,
- best-effort cleanup of temporary files and staged source roots is required.

If the current native builder contracts cannot support staging cleanly, that is
a contract gap and must be addressed before the tool is called complete.

## 6. Tool Topology

The intended module split is:

- `src/Oxygen/Cooker/Pak`
  - native build contracts
  - catalog sidecar schema(s)
  - catalog read/write/validation helpers
- `src/Oxygen/Cooker/Tools/PakTool`
  - CLI
  - request assembly
  - filesystem validation
  - staged script sealing for loose-cooked sources
  - artifact staging/publish orchestration
  - console writer/report writer
  - process exit code mapping

### 6.1 Expected New Pak-Domain Additions

The pak domain layer is expected to gain:

- `PakCatalogIo` helper(s)
- pak catalog schema asset(s)
- any missing builder/result contract fixes needed for tool consumption

### 6.2 Expected Tool-Local Additions

The tool layer is expected to gain:

- CLI builder / command handlers
- staged output path resolver
- staged loose-cooked script sealer
- build report writer
- console/report formatting helpers

## 7. CLI Contract

The CLI should map directly onto the two builder modes:

```text
Oxygen.Cooker.PakTool build [options]
Oxygen.Cooker.PakTool patch [options]
```

Built-in help/version must be provided through `oxygen::clap` in the same way
other native Oxygen tools do.

CLI option design rule:

- prefer flags or inversion flags over required bool literals,
- do not require users to spell `true`/`false` for defaulted behavior unless the
  underlying parser/framework leaves no cleaner choice.

### 7.1 Common Options

- `--loose-source <dir>` repeatable Maps to
  `CookedSource { kind = kLooseCooked, path = ... }`.
- `--pak-source <path>` repeatable Maps to
  `CookedSource { kind = kPak, path = ... }`.
- `--out <pak-path>` required Final published pak path.
- `--catalog-out <path>` required Final published pak catalog sidecar path.
- `--content-version <u16>` required Maps to `PakBuildRequest::content_version`.
- `--source-key <uuid>` required Parsed through `Uuid::FromString`; must be
  canonical lowercase UUIDv7 text and is persisted in canonical lowercase UUIDv7
  format.
- `--no-crc32`
- `--fail-on-warnings`
- `--quiet`
- `--no-color`
- `--diagnostics-file <path>` Writes the structured build report.

Intentionally not included in this release:

- `--no-tui`
- `--theme`

Those belong only in a release that actually ships a real alternate UI mode.

### 7.2 `build` Options

- `--manifest-out <path>` optional

Rules:

- In full-build mode, `--manifest-out` opts into manifest emission.
- `PakBuildOptions::emit_manifest_in_full` is set when `--manifest-out` is
  provided.

### 7.3 `patch` Options

- `--base-pak <path>` repeatable, required
- `--manifest-out <path>` required

Rules:

- Each `--base-pak` supplies its validated embedded catalog, in command-line
  order. Base identity, version, digest and order checks are mandatory.

### 7.4 Input Rules

- Full builds hold at least one asset or keyed texture: a pak names its one
  mount from what it lists, and an empty one is refused
  (`pak.plan.root_missing`).
- Patch builds may use zero sources only when base catalogs are still supplied;
  this enables delete-only patches.
- Source arguments are preserved in CLI order.
- The tool must reject:
  - missing output paths,
  - invalid `source_key` text,
  - unreadable source paths,
  - invalid catalog payloads,
  - directory/file kind mismatches for obvious path misuse.

### 7.5 Filesystem Behavior

Before the builder runs, the tool must:

- validate that parent directories for requested outputs exist or can be
  created,
- validate that source/base-PAK inputs exist and are readable,
- allocate temporary sibling paths for staged outputs.

### 7.6 Exit Codes

- `0`: build completed with no errors
- `1`: CLI usage/argument error
- `2`: external input or filesystem preparation failure before build execution
- `3`: build completed but produced error diagnostics
- `4`: unhandled runtime failure or publish failure

Warnings do not change the exit code unless `--fail-on-warnings` causes the
native builder to emit an error diagnostic.

### 7.7 Canonical Command Examples

Full build from a loose-cooked root:

```text
Oxygen.Cooker.PakTool build ^
  --loose-source Examples/RenderScene/.cooked/Showcase ^
  --out Examples/RenderScene/.build/pak/examples.pak ^
  --catalog-out Examples/RenderScene/.build/pak/examples.catalog.json ^
  --manifest-out Examples/RenderScene/.build/pak/examples.manifest.json ^
  --content-version 1 ^
  --source-key 018f8f8f-1234-7abc-8def-0123456789ab
```

Patch build against a previously published base PAK:

```text
Oxygen.Cooker.PakTool patch ^
  --loose-source Examples/RenderScene/.cooked/Showcase ^
  --base-pak Examples/RenderScene/.build/pak/examples.pak ^
  --out Examples/RenderScene/.build/pak/examples-patch-1.pak ^
  --catalog-out Examples/RenderScene/.build/pak/examples-patch-1.catalog.json ^
  --manifest-out Examples/RenderScene/.build/pak/examples-patch-1.manifest.json ^
  --content-version 1 ^
  --source-key 018f8f8f-1234-7abc-8def-0123456789ac
```

Behavioral note:

- when both the base pak and patch pak are mounted, later mounts take precedence
  for subsequent loads
- mounting a patch after a base scene has already been loaded must still allow
  the next load of that scene to resolve patched content rather than reusing a
  stale base-cache entry

## 8. Persisted Artifact Contracts

### 8.1 Pak Catalog Sidecar

The canonical catalog is embedded in every PAK. The JSON sidecar is its
inspection representation; mounting, composition and patch baselines consume the
archive directly.

Canonical contract:

- Schema file: `src/Oxygen/Cooker/Pak/Schemas/oxygen.pak-catalog.schema.json`
- Default extension: `.pakcatalog.json`
- Ownership: `Oxygen/Cooker/Pak`
- Serialization: deterministic JSON via `nlohmann::ordered_json`

Minimum payload:

- `schema_version`
- `source_key`
- `content_version`
- `catalog_digest`
- `entries[]`
  - `asset_key`
  - `asset_type`
  - `descriptor_digest`
  - `transitive_resource_digest`

Canonical encodings:

- `source_key`: canonical lowercase RFC 9562 UUIDv7 text
- `asset_key`: canonical text from `data::to_string(AssetKey)`
- digest fields: lowercase hex
- `asset_type`: canonical string from `data::to_string(AssetType)`

Behavioral requirements:

- catalog write/read helpers must live in pak-domain code, for example
  `PakCatalogIo`,
- patch mode accepts only this canonical catalog format,
- `source_key` round-trips must enforce the native `SourceKey` runtime contract
  and reject non-v7 values on both text and binary ingress paths,
- schema-invalid catalogs fail fast before build execution,
- catalog serialization ordering must be deterministic.

### 8.2 Structured Build Report

The diagnostics/build report is a tool-local artifact for CI and release
automation. It must be stable enough to consume without scraping stdout.

Canonical contract:

- Schema file:
  `src/Oxygen/Cooker/Tools/PakTool/Schemas/oxygen.pak-build-report.schema.json`
- The report schema is tool-local and must be embedded into the
  `Oxygen.Cooker.PakTool` target itself. It must not be embedded into the pak
  domain module.
- Emitted only when `--diagnostics-file` is specified
- Serialization: deterministic JSON via `nlohmann::ordered_json`

Minimum payload:

- `schema_version`
- `tool_name`
- `tool_version`
- `command`
- `command_line`
- `request`
- `artifacts`
  - pak path / size / crc information
  - catalog path / catalog digest
  - manifest path when emitted
  - whether each final file holds the artifact this run staged
- `summary`
- `telemetry`
- `diagnostics`
- `publication_issues`: the rollback and cleanup steps that failed
- `error`: the command's own failure (preparation, sealing, a write or the
  publication), or null
- `exit_code`
- `success`

The build report is informative only. It must never become an input to patch
classification or other packaging semantics.

### 8.3 Manifest Output

Manifest generation remains owned by the existing native manifest pipeline in
this release. `PakTool` provides:

- manifest-path routing,
- staged publication,
- console/reporting around the emitted result.

`PakTool` must not fork the manifest JSON model.

## 9. Output Staging And Publish Semantics

`PakTool` must publish artifacts in two phases:

1. build/stage
2. finalize/publish

Required flow:

1. Resolve final requested artifact paths.
2. Create temporary sibling paths in the same destination directories.
3. Prepare staged loose-cooked source roots when script sealing is required.
4. Invoke `PakBuilder` using staged pak/manifest paths and sealed staged source
   roots when present.
5. Persist the staged catalog output.
6. If the build result contains errors, publish nothing: the final pak, catalog
   and manifest stay those of the earlier release.
7. Otherwise replace the final targets in a deterministic order, each final file
   kept as a backup until all are published; when one fails, restore the
   backups, and keep and report any backup that cannot be restored.
8. Emit the optional diagnostics/build report after publication outcome is
   known.
9. Best-effort delete staged files and staged source roots after success or
   failure.

Release blocker:

- The implementation is not production-ready if a run can leave final files of
  two releases side by side without the report saying so, or delete the only
  copy of an earlier release.

## 10. Console UX Contract

Console behavior must be deterministic and CI-safe.

### 10.1 Messaging Surface

The tool needs these message categories:

- `Info`
- `Warning`
- `Error`
- `Report`
- `Progress`

### 10.2 Human Output

Minimum console output:

- command and mode
- source counts by kind
- base-layer count for patch mode
- final requested artifact paths
- warning/error diagnostics with code and phase
- summary counters
- timing summary
- explicit publication result

### 10.3 Progress Model

Progress should be phase-oriented and map onto existing pak phases:

- request validation
- planning
- writing
- manifest
- finalize

### 10.4 Developer Logging

Developer-facing logs are separate from the CLI stdout/stderr contract.

- Console output remains the user-facing process surface.
- PakTool should emit troubleshooting logs through the engine logging system.
- Important lifecycle events log at `INFO`.
- Builder/tool warnings log at `WARNING`.
- Builder/tool errors log at `ERROR`.
- Logging must not replace, suppress, or redefine the documented CLI feedback.

The `finalize` phase is tool-owned and covers sidecar persistence and staged
artifact publication.

## 11. Native Contract Alignment

### 11.1 Request Mapping

`PakTool` must construct `PakBuildRequest` directly from parsed arguments:

- command -> `BuildMode`
- source options -> `std::vector<data::CookedSource>`
- staged pak/manifest paths -> `output_pak_path`, `output_manifest_path`
- `content-version` -> `content_version`
- `source-key` -> `source_key`
- build flags -> `PakBuildOptions`
- catalogs and browse index textures read from base PAKs (patch only) ->
  `base_catalogs`, `base_textures`
- catalogs and browse index textures read from dependency PAKs (both commands)
  -> `dependencies`

### 11.2 Result Handling

`PakBuildResult` is the authoritative post-build state for:

- catalog content
- manifest presence
- pak size / crc
- diagnostics
- summary
- telemetry

The tool must report and persist from `PakBuildResult`. It must not recompute a
second summary.

### 11.3 Contract Gaps That Must Be Closed

The current implementation plan must explicitly close these gaps:

1. `PakBuildResult::output_catalog` must be reliably populated by the native
   builder.
2. Catalog sidecar IO must exist in pak-domain code.
3. Output staging/publish orchestration must be implemented so final artifact
   publication is safe.

All three are release blockers.

## 12. Validation Requirements

The tool is not complete until the following are validated.

### 12.1 Native Pak Validation

Existing native tests remain the baseline:

- API contract tests
- domain validation tests
- planner/patch planner tests
- writer tests
- binary conformance tests
- manifest tests

Any builder/result change required by the tool must extend the native test
surface first.

### 12.2 Tool Validation

Add automated coverage for:

- CLI parsing for `build` and `patch`
- invalid/missing required options
- `source_key` parsing failures
- catalog schema validation failures
- report schema validation / emission
- deterministic catalog serialization
- deterministic report serialization
- staged publish behavior
- full build end-to-end: pak + catalog
- full build with manifest: pak + catalog + manifest
- patch build end-to-end: pak + catalog + manifest
- exit-code behavior, including `--fail-on-warnings`

### 12.3 Manual Validation

Before the task can be called complete:

1. Run `PakTool build` on representative cooked input.
2. Inspect the emitted pak with `Oxygen.Cooker.PakDump`.
3. Run `PakTool patch` using the ordered base PAK inputs.
4. Verify the emitted catalog and manifest are reusable by subsequent patch
   runs.
5. Verify failed runs leave the earlier release whole.
6. Verify mounted patch precedence works both when all sources are mounted
   before load and when a patch is mounted after the base content has already
   been loaded once.

## 13. Release Gates

The release is ready only when all of the following are true:

1. `Oxygen.Cooker.PakTool` builds and is wired into CMake/install.
2. Pak-domain catalog schema(s) are embedded/installed and exercised in tests.
3. The builder populates `PakBuildResult::output_catalog`.
4. Full mode produces published `.pak` + catalog sidecar.
5. Patch mode produces published `.pak` + catalog sidecar + manifest.
6. Structured build report emission works when requested.
7. Staged publication behavior is verified for success and failure paths.
8. Automated coverage exists for CLI parsing, catalog IO, report IO, and
   end-to-end behavior.
9. Manual validation with `PakDump` has been executed and recorded.
10. Patch precedence remains correct for live runtime mounting after initial
    base-content loads.

## 14. Deferred Follow-Ups

The following are reasonable future extensions but are out of scope here unless
separately approved:

- `plan-only` / `validate-only` commands
- richer terminal UI
- extra machine-readable outputs beyond the build report
- batch orchestration across multiple pak jobs
- future pak format evolution

## Reference-table packaging (M08.F1)

Native packaging uses descriptor-local bindings. Data owns the
[descriptor-local reference contract](../../../Data/Docs/binary_packing_discipline.md#descriptor-local-references-m08f1).

### Producer and packaging boundary

Typed producers build local references while serializing descriptors.
`AssetEmitter` and `LooseCookedWriter` accept descriptor bytes and their
reference metadata as one asset record. `LooseCookedIndexRegistry` preserves
both across concurrent sessions, replacement and incremental imports. A producer
cannot publish a descriptor with metadata left over from its previous
generation.

`PakPlanBuilder` consumes those records without decoding asset fields:

1. Resolve the selected asset-key dependency graph and keyed physics resources
   against the same ordered inputs used for packaging. Validate target kind and
   hard cycles, including base sources in patch mode.
2. Associate resource bindings with their source's typed resource table. Compute
   dependency digests in local binding order, including each kind and payload
   identity, plus canonical key-reference metadata. Do not sort payload hashes:
   swapping two textures between slots must change the digest even when opaque
   descriptor bytes and the set of texture payloads are unchanged. Conversely,
   relocation alone must not change it.
3. Perform existing aggregation, deduplication and placement. Relocate each
   `(source, resource kind, container index)` binding to its output table entry.
   Preserve the explicit fallback/error texture markers without looking up or
   copying a resource payload; include each marker in the dependency digest.
4. Write descriptors unchanged, followed by the generic reference blocks and
   directory. Preserve local binding order: descriptor indices cannot move.

Fallback is an explicit binding, not an absent field. It selects the renderer's
existing neutral white texture in every source. Error selects its shared
magenta/black checkerboard. Neither marker is a missing hard dependency or a
payload relocation request.

Stable key references need no relocation. Keyed physics references participate
in resource closure/digests through the resource table's existing key inventory.
External texture bindings name a texture key: a texture a source of the build
holds joins the asset's closure and digest; otherwise a base or dependency pak
must hold it (PakTool collects their texture keys from their browse indexes), a
dependency's texture becomes a requirement of its mount, or planning reports
`pak.plan.texture_reference_missing`. Logical references appear in inspection
but do not force inclusion or ownership. The source's typed validation
establishes descriptor/inventory agreement before publication; packaging
performs generic graph/table checks rather than introducing another descriptor
decoder.

### A pak as an input

A pak is planned like a loose folder: resources, dependencies and digests go
through the same path. Copying only its directory would give a package with
missing data.

- Index zero of a resource table is its null entry. When a patch filter removes
  the null entry of an input, the index stays reserved; otherwise the first real
  resource would take the index that means "none".
- Script parameters are written in the order of their owner and slot, like the
  slot records, even when the source file stores them in another order.

### Ordered layers and patch baselines

Sources are supplied in increasing priority: the last definition of an AssetKey
wins. Every build preserves this order and canonicalizes output, never input
priority. Reject duplicate definitions within a layer and incompatible
asset-type replacements. Resolve logical asset and keyed physics dependencies
against the effective layers; relocate numeric resource bindings only within the
selected descriptor's source. Keep descriptors opaque and unchanged.

Every current-format PAK embeds its catalog, including empty and deletion-only
archives. The footer records its offset and size; the 256-byte footer and CRC
field position remain unchanged. The catalog follows directory/browse metadata
and precedes the footer. Missing catalogs require recooking, with no legacy
path.

`Data::PakCatalog` owns the pak's mount, physical entries, deletions, ordered
base records `{SourceKey, content_version, catalog_digest}` and dependency
records `{mount, requirements}`. Its native codec and external JSON represent
the same object. Readers validate the catalog digest, PAK identity,
entry/directory agreement and non-overlapping bounded storage before mounting;
this metadata check does not hash every resource payload. Packaging verifies
entry digests using its existing source measurements. Runtime mounting and
repacking require no companion metadata files.

A patch catalog describes its layer, including deletions. Compose baseline
catalogs in declared order: replacements overwrite earlier definitions,
deletions mask them, and a later explicit definition can recreate a deleted
asset. Compare the complete desired content against that effective baseline. An
incremental P2 therefore compares against B + P1; a cumulative P2 compares
against B and replaces earlier cumulative patches at deployment. A change back
to B's bytes must still be emitted when P1 supplied different bytes.

Textures named by virtual path compose the same way: each base layer adds the
textures its browse index lists, after its deletions remove earlier ones. A
patch deletes every effective base texture its sources neither hold nor
reference by key, so the catalog's deletions hold texture keys beside asset
keys, and the build report counts them as `patch_deleted_textures`. A texture
reached only by a row of its own pak's table is never deleted.

Validate base identities, content versions, catalog digests and order before
patch activation. Declared bases must form the contiguous suffix immediately
below the patch. Additional lower-priority layers are allowed: Engine → Game →
P1 accepts P1 built against Game. Game → Mod → P1 does not; intentional
overrides belong above the patch. A cumulative P2 built against Game replaces P1
instead of being appended above it. There are no source/version/digest bypass
switches. Catalog digests cover deletion metadata as well as entries. Resource
payloads remain container-local: a changed descriptor may bring unchanged
payloads it needs. This is asset-level patching, not binary-delta compression.

Dependencies are a separate contract from patch bases. A dependency pak provides
assets and textures the output references without containing them: game content
references the engine content pak's basic shapes and default material. The
planner resolves references into dependencies, the newest first (the referenced
asset's type is checked, nothing is copied), and records each one as a
requirement of the dependency's mount: `{kind, key, type}`, an asset with its
type or a texture with none. Logical and keyed physics references never leave
the pak. The catalog and manifest record the requirements by mount, never the
dependency pak's identity, so a rebuilt pak of that mount that still provides
them satisfies the pak. At mount time each requirement must resolve over the
layers below the pak, loose roots included, to an entry of the required type
under the required mount, with deletions terminal; unlike bases, other layers
may sit between, so Engine → Mod → Game accepts Game built against Engine. A
full build takes dependencies and no bases; a patch may take both.

Every pak holds one mount: the planner names it from the root of every virtual
path the pak lists (`pak.plan.root_multiple` for several,
`pak.plan.root_missing` for none), a patch from its base's mount too, and
refuses a dependency of the same mount (`pak.plan.dependency_mount_conflict`) or
two dependencies of one mount (`pak.plan.dependency_mount_repeated`). Every pak
embeds its browse index.

This policy follows
[UE5.7 patch priority](https://dev.epicgames.com/documentation/en-us/unreal-engine/how-to-create-a-patch-in-unreal-engine?application_version=5.7)
and
[Godot ordered packs and incremental chains](https://docs.godotengine.org/en/stable/tutorials/export/exporting_pcks.html).
Runtime objects retain bindings until reload, as required by the
[Content lifetime contract](../../../Content/Docs/loose_cooked_content.md#published-generations).

### Removal and validation

Remove `CollectMaterialResourceReferences`, `CollectGeometryResourceReferences`,
`CollectScriptResourceReferences` and their asset-type dispatch. Replace
`RewriteResourceReferences` with binding relocation. Remove global script-slot/
parameter aggregation, `RewriteSceneScriptingComponentRanges`,
`RewriteSceneScriptBindings` and packaging-time physics scene-hash rewriting:
scene bytes and hashes now survive packaging unchanged. Keep authored scripting
sidecar inputs, script resource emission and normal resource payload placement.

Tests compare descriptor bytes before/after multi-root full and patch packaging,
then load the result through Content. Cover all reference-bearing asset types,
fallback/error markers across roots, absent references, swapping textures
between slots, AO, metering masks, scripts and physics-sidecar hashes. Also
package a model with a missing texture, verify its existing error-texture
behavior, then repair and reimport the source and verify the real texture
replaces it. Rejection cases cover invalid tables, undeclared/wrong-kind
references, missing targets, owning cycles and stale versions. Use shared typed
fixture producers; hand-crafted bytes belong only in malformed-format tests.

Measure reference metadata size and planning/loading cost on the maintained
small scene and Sponza. Preserve the source-qualified runtime identity and IBL
contracts. PAK/index version changes, native SDK refresh and full recooking
replace legacy readers; no packaging conversion of retired descriptors is
provided.
