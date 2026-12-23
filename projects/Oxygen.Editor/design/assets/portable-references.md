# Portable references in the editor

- **Purpose:** Which types of the editor carry the rules of portable references,
  and what the user does and sees.
- **Status:** Partly built. Asset packages (R11) are missing:
  [SH-01](../../plan/SH-01-portable-references.md),
  [#81](https://github.com/abdes/DroidNet/issues/81).
- **Reviewed:** Not yet

[Modules](#modules) · [User experience](#user-experience) ·
[Decisions](#decisions)

The rules (R1 to R11) and the scenarios are in the engine's
[portable references](../../../Oxygen.Engine/design/content/portable-references/README.md).
The contracts that both sides implement are in
[reference resolution](../../../Oxygen.Engine/design/content/portable-references/reference-resolution.md).
Paths are relative to `projects/`.

## Modules

### Oxygen.Managed.Core

- `AssetPath.TryResolveReference(anchor, text, rules, ...)` and
  `ToReference(anchor)` over `VirtualPath.ValidateSegment` for the canonical
  tail; the two `VirtualPathError` members with codes and messages.
- `AssetPathJsonConverter` stays the converter of absolute identities (settings,
  templates, manifests). Authored reference fields do not use it (see scene
  documents).
- `README.md`: References section; the stale `AssetUris` section is removed.

### Oxygen.Managed.Assets

| Type                                                                 | Change                                                                                                                                                                                                                |
| -------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `AssetFileType.IdentityField`                                        | Deleted                                                                                                                                                                                                               |
| `AssetFileTypes`                                                     | `.import.json` maps to the model identity (`ToIdentity("Truck.fbx.import.json") == "Truck.fbx"`); `SourcesOf(model)` returns the record; the companion rule (R5) is a type-table member, `CompanionsOf(file, source)` |
| `MaterialSourceReader/Writer`                                        | `Read(bytes, identity)`, `ToJson(material, identity)`; resolve and spell through `AssetPath`                                                                                                                          |
| `TextureSource`, reader, writer                                      | `VirtualPath` and `VirtualPathInvalid` deleted; images resolved through a `IFileReferenceLocator` port instead of `Path.IsPathRooted`                                                                                 |
| `InputActionReference`, input reader/writer                          | `.oiact` rule; identity parameter                                                                                                                                                                                     |
| `PakIndex`, `PakDocument`                                            | Catalog version 4: `Library`, `Dependencies`; typed format failure                                                                                                                                                    |
| `LooseCookedIndex`                                                   | `HasExternalScripts`, `Roots`                                                                                                                                                                                         |
| `LibraryFacts`                                                       | New: the managed twin of the engine's library facts, read from either reader                                                                                                                                          |
| `Publication/CookPublicationHead`, `CookPublicationDocument` readers | Moved here from ContentPipeline as read-only types, so Projects can resolve a `.cooked` binding; ContentPipeline keeps writing them                                                                                   |

`IFileReferenceLocator` is the port the asset readers need to turn a file
reference into a file; `ProjectContext` implements it. The readers stay free of
the project model.

### Oxygen.Editor.Projects

| Type                                               | Change                                                                                                                                                                                                  |
| -------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `MountKind`                                        | `Pak` deleted                                                                                                                                                                                           |
| `MountState`                                       | `Invalid`                                                                                                                                                                                               |
| `MountCodes`                                       | The five `mount.cooked_*` codes, `mount.kind_unknown`; `IsWarning` covers them                                                                                                                          |
| `ResolvedMount`                                    | `Role`, `Findings`, `Library` (facts), `Container` (`LooseRoot`, `Generation`, `Pak`)                                                                                                                   |
| `MountTableBuilder`                                | Binding target decides the container; library facts and checks; overlap of cooked folders; one mount-name rule                                                                                          |
| `ProjectMounts.Resolve`                            | Resolves `.cooked` bindings to the generation `head.json` selects for the mount's root                                                                                                                  |
| `ProjectContext`                                   | `LibraryMounts` = bound, valid `Cooked`; `LocateReference(referrer, text)` implements `IFileReferenceLocator` for every bound mount                                                                     |
| `ProjectAssetFiles`                                | `Find` over a pak or generation goes through the library facts, not `Root.Combine`; `SourceMountPathOf` and `LocateSourceMountPath` replaced by `LocateReference` and `ToFileReference(referrer, file)` |
| `CookedContentSourceKind`, `CookedContentOrdering` | `Pak` deleted; the order lists `ProjectOutput` and library mounts by name; the container comes from the binding                                                                                         |
| `ProjectCreationService`                           | A template may declare a library mount instead of `Content`: `Template.json` `Role: Library` names the mount after the project; a library template ships with the editor                                |
| `ProjectInfo.CurrentSchemaVersion`                 | 3: version 2 files fail with `UnsupportedProjectSchemaException`, as version 1 does; the migration writes version 3                                                                                     |

### Oxygen.Editor.Models

`ModelImportSettings` loses `RecordsFolder`, `PathFor`, `RelativePathFor`,
`ProjectRootOf` and `VirtualPath`. `Parse(bytes, identity)` and `ToBytes()`;
`Source` is a file reference, `ResolveSource(project)` goes through
`LocateReference`. `ModelImportRecords` is built from the `Source` mount
enumeration and indexes records by identity; `TryFindBySource` is replaced by
`TryFind(AssetPath identity)` and `RecordsNaming(source file)`, which returns
every record of a source.

The 28 production call sites of `TryFindBySource` and `ModelRecordLookup` move
to identity lookup. The ones that start from a file (a model document opened on
a record, a Content Explorer row) already hold the record path, so its identity
is `AssetFileTypes.ToIdentity` of the path.

### Oxygen.Editor.ContentPipeline

**Cook inputs.** A model's cook input is its record; `CookInputResolver`,
`HasProjectSource`, `CookRootRepair.IsRetired`, `CookPaths.ExistsExactly`,
`ImportedOutputs` and `ContentCookAssetKinds` find the authored file through
`AssetFileTypes.SourcesOf`, which returns the record for a model. The
project-relative cook path branch for records (`Imports/...`) is deleted;
`CookPaths` keeps it only for generated files under `.build`.

**Manifests.** `ContentImportManifestBuilder` writes model jobs with
`virtual_path` only; `ContentImportJob.Record` and its validator rule are
deleted. Manifests declare `Cooked` mounts with the resolved generation folder
or pak.

**Generated scene descriptors.** `SceneDescriptorGenerator` spells every
reference through `RelativeReference` against the descriptor's job identity, so
the engine applies `vpath.reference_self_absolute` without exceptions.

**Analysis diagnostics.** `CookSourceAnalyzer` resolves material texture
references against the material identity and reports the written text, the
resolved path and the file it looked up. A texture in a `Cooked` mount is
checked against that library's facts instead of being skipped.

**Reference check.** `ReferenceCheck.UnresolvedCode` resolves references into
`Cooked` mounts against the library's assets, so an asset removed from a library
is unresolved (`reference.unresolved`); it adds `reference.into_project_mount`
and the R2 refusals. `.build/references.json` version 2 entries are
`{file, property, written, resolved, code}`. `UnresolvedReference` carries the
written text, so Retarget can rewrite it.

**Relocation** (R8):

| Area                         | Change                                                                                                                                                                                                     |
| ---------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `AuthoredReferenceFormat`    | Reads references with the file's identity; rewrites by resolving, mapping and respelling with the file's new identity; no identity field                                                                   |
| `AuthoredReferenceIndex`     | Records are descriptors of their mount; `ImportSource` is the record plus its companions                                                                                                                   |
| `AssetRelocationPlanner`     | Companions follow (generalised from `AddTextureCompanions`); a move into a `Shared` mount adds the R3 closure; references into an own mount from shared content refuse with `reference.into_project_mount` |
| `AssetRelocationService`     | Copy and duplicate of models (new `source_identity`); delete recycles only companions no other asset names, never a source in another mount                                                                |
| `AssetRelocationTransaction` | `PruneEmptyRecordFolders` deleted                                                                                                                                                                          |
| `RelocationPaths`            | Writable mounts are bound `Source` mounts with their role; review texts name shared mounts (R9)                                                                                                            |
| `AssetRedirects`             | Kept: it replays this session's committed relocations to open documents, maps identities only, and is not the library redirect table R9 rejects                                                            |

**Asset packages** (R11): `AssetPackageExport`, `AssetPackageImport` and
`ReplaceWithLibrary` in `ContentPipeline/src/Packages/`, each planned with the
relocation planner's closure and committed through `AssetRelocationTransaction`
for Undo. The package root is the deepest folder holding the selection and its
closure; destinations keep every path below it. Export copies sources in other
mounts in as companions and respells them; Import package respells references
into its own mount relative. `oxygen.asset-package.schema.json` lives in
`Oxygen.Editor.Schemas` with the editor's other formats.

**Pak build.** `PakBuildService` runs PakTool through
`EngineContentPipelineToolLocator`, after the R10 check of the mount table
(`pak.dependency_not_pak`) and a cook of what changed, so a pak never ships a
stale cook. It packs the project's published cooked root with `--dependency-pak`
for each library pak, lowest first, and `engine.pak`.

### Oxygen.Editor.World and Oxygen.Editor.Scenes

Scene documents are read and written in one place: `SceneSerializer` in World,
since the cook reads scenes and Scenes depends on the cook. `SceneFiles` in
Scenes adds the explorer layout, and `SceneDocumentKind`, `SceneContent`,
`SourceApplication` and `ModelPreviewFiles` call it. Reading takes the scene's
identity and resolves every field of `SceneReferenceFields.All` and script asset
parameters into canonical `AssetPath`s before the typed model is built; writing
spells them back with `ToReference`. The in-memory scene keeps canonical
absolute paths, so nothing past the serializer changes. `AssetPathData.Require`
and the `SceneInstanceComponent.Source` docs follow.

### Assets and Content Explorer

| Area                                        | Change                                                                                                                                                                                     |
| ------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `AssetFeed`, `AssetEntry`                   | A model row is the record's identity; the record and companions are never rows; a raw source in a `Source` mount is a row with Import, even when a record elsewhere references it (V1, V4) |
| `AssetBrowserQuery`                         | "Not imported" means a raw source row                                                                                                                                                      |
| `AssetCatalog`                              | Library catalogs come from library facts for every valid `Cooked` mount, pak or loose                                                                                                      |
| `ContentMountKind`                          | `LocalLibrary` and `PakLibrary` merge into `Library`; `Invalid` presentation                                                                                                               |
| `CookedLibraryFolders`, pak tree            | Library assets are shown at their own virtual paths; nothing re-roots them under a typed name                                                                                              |
| `ContentMountsViewModel`, `ContentMountRow` | Add library replaces the typed-name add of libraries; libraries cannot be renamed                                                                                                          |
| `UnavailableMountTreeItemAdapter`           | A third state, `Invalid`, with the finding's message                                                                                                                                       |
| `AssetsViewModel`                           | Import from a raw source row; destination limited to own mounts; copy, duplicate and delete of models (E3 to E5)                                                                           |
| `TextureImport`, `TextureImportTarget`      | A source in a mount is referenced, not copied; the descriptor has no `virtual_path`                                                                                                        |

### Problems

`ProblemsViewModel` adds Retarget on `UnresolvedReferenceProblem`: the asset
picker filtered to the field's asset type, searching for the broken name's stem,
then one `RelocationEdit` that rewrites the written text with `ToReference`,
committed as an Undo step. A checkbox, on by default, lists the other unresolved
references with the same written text and includes them in that edit.

### Play and Live Preview

`PlaySession` writes the generation folder selected at launch for each `.cooked`
binding, which the table resolved. `MountsFileWatcher`, which already follows
`.mounts.json`, also watches the `head.json` of each `.cooked` binding; on a
change it resolves the table again and applies it as a mount change, so the
catalogs, the reference check and the preview follow in one transaction, and the
engine swaps the whole mount set through `PrepareMountsAsync` and
`CommitPreparedMounts`. A loose generation mounts even when one of its
requirements is unmet: the mount reports `mount.cooked_dependency_missing`, and
the rest of the content previews. A generation that would make a pak above it
`Invalid` is refused: the old one stays, and the finding is published as an
operation result.

## User experience

The new commands reuse the editor's existing dialogs and controls; the plan's UX
slice produces SVG mockups in the editor's style before any of them is built.

| Command              | Where                                                      | Flow                                                                                                                                                                                                                                                                                                                                       |
| -------------------- | ---------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| Add library          | Content Explorer, mounts dialog                            | Pick a `.pak`, a cooked folder or a library project's `.cooked`; the dialog shows the library name read from it, its dependencies and where it will be placed; a missing dependency warns, and the mount is added `Invalid`; Add writes the committed path, the default only for a file inside the project, or the placeholder and binding |
| Export package       | Content Explorer, on assets or folders of a writable mount | Review lists every asset with its destination under the chosen library folder, the sources copied in and the dependencies; Export writes the `.zip`                                                                                                                                                                                        |
| Import package       | Content Explorer of a library project                      | Pick the `.zip`; review lists every destination; refused with the reasons when any destination exists                                                                                                                                                                                                                                      |
| Replace with library | Content Explorer of the game                               | Pick the `.zip`; review shows the three lists of R11; Replace commits one Undo step                                                                                                                                                                                                                                                        |
| Retarget             | Problems, on an unresolved reference                       | Asset picker filtered to the field's type; a checked option includes the other references with the same text, in one Undo step                                                                                                                                                                                                             |
| Build pak            | Content Explorer, the Cook toolbar button                  | Refused with the list of loose library mounts, or asks for the output and version, cooks what changed, runs PakTool and shows its report in the Cooking panel                                                                                                                                                                              |

### Mockups

Drawn in the editor's dark theme, from the views they extend. Each mockup's
notes state its decisions and their reasons; open it to read them.

| Command              | Mockup                                                       | Extends                                                     |
| -------------------- | ------------------------------------------------------------ | ----------------------------------------------------------- |
| Add library          | [add-library](mockups/add-library.svg)                       | `ContentMountsView`, `MountPlacementView`                   |
| Package commands     | [asset-package-commands](mockups/asset-package-commands.svg) | `AssetsView` Import flyout, asset and folder context menus  |
| Export package       | [asset-package-export](mockups/asset-package-export.svg)     | Grouped list with the Problems panel's headers, in a dialog |
| Import package       | [asset-package-import](mockups/asset-package-import.svg)     | The same list                                               |
| Replace with library | [asset-package-replace](mockups/asset-package-replace.svg)   | The same list                                               |
| Retarget             | [problems-retarget](mockups/problems-retarget.svg)           | `ProblemsView` details, `AssetPicker`                       |
| Build pak            | [build-pak](mockups/build-pak.svg)                           | `AssetsView` Cook flyout, Cooking panel runs                |

## Decisions

- **Mockups before the new commands are built.** Add library, packages, Retarget
  and Build pak are new UI; the owner decided them on the [mockups](#mockups).
- **Adding a library with a missing dependency warns.** The mount is added
  `Invalid` and recovers when the library is added, so libraries can be added in
  any order.
- **A shared library is saved on this machine by default.** Its location is a
  machine fact; `Project.oxy` is the default only for a file inside the project.
- **Retarget offers every reference with the same text, checked.** One rename
  breaks them together, so one pick repairs them, with one Undo.
- **Build pak cooks first.** A pak of a stale cook would ship old content
  silently.
