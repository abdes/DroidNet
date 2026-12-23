# Reference resolution

- **Purpose:** How a reference is written and finds its target, and which types
  of the engine carry these rules.
- **Status:** Partly built. Asset packages (R11), the example project, a part of
  the [migration](#migration) and the references of a model's material remap
  ([#143](https://github.com/abdes/DroidNet/issues/143)) are missing:
  [SH-01](../../../../Oxygen.Editor/plan/SH-01-portable-references.md),
  [#81](https://github.com/abdes/DroidNet/issues/81).
- **Reviewed:** 2026-12-23

The [proposal](README.md) states the rules (R1 to R11) and the scenarios they
serve; this document says, per module, which types carry each rule, what they
replace and which old forms disappear. The
[implementation plan](../../../../Oxygen.Editor/plan/SH-01-portable-references.md)
orders the work into slices and holds the debt ledger.

Every statement about today's code was read in the code. Paths are relative to
`projects/`; `Engine/` is `Oxygen.Engine/src/Oxygen/`.

## Contents

- [Shared contracts](#shared-contracts)
- [Engine](#engine)
- [Testing](#testing)
- [Migration](#migration)
- [Studio example](#studio-example)
- [Decisions](#decisions)

## Shared contracts

The engine and the editor implement each contract below twice, once in C++ and
once in C#. Each pair runs one shared conformance table, so the two cannot
drift.

### Reference grammar

A reference field holds one of two texts:

| Form     | Text                                                                             | Example                               |
| -------- | -------------------------------------------------------------------------------- | ------------------------------------- |
| Absolute | A canonical virtual path                                                         | `/Vehicles/Cars/Truck.fbx/Paint.omat` |
| Relative | Zero or more `..` segments, or a single `.`, then one or more canonical segments | `Paint.omat`, `./Brick.otex`          |

Nothing else is a reference. `asset:///` URIs are no longer written in authored
files: scene documents store the same text as every other format. Segments are
plain text, NFC normalized, with no percent-encoding; a space is a space
(`../Sniper Rifle/Stand.fbx`).

**Anchor.** A relative reference resolves against the parent folder of the
referring file's identity: `Brick.otex` in `/Content/Materials/Wall.omat`
resolves to `/Content/Materials/Brick.otex`. The rule is the same for every
format: a buffer container names its sibling products, a model record names its
remapped materials, and an input source names an action of its own products as
`Car.input/Jump.oiact`. A file whose identity is derived from another (a physics
or scripting sidecar is named after its target scene) anchors at its own
identity, which the import request carries (see [import jobs](#import-jobs)).

**Resolution** joins the anchor folder and the text, applies the `..` segments,
and validates the result as a canonical path: an authored path for an asset
reference, a cooked path for a file reference. It fails with:

| Code                            | When                                                                 |
| ------------------------------- | -------------------------------------------------------------------- |
| `vpath.reference_outside_mount` | The `..` segments climb above the anchor's mount root                |
| `vpath.reference_self_absolute` | Absolute text that names the anchor's own mount                      |
| `vpath.segment.dot`             | `.` or `..` after the first canonical segment, or `.` after `..`     |
| any canonical path error        | The joined path breaks a canonical path rule (length, case, Unicode) |

**Spelling** is a function of the anchor and the target:
`RelativeReference(anchor, target)` returns the shortest relative text when both
share a mount, else the target's absolute path. Every writer spells through it,
so one target has one written form per referrer.

**File references** (a texture's `source` and `sources[].file`, a buffer's
`source` in a container or a geometry, a model record's `source`) follow the
same grammar against the referring file's identity, and resolve to a file
through the mount table, including `SourceMedia` and the derived folders that
asset identities refuse. `MountTable::LocateReference` is re-expressed over
`ResolveReference`, and its own code `import.reference_outside_mount` is
deleted: one refusal, one code.

| Contract        | Engine                                                               | Editor                                                            |
| --------------- | -------------------------------------------------------------------- | ----------------------------------------------------------------- |
| Resolve, spell  | `content::ResolveReference`, `content::RelativeReference`            | `AssetPath.TryResolveReference`, `AssetPath.ToReference`          |
| Codes           | `VirtualPathError::kReferenceOutsideMount`, `kReferenceSelfAbsolute` | `VirtualPathError.ReferenceOutsideMount`, `ReferenceSelfAbsolute` |
| File references | `MountTable::LocateReference`                                        | `ProjectContext.LocateReference` (new)                            |
| Cases           | `Content/VirtualPathCases.json`, new `references` table              | `VirtualPathCasesTests` runs the same table                       |

The `references` table rows are
`{anchor, text, rules, resolved | refusal, spelled}`: `spelled` is the text
`RelativeReference(anchor, resolved)` gives back, so the table checks resolution
and spelling as one round trip.

### Input action references

An input mapping's action field holds either a local action name or a reference.
The two are told apart by the action suffix: a reference ends with `.oiact`
(`Car.input/Jump.oiact`, `/Props/Input/Shared.input/Use.oiact`), and a local
name never does, because the schema refuses an action `name` that ends with
`.oiact`. `InputActionReference.IsPath` becomes `IsReference` on that rule, in
both readers and in source analysis.

### Reference fields

The authoritative list of reference fields per format is the engine schemas,
where each reference property uses the shared `reference` definition. The
editor's `AssetReferenceField` table and `SceneReferenceFields.All` name the
same fields; a conformance test in each module compares its table against the
installed schemas' `reference` uses, so a field added to a schema without the
table fails a test.

| Format                | Reference fields                                                                                                                                               |
| --------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Material              | `textures.*.virtual_path`                                                                                                                                      |
| Geometry              | `lods/*/submeshes/*/material_ref`, `lods/*/buffers/{vb_ref,ib_ref}`, skinning buffer refs, `skeleton_ref`; `buffers[]` as in a buffer container                |
| Buffer container      | `buffers[].virtual_path` (product, relative); `buffers[].source` (file)                                                                                        |
| Texture descriptor    | `source`, `sources[].file` (file)                                                                                                                              |
| Collision shape       | `material_ref`, `geometry_ref`, `children/*/geometry_ref`                                                                                                      |
| Physics sidecar       | `shape_ref`, `material_ref`, `inner_shape_ref`, `source_mesh_ref`, `collision_mesh_ref`                                                                        |
| Scripting sidecar     | `script_virtual_path`, parameter `asset_virtual_path`                                                                                                          |
| Input source          | mapping action (see above)                                                                                                                                     |
| Scene descriptor      | `geometry_ref`, `/material` values, `scene_ref`, `context_ref`, `cubemap_ref`, `inscattering_color_cubemap_ref`, `auto_exposure_metering_mask`, `references.*` |
| Model import record   | `source` (file); `settings.material_remap` values                                                                                                              |
| Editor scene document | every field of `SceneReferenceFields.All`, script asset parameters                                                                                             |

### Identity from location

An authored file's identity is its mount path minus its authoring suffix. No
file repeats it. The model import record is the model's authored file, with the
suffix `.import.json`: `Truck.fbx.import.json` is the authored file of the model
`Truck.fbx`. The suffix belongs to model records only; no other format may end
with it.

| Removed                                                    | Where                                                                                                           |
| ---------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------- |
| `virtual_path` identity property                           | Texture, collision shape and physics material descriptor schemas; model record                                  |
| Identity checks                                            | `texture.descriptor.identity_conflict`, `physics.material.identity_conflict`, `physics.shape.identity_conflict` |
| Descriptor identity as an identity source                  | `TextureDescriptorImportRequestBuilder::ApplyDescriptorSettings`                                                |
| `AssetFileType.IdentityField`, `TextureSource.VirtualPath` | Editor type table and texture model                                                                             |

A geometry descriptor's `name` is not an identity: the job writes it into the
cooked geometry as its display name (`geometry_name`), so it stays. Material and
geometry descriptors have no identity field in the engine schemas; the editor's
`IdentityField` rows for them name a property those schemas do not have.

Import manifests keep absolute job identities: a manifest is a cook instruction
for one project, not authored content.

### Mounts

`MountKind` has two values, `Source` and `Cooked`. A `Cooked` mount's binding
decides how it is read:

| Binding target                       | Read as                                                            | Who resolves it |
| ------------------------------------ | ------------------------------------------------------------------ | --------------- |
| A folder with `container.index.bin`  | A loose cooked root                                                | Engine, editor  |
| A `.pak` file                        | A pak                                                              | Engine, editor  |
| A library project's `.cooked` folder | The loose generation that `head.json` selects for the mount's root | Editor only     |

The engine never reads `.cooked`: the publication format belongs to the editor.
Wherever the editor hands the engine a mount (import manifests, the Player
launch file, the preview engine), it hands over the selected generation's
folder.

`MountState` gains `Invalid`. Every bound `Cooked` mount is inspected when the
table resolves, from a **library facts** record read without loading assets:

| Fact            | Loose root                                   | Pak                              |
| --------------- | -------------------------------------------- | -------------------------------- |
| Format version  | Index header                                 | Pak header and catalog version   |
| Roots           | Mount roots of the index's virtual paths     | The catalog's `mount` name       |
| External script | Any script entry with `external_source_path` | Never (PakTool seals scripts)    |
| Requirements    | The index's requirement records              | The catalog's requirements (R10) |

| Finding                           | When                                                                     |
| --------------------------------- | ------------------------------------------------------------------------ |
| `mount.cooked_root_mismatch`      | The one root differs from the mount's name                               |
| `mount.cooked_root_multiple`      | More than one root                                                       |
| `mount.cooked_external_script`    | A loose root holds a script with an external source                      |
| `mount.cooked_dependency_missing` | A requirement is not provided below the mount, with its type and library |
| `mount.cooked_format_unsupported` | A version this build cannot read, or a file that is not that format      |

`mount.library_unindexed` from the proposal is not needed: every pak has a
browse index (see [paks](#paks)).

A mount with a finding is `Invalid`: it stays in the table and in Content
Explorer with its finding, contributes no assets, and is never added to a
cook's, a run's or a preview's cooked roots. A loose root or generation that
lacks only what it requires stays `Bound` with the finding: the engine mounts
it, and a load of what it names fails. Findings are warnings for opening a
project, like `mount.folder_missing`.

Further mount rules this design fixes:

- **One mount-name rule.** The engine's mount table and the editor's
  `MountTableBuilder` call the virtual path mount rule
  (`content::ValidateMountName`, `VirtualPath.ValidateMountName`), which refuses
  a leading `.`, and add only the table's own restriction: no reserved name. The
  schema pattern in `oxygen.mounts.schema.json` and `Project.oxy` follows it.
  The 64-character cap that only the mount table had is gone.
- **Cooked folders overlap like source folders.** A `Cooked` mount bound to a
  folder inside a `Source` mount, or the reverse, is `mount.folder_overlap`.
- **Own and shared roles.** `Mount::role` (engine) and `ResolvedMount.Role`
  (editor) are `Own` when the canonical folder lies inside the project root,
  else `Shared`, as R1 states. A `Cooked` mount is always `Shared`.

The shared case table `Cooker/test/Import/MountTableCases.json` keeps its layout
fixtures and gains **library fixture recipes**: a case names a loose root or pak
by its facts
(`"cooked_sources": [{ "path": "Libs/Props.pak", "kind": "pak", "roots": ["Props"], "requirements": [...] }]`),
and each language's harness builds the binary from the recipe with its own
fixture writer (`LooseCookedRoot`, `CookedPak`; `LooseCookedIndexFixture`,
`PakFixture`). The `.cooked` binding cases are editor-only and live in the
editor's mount tests.

### Paks

The pak catalog names its mount and what it requires. Version 4 brought both,
and version 5 renamed the field `library` to `mount`:

| Field          | Version 3                                       | Version 5                                                      |
| -------------- | ----------------------------------------------- | -------------------------------------------------------------- |
| `mount`        | absent                                          | The pak's one root name; a game's own pak names its own mount  |
| `bases`        | `{source_key, content_version, catalog_digest}` | Unchanged                                                      |
| `dependencies` | `{source_key, content_version, catalog_digest}` | `{mount, requirements[]}` with requirement `{kind, key, type}` |
| `entries`      | Unchanged                                       | Unchanged                                                      |

A requirement's `kind` is the `KeyReferenceKind` the planner resolved: an asset
(`AssetKey` and `AssetType`) or a texture (texture key). Logical and keyed
physics references are internal to a pak (the planner resolves a physics
resource only in the pak's own sources) and are not requirements.

Every pak embeds its browse index; PakTool's `--embed-browse-index` option is
deleted and the browse index is always written. The `mount` name is checked at
build: every planned entry's virtual path lies under it, else
`pak.plan.root_multiple`. A deletion-only patch names the mount of its base.

**Checking requirements.** `ContentSourceRegistry::ValidateMount` replaces
`PakCatalog::ValidateDependencies`: for each pak at or above the changed layer,
each requirement is resolved over the layers below that pak with
`ResolveByPrecedence` (tombstones terminal), and passes when the providing layer
exists, has the required type, and lies under the required `mount`. Loose layers
can satisfy a requirement; their library is the root of the providing entry's
virtual path. Patch bases keep their exact identity check
(`ValidateBaseLayers`). The refusal is a typed `DependencyRequirementError`
listing each failed requirement, not a `std::invalid_argument` string. A loose
root records its own requirements in its index and is never refused for them: it
mounts with its unmet requirements reported
([loose root publication](../../cooking/cooked-sources/root-publication.md#requirements)).

**Packing a project** requires every library it depends on to be a pak:

- The editor's pak build checks the resolved mount table and refuses with
  `pak.dependency_not_pak`, naming each library mount bound to a loose root or
  `.cooked`, before PakTool runs.
- PakTool reads dependencies only from `--dependency-pak`. A reference that no
  dependency pak resolves stays `pak.plan.asset_reference_missing`, and its
  message names the library from the reference's root. PakTool has no input that
  could tell a loose library from a missing one, and needs none.

The Player catches a requirement refusal at launch and reports
`player.launch.dependency_missing` with the pak and the failed requirements,
instead of the generic exception handler.

### Model import records

A record lives at `<model identity>.import.json` in the model's mount. It holds
settings, `source_identity`, surface provenance, node continuity, published
nodes and the fingerprint; it holds no `virtual_path`. Its `source` is a file
reference: a companion (`Truck.fbx` beside it, or a file in the folder that
holds that companion), a file elsewhere in the mount
(`../SourceMedia/DCC/Lantern.glb`) or a file in another mount
(`/RawMedia/Cars/Truck.fbx`).

**Finding records.** A record is found at its identity; nothing scans a records
folder. The few operations that need every record (source relocation,
`source_identity` uniqueness, Content Explorer rows) enumerate `*.import.json`
in the bound `Source` mounts, own and shared, through the existing mount
enumeration (`FileSystemAssetCatalog` in the editor, the mount table in the
engine). A source has any number of records; "the record of a source" is no
longer a question the code can ask.

**Manifest model jobs** name the model identity in `virtual_path` and nothing
else: the tool reads the record at that identity through the declared mounts.
The `record` field is removed.

## Engine

### Content

| Type                                     | Change                                                                                                                                                                                                 |
| ---------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `VirtualPath.h/.cpp`                     | `ResolveReference`, `RelativeReference`, the two errors and their `to_string`                                                                                                                          |
| `VirtualPathCases.json`                  | `references` table; `TableCoversEveryRefusalCode` includes it                                                                                                                                          |
| `design/content/virtual-paths.md`        | References section; the dot rule is stated for canonical paths only                                                                                                                                    |
| `IContentSource`                         | `FindTextureVirtualPath(key)`; an asset's library is the root of `ResolveVirtualPath(key)`, a pak's from its browse index                                                                              |
| `ContentSourceRegistry`                  | Requirement check in `ValidateMount`; `lower_layers` identity list kept only for bases                                                                                                                 |
| `PakFile`                                | Typed open failure (`data::CookedFormatError`, `CookedFormatFailure::{kWrongFormat, kUnsupportedVersion, kCorrupt, kUnverifiable}`) instead of `std::runtime_error` text; `CheckHeader`, `CheckFooter` |
| `LooseCookedIndex`                       | Typed open failure with the same reasons; `LoadFromBytes`                                                                                                                                              |
| `design/content/patch-resolution.md`     | Dependency requirements next to base compatibility                                                                                                                                                     |
| `design/content/loose-cooked-content.md` | Records are mount files; the `Imports/` paragraph is removed                                                                                                                                           |

### Data

`PakCatalog` keeps `PakCatalogBase` for `bases` and gains
`PakCatalogDependency { std::string mount; std::vector<PakRequirement> }` with
`PakRequirement { KeyReferenceKind kind; AssetKey key; AssetType type }`,
encoded as an 8-bit kind, the key and an 8-bit type (`kUnknown` for a texture).
Records are variable length; `EncodeContents` and `Decode` write and read them;
`ValidateStructure` checks that a mount appears once and is not the pak's own.
`kPakCatalogVersion` is 5. `PatchCompatibilityEnvelope` keeps
`required_base_layers`, and its `required_dependencies` hold the dependency
records. The [pak format](../pak-format.md#catalog) describes them.

### Import jobs

One resolver replaces the five that exist today (`ResolveMountedAssetReference`,
`ResolveTextureReference`, geometry's three local resolvers,
`VirtualPathResolver::ResolveAssetKey` in the sidecars and collision shapes, and
input's local `Resolve`). `ResolveTextureReference` keeps its name, and finds a
texture once the resolver has resolved its reference:

```cpp
struct ResolvedReference {
  std::string written;   // text as authored
  std::string resolved;  // canonical virtual path
};
auto ResolveJobReference(const ImportRequest& request, std::string_view text,
  VirtualPathRuleSet rules = kAuthored)
  -> std::expected<ResolvedReference, VirtualPathError>;
auto LookupReference(std::span<const MountedCookedSource>, const ImportRequest&,
  const ResolvedReference&, std::optional<AssetType> expected)
  -> std::expected<ResolvedAssetReference, AssetReferenceRefused>;
```

`ResolveJobReference` lives in `Internal/Utils/VirtualPathResolution.h`, next to
`PlaceAsset`, and anchors at `request.OutputIdentity()`: the job's identity, or
for a physics or scripting sidecar the identity of its target scene, which lives
in the sidecar's folder, so both anchor at the same folder. Readers
(`MaterialSource`, `SceneSource`, `GeometrySource`, `BufferSource`) keep the
text as written; the job resolves each reference where it uses it, so a reader
needs no identity and analysis reports both forms. `LookupReference` replaces
`ResolveMountedAssetReference`: it takes the resolved reference and records the
descriptor files it looked for, which `DescribeLookup` puts in the diagnostic.
Every refusal names the written text, the resolved path and the files looked
for. The per-job codes for an invalid or unmounted reference
(`*_virtual_path_invalid`, `*_unmounted`, `material_ref_invalid` and the rest)
collapse into `import.reference_invalid` (`RefuseReference`, which names the
`vpath.*` code) and `import.reference_unmounted` (`RefuseUnmountedReference`),
with the field's JSON pointer as the object path; `reference_missing` and
`reference_type_mismatch` stay per family because they carry family facts.
`VirtualPathResolver::ResolveAssetKey` stays the runtime lookup the sidecars
use, called with the resolved path.

| Job or reader                                   | Change                                                                                                 |
| ----------------------------------------------- | ------------------------------------------------------------------------------------------------------ |
| `MaterialSource`, `MaterialDescriptorImportJob` | Texture bindings resolved where the job binds them                                                     |
| `SceneSource`, `SceneDescriptorImportJob`       | Every reference resolved where the job uses it; `index_cache` keyed by resolved path                   |
| `GeometrySource`, `GeometryDescriptorImportJob` | The three local resolvers deleted; buffers, skeleton and material through the one resolver             |
| `BufferSource`, `BufferImportSubmitter`         | Products resolved against the container; the product's mount is the container's                        |
| `CollisionShapeDescriptorImportJob`             | Identity check deleted; `material_ref` and `geometry_ref` through the resolver                         |
| `PhysicsMaterialDescriptorImportJob`            | Identity check deleted                                                                                 |
| `PhysicsSidecarImportPipeline`                  | All refs through the resolver, anchored at the sidecar identity                                        |
| `ScriptingSidecarImportPipeline`                | `script_virtual_path` and asset parameters through the resolver; rootless text is a relative reference |
| `InputImportPipeline`                           | `.oiact` rule; references through the resolver                                                         |
| `ModelSettings::ResolveMaterialRemap`           | Through the resolver, anchored at the model identity                                                   |
| `TextureDescriptorImportRequestBuilder`         | Identity from the job only; `identity_conflict` deleted; every producer passes the identity            |
| `ImportSourceAnalysis`                          | Dependencies report `written` and `resolved`; local buffers compared resolved                          |
| `EngineContent`                                 | The built-in geometry names its default material relatively                                            |

Schemas: `oxygen.reference.schema.json` defines `reference`, the grammar as a
pattern, used by asset and file references alike (the cooker applies the derived
content rule to asset references only); a field that names one asset type adds
its extension with `allOf`. It is registered in `Cooker/CMakeLists.txt` and
installed with the other schemas. The 20 `canonical_*_path` definitions in
reference positions are deleted; identity patterns in the asset key map and key
request schemas stay. The input schema's `action_reference` becomes
`anyOf[local name not ending with .oiact, reference ending with .oiact]`.
`oxygen.source-analysis.schema.json` adds `written`.

### Model import records

`ModelImportRecord` keeps reading, writing and the generation store, and loses
every `Imports/` concept:

| Before                                                                             | After                                                                                                |
| ---------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------- |
| `kRecordsFolder`, `RecordRelativePath`, `PathFor`, `ContentRootOf`, `RootOfRecord` | Deleted. `RecordPathOf(MountTable, identity)` and `IdentityOf(MountTable, record path)`              |
| `content.virtual_path`                                                             | Deleted; the identity is passed in or derived from the path                                          |
| `LocateRecordSource` (`MountPathOf` of folder + text)                              | `MountTable::LocateReference`                                                                        |
| `RecordPaths`, `ScanRecords` over `<root>/Imports`                                 | `ScanRecords(MountTable)` over bound `Source` mounts                                                 |
| `RequireUniqueRecord` (virtual path and `source_identity`)                         | `source_identity` uniqueness only, over the scan                                                     |
| `LocateRecord` 4-step lookup keyed on `virtual_path`                               | Same steps keyed on the identity: at the identity, source has a model, relocated by fingerprint, new |
| `Save` moves records under `Imports`, prunes empty folders                         | `Save` writes at the identity; moving a record is a relocation, not a save                           |
| `ModelImportRecordQuery/Save.content_root`                                         | `MountTable` (the content root is no longer an input)                                                |

The generations folder that DemoShell borrows `kRecordsFolder` for gets its own
constant, `kModelGenerationsFolder`.

ImportTool: `--record <path>` is the model's authored file; `--root` and
`--virtual-path` locate it through the mounts (`--mount` or `--mounts`).
`ReadModelRecord` and `MakeModelJob` in `ImportManifest.cpp` read the record at
the job identity. The README's record section is rewritten.

### Source mounts

`SourceMounts.h/.cpp` and `ImportManifest.cpp`:

- `MountKind::kPak` deleted; `ReadMountKind` refuses an unknown kind with
  `mount.kind_unknown` instead of silently making it `Source`.
- `mount.path_kind`: only a `Source` mount bound to a file.
- `MountState::kInvalid`, `Mount::findings`, `Mount::role`.
- `ResolveMountTable` reads library facts for bound `Cooked` mounts through
  `cooked::ReadCookedSummary` (`Cooker/Cooked/CookedContent.h`: loose root or
  pak, no asset loading) and applies the checks above. The dependency check
  needs the layers below, so it runs once the table is ordered: `Cooked` mounts
  are checked in priority order against the resolved view of the mounts below
  them.
- `MountedCookedSources` takes `Cooked` mounts from the table instead of only
  `cooked_context_roots`, and handles paks, which its comment already claims.
- PakTool's `ResolveSourceMountFolders` excludes `Invalid` mounts.

### PakTool and Pak

| Type                                                      | Change                                                                                              |
| --------------------------------------------------------- | --------------------------------------------------------------------------------------------------- |
| `PakBuildRequest`                                         | `dependency_catalogs` become `dependencies { catalog, textures }`; the catalog names the mount      |
| `RequestPreparation::ReadLayerPaks`                       | Reads the catalog and the browse index textures of each `--dependency-pak`                          |
| `PakPlanBuilder::CollectDependencies`                     | Per-dependency key and texture maps instead of one flat map                                         |
| `PakPlanBuilder::ValidateAssetReferences`, texture checks | Record each used key with its kind, type and providing library                                      |
| `PakPlanBuilder::BuildOutputCatalog`                      | Writes `mount` and the dependency records                                                           |
| `CliBuilder`                                              | `--embed-browse-index` deleted; `--library` is not needed: the library is the planned entries' root |
| `PakCatalogIo`, `oxygen.pak-catalog.schema.json`          | Sidecar JSON at the catalog's version; `layer` split into `base` and `dependency`                   |
| `PakManifestWriter`                                       | Writes dependency records                                                                           |
| `PakFileDumper`                                           | Prints the mount and requirements                                                                   |
| `README.md`, `paktool.md`                                 | Lower layers, options and dependencies rewritten                                                    |

`engine.pak` (`EngineContent/CMakeLists.txt`) and
`Examples/RenderScene/Tools/pak.ps1` drop `--embed-browse-index` and are
rebuilt.

### Player

The Player mounts on its first frame, as a remount does, and `RunRemount`
catches the refusal: `MountFailureCode` turns `DependencyRequirementError` into
`player.launch.dependency_missing`. The launch file needs nothing new for it:
the editor passes generation folders and pak files.

### Examples and tools

The Showcase mount is renamed `Showcase`; every hard-coded `Content` mount name
in the examples follows it: `DemoMain.cpp`, `VortexBasic/main_impl.cpp`,
`DemoShell` (`ContentVm`, `FileBrowserService`),
`RenderScene/Tools/{cook,play,pak}.ps1`, `internal/ExamplesTools.ps1`,
`internal/prepare_showcase.py`, `RuntimePaths.cpp`, `Showcase.cmake`,
`Generators/generate_city.py`, `Examples.json`, the Scripting and Cooker test
CMake lists that consume Showcase, and `tools/cmake/tests/test_showcase.py`.

`cook.ps1 -Check` re-implements the reference and identity rules in PowerShell;
that check is deleted, and `-Check` runs ImportTool's source analysis instead,
so the rules have one implementation.

DemoShell's scratch project gets its own writable `Source` mount `Scratch` in
the scratch folder; scratch imports are records in that mount
(`/Scratch/<name>/<file>.import.json`), never in the read-only examples mount.

## Testing

The plan applies three levels; each slice writes unit and functional tests only,
and the existing integration tests are fixed together in the last slice.

| Level       | Definition                                                                                                            |
| ----------- | --------------------------------------------------------------------------------------------------------------------- |
| Unit        | One type or function, in memory: `MockFileSystem`, fakes, byte buffers; no engine, process, cook, window or temp disk |
| Functional  | One module's public surface through its ports with fakes; one scenario per test                                       |
| Integration | Native engine, real cook or pak, real disk, interop, WinUI lanes                                                      |

Most engine cooker tests named `*_functional_test` write a temp folder and run
the real import service; they are integration by this definition. New engine
tests for this work are unit tests over pure functions and in-memory types:
reference resolution, schema validation, catalog encode and decode, requirement
checks over fake `IContentSource` layers, library facts over in-memory index and
pak bytes, and mount table resolution over an in-memory file system port.

**Single writers.** Every authored format gets one test writer per language,
which the tests use instead of inline JSON:

| Format                                                                                                                                    | Engine (`Cooker/test/Support/AuthoredFiles.h`)                                                                | Editor                                                                                                                 |
| ----------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------- |
| Material, texture, geometry, buffer container, collision shape, physics material, physics and scripting sidecars, input, scene descriptor | One builder per format, emitting current-contract JSON                                                        | `Oxygen.Managed.Assets.Testing` `AuthoredFiles` over the production writers                                            |
| Model record                                                                                                                              | `ModelRecord`                                                                                                 | `Oxygen.Editor.Models.Testing` (new kit) `ModelRecords`                                                                |
| Project, mounts, `.mounts.json`                                                                                                           | `TestPaths` gains cooked and library mounts                                                                   | `Oxygen.Editor.Projects.Testing` `TestProject` gains library mounts; the local `CreateManifestJson` copies are deleted |
| Loose root, pak                                                                                                                           | `LooseCookedRoot`, `CookedPak` (`Oxygen.Cooker.Testing`) with entries, browse index, library and requirements | `LooseCookedIndexFixture`, `PakFixture` with the same                                                                  |
| Editor scene document                                                                                                                     | n/a                                                                                                           | `Oxygen.Editor.Scenes` `testing/TestSceneDocuments` writes through `SceneFiles`                                        |

A builder writes the contract's current form, so a later format change edits one
builder per language. The three editor record writers
(`RelocationWorkspace.WriteModel`, `RetainedModelScenario`,
`ProducedSourceMetadataTests`) and the 16 hand-rolled record sites move to the
Models kit.

**Shared tables.** `VirtualPathCases.json` (references), `MountTableCases.json`
(library recipes) and a new `ModelImportRecordCases.json` (record path to
identity, `source` forms and their resolution) are each run by the engine and
the editor.

## Migration

A one-time Python script, `tooling/migrations/portable_references/`, kept
outside the product, typed and checked to the repository's Python bar. It
rewrites data only; no product code reads an old form. It runs per project,
libraries first, and writes a report of every file it rewrote and every
reference it could not resolve.

1. Resolve the project's mount table as its author meant it.
2. Respell every authored reference by R2, scene documents included (`asset:///`
   URIs become reference text).
3. Remove identity `virtual_path` fields; make buffer products relative.
4. Move each `Imports/<Mount>/<path>.import.json` to
   `<mount folder>/<path>.import.json`, remove `virtual_path`, respell `source`;
   delete `Imports/` and the derived copies under
   `.build/cook/*/inputs/Imports/`.
5. Rewrite `Project.oxy` to schema version 3; `Pak` mounts become `Cooked`.
6. Rewrite import manifests: drop model job `record`, rename mounts.

The script does this for project and mounts files, records, scenes, materials
and textures, which is what `Oxygen Projects` hold. The other descriptors and
the import manifests are still to do, where maintained content needs them.

Cases the script handles by rule, from the data:

| Case                                                                                  | Rule                                                                                                                                                                                                                 |
| ------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| An old editor sidecar (`SchemaVersion` field) already at a new record path (5 files)  | Deleted before the move: it is a retired format, not a record                                                                                                                                                        |
| Vortex `*.omat.json.import.json` legacy material sidecars (3)                         | Deleted: retired format                                                                                                                                                                                              |
| Instancing's record of `/BurgerPiz/Models/BurgerPiz.glb`, whose mount is a raw folder | The model is re-identified in Instancing's own mount (`/Content/BurgerPiz/BurgerPiz.glb`), its `source` names `/BurgerPiz/Models/BurgerPiz.glb`, and the one scene reference is rewritten; `source_identity` is kept |
| F1 Validation's two `asset:///.cooked/...` references                                 | Reported unresolved; fixed by hand to the authored script and input context                                                                                                                                          |
| Showcase sources under `SourceMedia/DCC`                                              | Become same-mount file references (`../SourceMedia/DCC/Lantern.glb`); the files stay                                                                                                                                 |

Showcase becomes a library project with mount `Showcase`; its 21 manifests, 11
records and the examples tooling follow the rename in the same change. BurgerPiz
stays a game: nothing mounts it.

## Studio example

`Examples/Studio` is a small editor workspace that exercises the scenarios no
existing project covers:

| Project              | Kind                              | Shows                                                                                                                          |
| -------------------- | --------------------------------- | ------------------------------------------------------------------------------------------------------------------------------ |
| `Libraries/Vehicles` | Library project, mount `Vehicles` | A model with a companion source, a material, an input source and a script                                                      |
| `Libraries/Props`    | Library project, mount `Props`    | Assets that reference `Vehicles` (L10)                                                                                         |
| `Games/Racer`        | Game                              | `Vehicles` as `Cooked` from its `.cooked`, `Props` as a pak, a `RawMedia`-style shared source mount with a per-game model (V1) |

Its README lists the steps that check L4, L5, L9, L10, S9, P4 to P7 and V1 by
hand in the editor; the integration slice automates the ones that run without a
window.

## Decisions

- **One anchor for every format: the referrer's parent folder.** Containers name
  their products like any other reference; no format needs its own rule.
- **Authored files store reference text, never `asset:///` URIs.** One grammar
  in every file; the URI form stays an in-memory and settings spelling of an
  absolute identity.
- **Input references end with `.oiact`.** It is the smallest rule that keeps
  local action names and makes relative references unambiguous.
- **One resolver per language.** Five engine resolvers and two refusal codes for
  the same rule were the debt that let the F1 failure say nothing about where it
  looked.
- **The engine never reads `.cooked`.** The publication format is the editor's;
  the engine receives generation folders, as it does today.
- **Every pak has a browse index and names its library.** A requirement needs
  the providing asset's root, and an optional index made that fact optional.
- **Requirements cover assets and textures.** The planner resolves both across
  layers; recording only assets would leave a removed library texture unchecked.
- **PakTool keeps one dependency input.** The editor names loose libraries
  before PakTool runs; PakTool cannot see them and needs no new option.
- **Records are found at their identity.** The few whole-project queries
  enumerate the mounts; no index folder exists to fall out of date.
- **Project schema version 3.** The `Pak` kind and records outside mounts are
  refused as version 2, like version 1 today, with no reader for either.
