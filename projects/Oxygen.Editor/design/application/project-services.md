# Project Services LLD

Status: `ED-M07 review-ready`

Last Updated: 2026-10-30

## 1. Purpose

Define the V0.1 project service layer: project metadata, project validation,
project context, project settings, content roots, recent-project integration,
and project-level cook scope policy.

This LLD owns project facts and policy. It does not own Project Explorer UI,
workspace UI, content pipeline execution, engine mounts, or native interop.

## 2. PRD Traceability

| ID        | Coverage                                                                                            |
| --------- | --------------------------------------------------------------------------------------------------- |
| `REQ-002` | Project open/create services support Project Explorer workflows and invalid project classification. |
| `REQ-003` | Project state exposes enough persisted context for workspace restoration.                           |
| `REQ-017` | Project content roots and authoring mounts provide the source identity basis for assets.            |
| `REQ-018` | Project policy can identify descriptor/cooked roots for later pipeline milestones.                  |
| `REQ-019` | Project cook scope is defined as policy, not hardcoded in UI.                                       |
| `REQ-020` | Content Explorer can derive browsable roots from project content-root policy.                       |
| `REQ-021` | Asset references use project mount identity rather than cooked filesystem paths.                    |
| `REQ-022` | Project workflows return typed results to the caller.                                               |
| `REQ-024` | Project load/save failures expose useful diagnostics.                                               |
| `REQ-036` | Project content-root policy supports predictable browser navigation and creation targets.           |

## 3. Architecture Links

- `ARCHITECTURE.md` sections 5, 6, 7, 8, 13, 15.
- `DESIGN.md` sections 3, 4.1, 4.5, 5.4.
- `PROJECT_LAYOUT.md` ownership for `Oxygen.Editor.Projects`,
  `Oxygen.Editor.ProjectExplorer`, `Oxygen.Editor.ContentPipeline`,
  `Oxygen.Editor.Data`, `Oxygen.Editor.World`, and `Oxygen.Managed.Assets`.
- `project-workspace-shell.md` for activation workflow.
- `content-pipeline.md` for import/cook execution.
- `diagnostics-operation-results.md` for result and diagnostic contracts.

## 4. Current Baseline

Current project behavior is split across:

- `Oxygen.Editor.ProjectExplorer.ProjectExplorerService`: template copy, known
  locations, recent project enumeration, create/open entry points, Project
  Browser settings.
- `Oxygen.Editor.Projects.ProjectManagerService`: loads and saves `Project.oxy`
  and the project settings, and stages a project load that the session host
  accepts when it opens the project's session.
- `Oxygen.Editor.Projects.ProjectInfo`: persisted project metadata including
  stable `Id`, name, category, thumbnail, authoring mounts, and local folder
  mounts.
- `Oxygen.Editor.World.IProject` and `IProjectInfo`: shared project-domain
  abstractions consumed by world editor code.
- `Oxygen.Editor.Data.ProjectUsageService`: recent project records, last opened
  scene, and content explorer state.

Baseline strengths:

- Project identity is stable through a GUID.
- Project manifests already persist authoring mounts.
- A default `Content` authoring mount is created when missing.
- Recent project usage exists in persistent state.
- Unit tests already cover key `ProjectManagerService` project/scene load paths.
  They do not yet cover project creation, validation classification,
  recent-project stale-state classification, or active-context replacement.

Baseline gaps:

- Create/open/load APIs return `bool` or nullable objects and lose failure
  classification.
- `ProjectExplorerService` mixes UI-facing workflow orchestration with project
  service calls and recent/template usage updates.
- Project services persist no scenes: a scene is a document of the Scenes
  module's document kind, and the cook hears of its saved file like any other.
- Project settings are not clearly separated from global editor settings and
  Project Explorer settings.
- Content root validation does not yet produce a first-class project validation
  report.
- Project cook scope is implicit in current save/cook behavior.
- The open project is a project session (`IProjectSession`), which the session
  host (`IProjectSessionHost`) opens and closes; services of the session read
  its `Context` when they act.

## 5. Target Design

Project services expose a small set of durable project contracts. UI and
workspace modules call these contracts; they do not inspect project storage
directly for policy decisions.

```mermaid
flowchart TB
    UI[Project Explorer / Workspace]
    Workflow[Shell Activation Coordinator]
    ProjectServices[Oxygen.Editor.Projects]
    Data[Oxygen.Editor.Data]
    World[Oxygen.Editor.World]
    Pipeline[Oxygen.Editor.ContentPipeline]
    Runtime[Oxygen.Editor.Runtime]

    UI --> Workflow
    Workflow --> ProjectServices
    ProjectServices --> Data
    ProjectServices --> World
    Pipeline --> ProjectServices
    Runtime --> ProjectServices
```

Target invariants:

1. Project services are the only layer that creates or mutates the active
   project context.
2. Project services classify invalid project states and return typed results.
3. Project services own project policy, not project UI.
4. Project services may define cook scope, but content pipeline executes cook.
5. Project services do not call native interop.
6. A project can be validated without activating the workspace.
7. A loaded project has deterministic authoring roots and a deterministic cooked
   root policy.
8. The open project is the project session (`IProjectSession`): its `Context`,
   settings and lifetime. Services that depend on the project live in the
   session's scope and end with it; there is no global current project.
9. Content Explorer source roots, local roots, and derived cooked roots are
   exposed from `ProjectContext`/cook-scope policy, not guessed from current UI
   selection.

## 6. Ownership

| Owner                           | Responsibility                                                                                                           |
| ------------------------------- | ------------------------------------------------------------------------------------------------------------------------ |
| `Oxygen.Editor.Projects`        | project metadata, project validation, active project context, project settings, authoring/local roots, cook scope policy |
| `Oxygen.Editor.ProjectExplorer` | project discovery UX, create/open request UI, recent-project presentation                                                |
| `Oxygen.Editor.Data`            | persistent recent usage, per-project restoration hints, settings storage                                                 |
| `Oxygen.Editor.World`           | shared project and scene-domain abstractions consumed by authoring features                                              |
| `Oxygen.Editor.ContentPipeline` | descriptor generation, import/cook execution, cooked validation                                                          |
| `Oxygen.Editor.Runtime`         | engine lifecycle and cooked-root mounts based on project policy                                                          |

Service split:

- `IProjectSessionHost` opens a project's session, changes its content mounts
  (`ChangeContext`) and closes it; `IProjectSession` gives the session's
  `Context`, `Settings`, `Project` and `Lifetime`, and reports a mount change
  through `ContextChanged`.
- `IProjectManagerService` is project persistence only: project info, settings
  and staged project loads. It holds no open project.
- `EnsureDefaultAuthoringMounts` auto-healing is removed from validation paths.
  Invalid mounts must surface as `InvalidContentRoots` instead of being silently
  repaired; an unbound or missing mount is a warning, never a failure to open.

## 7. Data Contracts

### Project Manifest

Persisted as `Project.oxy` at project root.

V0.1 required fields:

- `SchemaVersion`: `3`.
- `Id`: non-empty GUID.
- `Name`: non-empty display name.
- `Category`: project category identity.
- `Thumbnail`: optional project-relative path.
- `Mounts`: the project's mounts (`ProjectMount`): a name, a kind (`Source`,
  `Cooked`) and a path relative to the project root, or none for a placeholder.
  Never an absolute path; `.mounts.json` files bind mounts per machine
  ([project layout](project-layout-and-templates.md#mount-bindings)).

Optional `DefaultSceneId : Guid?` is the stable configured scene identity,
persisted in the manifest and propagated through `ProjectContext`. Creation
reads the copied starter scene's serialized ID and records it as the default;
absent or unparseable IDs leave the default unset, never guessed.

Optional `Settings` holds the project's settings (`ProjectSettings`), shared by
everyone who opens the project. `CookOnChange` (default `true`) tells whether a
changed source file is cooked without being asked
([editor documents §5.3.2](../documents/editor-documents.md#532-cook-on-change)).
A manifest without `Settings`, or with `"Settings": null`, uses the defaults.
`IProjectManagerService.SaveProjectSettingsAsync` writes them into `Project.oxy`
against the version it read, keeping the rest of the manifest. Settings change
without reactivating the project: `IProjectSession.UpdateSettings` replaces
`IProjectSession.Settings` once they are saved and raises `SettingsChanged`; a
change of the content mounts keeps them. The Content Explorer's **Cook on
change** toggle edits `CookOnChange` through
`IAutomaticCookService.SetCookOnChangeAsync`.

Workspace startup honors an explicit activation scene request before the
configured default. The approved legacy recovery path may migrate a resolvable
`LastOpenedScene` once when no default exists, persisting the migrated identity.
Usage history never overrides an existing default. `ActiveScene` is only the
explicitly accepted editable graph, or null after retirement; it never infers a
scene from list order. An invalid/missing default must remain a visible,
recoverable configuration/load failure with explicit Open Scene available; it
must not silently load a discovered scene. The
[Scene Explorer](../scenes/scene-explorer.md#single-loaded-scene-and-switch-lifecycle)
says what happens when one scene replaces another.

Rules:

- `Mounts` must be explicit in project manifests created by the editor, and
  declare a `Source` mount.
- Missing `SchemaVersion` is invalid for V0.1 projects.
- Any schema version other than `3` returns `UnsupportedVersion`; an earlier
  manifest is migrated by editing its data.
- Missing or empty `Id` is invalid.
- Missing or empty `Name` is invalid.
- A mount the single validator refuses (`ProjectMounts.ValidateDeclarations` and
  the resolved table) is invalid, with its code.
- Missing project manifest is invalid.
- Project `Location` and `LastUsedOn` remain runtime/persistent-state facts and
  are not serialized into `Project.oxy`.

### Project Identity

Project identity is the manifest `Id`. Display name and path are mutable and
must not be used as stable identity.

### Project Validation Result

Classifies a project folder before activation.

Required fields:

- `ProjectLocation`.
- `OperationId`: correlation ID from the project activation operation.
- optional `ProjectId`.
- optional `ProjectName`.
- `State`: `Valid`, `Missing`, `NotAProject`, `InvalidManifest`,
  `UnsupportedVersion`, `Inaccessible`, or `InvalidContentRoots`.
- diagnostics list.
- normalized authoring mounts, when available.
- recovery hints.

Validation state rules:

- `Missing`: the requested project folder path does not exist.
- `Inaccessible`: the folder or manifest exists but cannot be read because of
  permissions, sharing violation, or equivalent access failure.
- `NotAProject`: the folder is readable but does not contain `Project.oxy`.
- `InvalidManifest`: `Project.oxy` is present but malformed, missing required
  fields, or contains invalid field values.
- `UnsupportedVersion`: `SchemaVersion` is present but is not `3`.
- `InvalidContentRoots`: the manifest is otherwise valid, but one or more
  authoring or local folder roots are missing, duplicated, malformed, outside
  the project root when they must be relative, or otherwise unusable.
- `Valid`: manifest and declared roots pass validation.

### Project Context

Created after successful activation.

Required fields:

- project identity.
- project manifest snapshot.
- project root path.
- the resolved mount table (`Mounts`): every declared or locally added mount
  with its kind, committed path, location on this machine, the file that bound
  it, its role and its state (`Bound`, `Unbound`, `Missing`, `Invalid`), and
  what resolving it found (`MountFindings`). `SourceMounts` are its bound source
  mounts, inside or outside the project folder; `LibraryMounts` its bound and
  valid cooked mounts; `CookedMounts` all of them; `DeclaredMounts` what
  `Project.oxy` commits; `AuthoredFolders` the project root and the source mount
  folders outside it.
- cooked root path policy.
- read-only snapshot projection needed by shell consumers, such as scene
  metadata available at activation time. This is not a live `IProject`
  reference.
- recent project usage identity, when known.

`ProjectInfo.Location` is a runtime project-context field. `LastUsedOn` belongs
to persistent usage state. Neither is serialized into `Project.oxy`.

A project session's `ContextChanged` reports only a change of its content
mounts, from the Mounts dialog, a Bind or Override, or a `.mounts.json` of the
hierarchy changed on disk, which the session's `MountsFileWatcher` resolves
again and applies as a mount change; opening another project replaces the
session. Scene-list, node, and component mutations do not go through the
session; they flow through document/world authoring channels.

### Project Content Root

Represents a mount of the resolved table (`ResolvedMount`).

Required fields:

- mount name and kind.
- scope: declared in `Project.oxy`, or added by a `.mounts.json` only.
- committed path, or none for a placeholder.
- location on this machine, when bound.
- origin: the committed path, a `.mounts.json` (and which file), or none.
- state: `Bound`, `Unbound` or `Missing`.

Path rules:

- committed paths are resolved against the project root and may leave it.
- `.mounts.json` paths are absolute; the project's own file binds and overrides,
  files above it only bind placeholders and add mounts.
- folders are compared canonically, links resolved; a cooked mount's binding
  decides how it is read.
- mount names compare ignoring case.
- display preserves the path casing stored in the manifest or selected by the
  user.
- authoring mounts are immutable through ED-M01 UI. Editable project content
  roots require a later project-settings command and validation workflow.

Project layout, default creation targets, derived roots, and template output
rules are owned by `project-layout-and-templates.md`. Project services expose
the manifest facts and validation results that let Content Explorer and Content
Pipeline apply those rules.

### Project Cook Scope

Policy object consumed by content pipeline.

V0.1 scope fields:

- project identity.
- project root.
- cooked output root.

Cook scope is scaffolded in ED-M01 so workspace/runtime activation can agree on
project cooked-root policy. Full selected roots, descriptor roots, scene/asset
selection, and pipeline execution are owned by `content-pipeline.md` in ED-M07.
Cook scope is a declarative input. It must not perform cooking.

The browser resolves physical output through a retained publication snapshot.
`ProjectCookScope` names the project only; every output path is derived from its
root through `ProjectOutputFolders`, and none maps asset identities to selected
generations. Catalog records and cooking status share the captured root bindings
described in content-pipeline section 16. Authored identities remain logical,
and browsing never cooks.

## 8. Commands, Services, Or Adapters

### Project Validation Service

Validates a project path without mutating active project state.

Required behavior:

- verify folder exists and is accessible.
- verify `Project.oxy` exists.
- parse project manifest.
- validate `SchemaVersion`, `Id`, `Name`, and mounts.
- classify failure without throwing to UI.

### Project Context Service

Creates and owns the active project context.

Required behavior:

- activate a validated project.
- clear or replace previous active project only after the new project loads.
- expose current project context as read-only outside project services.
- expose active-project changes through `IObservable<ProjectContext?>`.
- new subscribers immediately receive the current active context or `null`, then
  subsequent replacement/close notifications.
- support explicit close/unload in ED-M01 so workspace close can clear active
  state deterministically.

### Project Creation Service

Creates a new project from a template.

Required behavior:

- validate destination before writing.
- copy template payload.
- create a complete V0.1 manifest with new `Id`, `Name`, and explicit authoring
  mounts.
- validate the created project before activation.
- clean up only files it created if creation fails before activation.

### Recent Project Adapter

Owns integration with `Oxygen.Editor.Data.ProjectUsageService`.

Required behavior:

- is called by the Shell Activation Coordinator after activation succeeds.
- update recent project only after project activation succeeds.
- preserve last opened scene and content explorer state.
- classify stale recent projects during enumeration.
- keep stale entries visible until the user dismisses/removes them or a visible
  result explains their removal.

### Project Cook Scope Provider

Owns project policy for content pipeline inputs.

ED-M01 scope:

- expose project roots and default `.cooked` location as policy.
- do not execute cook.

ED-M07 scope:

- full cook scope details and content pipeline handoff.

### Content Explorer Root Adapter

ED-M06 may introduce a small adapter in `Oxygen.Editor.ContentExplorer`, not in
`Oxygen.Editor.Projects`, that projects `ProjectContext` into browser roots:

```csharp
public sealed record ContentBrowserRoot(
    string MountName,
    string VirtualRoot,
    string DisplayName,
    string BackingPath,
    ContentBrowserRootKind Kind,
    bool Exists,
    bool IsAuthoringTarget);

public enum ContentBrowserRootKind
{
    ProjectRoot,
    Authoring,
    Local,
    DerivedCooked,
    DerivedImported,
    DerivedBuild,
}
```

The adapter is a view/workflow projection. Project services remain the source of
project facts and do not depend on this type.

## 9. UI Surfaces

Project services own no UI.

Consumers are described by their owning LLDs:

- Project Explorer and workspace activation: `project-workspace-shell.md`.
- Settings UI: `settings-architecture.md`.
- Content Explorer and asset identity: `content-explorer-asset-identity.md`.

Project services must return enough structured data for UI consumers to render
states without parsing exception messages.

## 10. Persistence And Round Trip

### Project Manifest Round Trip

Loading and saving `Project.oxy` must preserve:

- schema version.
- project `Id`.
- project `Name`.
- category.
- thumbnail.
- source and cooked mounts.

The V0.1 editor owns the manifest it writes. Unknown fields are not part of the
V0.1 contract. If future schema evolution requires extensions, the project
manifest schema must make that explicit.

### Persistent State Round Trip

Persistent editor state stores:

- recent project usage.
- times opened.
- last used date.
- last opened scene.
- content explorer state.
- later, workspace layout state where applicable.

Persistent state must not become the source of truth for project manifest
fields.

### Content Roots

Authoring mounts are project facts. Output folders are the layout's rule
([project layout](project-layout-and-templates.md#output-folders)):

- the publication model lives in `<ProjectRoot>/.cooked`, the working files in
  `<ProjectRoot>/.build`, each with one definition in `ProjectOutputFolders`.
- content payload root and index structure are owned by content pipeline and
  asset primitives.

## 11. Live Sync / Cook / Runtime Behavior

Project services provide facts to runtime and pipeline services:

- `ProjectContext` provides project identity, project root, the resolved mount
  table, and cooked-root policy to workspace/runtime consumers.
- `ProjectCookScope` provides the minimal ED-M01 cook-scope record: project
  identity, project root, and cooked output root.
- Content Explorer consumes the same facts to label authoring roots and derived
  roots consistently.

Project services do not:

- start the engine.
- mount cooked roots.
- import assets.
- write cooked indexes.
- call native interop.

The scene-save cook side effect is outside the project-service contract. New
project-service work must not expand it. Content pipeline work owns the
replacement.

## 12. Operation Results And Diagnostics

Project service operations return typed operation results or project-specific
result records that can be adapted to operation results.

ED-M01 active result domains:

- `ProjectValidation`.
- `ProjectPersistence`.
- `ProjectTemplate`.
- `ProjectUsage`.
- `ProjectContentRoots`.

Reserved result domain:

- `ProjectSettings` for ED-M04 project-scoped settings work.

Required diagnostics:

- path involved.
- manifest file path, when relevant.
- exception type and message for technical details.
- user-facing summary.
- recovery hint, where known.

Examples:

- missing project folder: "Project folder no longer exists."
- missing manifest: "The selected folder is not an Oxygen project."
- malformed manifest: "Project.oxy is invalid."
- inaccessible path: "The editor cannot access this project folder."
- template copy failure: "Project creation failed while copying template files."

## 13. Dependency Rules

Allowed:

- `Oxygen.Editor.ProjectExplorer` may depend on project services contracts.
- `Oxygen.Editor.WorldEditor` may consume current project context.
- `Oxygen.Editor.ContentPipeline` may consume project cook scope policy.
- `Oxygen.Editor.Runtime` may consume project cooked-root policy.
- `Oxygen.Editor.Projects` may depend on `Oxygen.Editor.Data` for project
  persistent state and `Oxygen.Editor.World` for project domain abstractions.

Forbidden:

- `Oxygen.Editor.Projects` must not depend on Project Explorer UI.
- `Oxygen.Editor.Projects` must not depend on WorldEditor UI.
- `Oxygen.Editor.Projects` must not depend on native interop.
- `Oxygen.Editor.Projects` must not depend on `Oxygen.Editor.ContentPipeline`.
- `Oxygen.Editor.Projects` must not execute content pipeline operations as new
  behavior.
- Project services must not read WinUI controls, routes, or window objects.

## 14. Validation Gates

ED-M01 project services are complete when:

- valid `Project.oxy` validates without activating workspace.
- missing folder is classified as missing.
- folder without `Project.oxy` is classified as not a project.
- malformed `Project.oxy` is classified as invalid manifest.
- unsupported `SchemaVersion` is classified as unsupported version.
- missing authoring mounts are classified as invalid for V0.1 projects.
- missing or inaccessible authoring roots are classified as invalid content
  roots.
- project activation sets active project only after validation/load succeeds.
- failed activation leaves previous active project unchanged.
- recent project usage updates only after successful activation.
- Project Explorer can show failure reason without parsing logs.
- project services expose project root and authoring roots for workspace
  activation.
- Content Explorer and the project asset catalog read the project from the
  project session, not from `IProjectManagerService`.

ED-M06 project-service gates:

- Content Explorer root adapter derives source, library, unavailable and output
  folder nodes from `ProjectContext` and `ProjectCookScopeProvider`.
- browser and template workflows consume layout rules from
  `project-layout-and-templates.md` instead of defining local folder policy.
- missing/inaccessible content roots surface as `ProjectContentRoots`
  diagnostics; browser code does not silently reinterpret them as empty folders.

ED-M07 project-service gates:

- content pipeline resolves cook inputs through the resolved mount table and
  builds output paths through `ProjectOutputFolders`; it does not hardcode
  project folders.
- `ProjectCookScopeProvider` remains a policy provider only. It never invokes
  import, cook, inspect, validation, or runtime mount operations.
- project services do not persist cooked paths, generated descriptor paths, or
  import manifest paths into `Project.oxy`.
- content pipeline can construct `ContentCookScope` for current-scene,
  asset/folder, and project cook from project-service facts without depending on
  Project Explorer or WinUI.

Straightforward unit tests should cover:

- `ProjectValidationService`: valid manifest, missing folder, missing manifest,
  malformed manifest, unsupported version, invalid content roots.
- `ProjectContextService`: active-project replacement semantics, close/unload,
  and `IObservable<ProjectContext?>` change notification.
- `RecentProjectAdapter`: update ordering and stale project classification.
- `ProjectCookScopeProvider`: project root and cooked output root policy.

## 15. Open Issues

- Exact visual treatment for stale recent-project rows is owned by
  `project-workspace-shell.md` and Project Explorer UI. Project services keep
  the classification stable and do not remove stale entries implicitly.

## 16. V0.1 Policy Boundary

ProjectCookScope contains project identity/root/cooked-root facts derived from
manifest mounts. V0.1 has no generic project settings panel or project renderer
preset. Scene render intent and transient FPS/logging use their existing owners.
ContentPipeline executes all cook/import/publication work; Projects cannot own
that orchestration. Normal default project creation/authoring needs no manual
manifest repair. Mounts follow the accepted layout validation rules; a mount
bound by `.mounts.json` is a dependency each machine binds itself.

Saved file plumbing consumes immutable serialized snapshots from the authoring
owner, coordinates per-destination writes, and preserves last valid source per
documents-and-commands section 16. It does not infer scene revisions or
authoring policy from runtime completion. ED-M07A qualifies integrity; ED-M07B
consumes the project facts for safe publication and matched-build qualification.
