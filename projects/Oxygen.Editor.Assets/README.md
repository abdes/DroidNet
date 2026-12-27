# Oxygen.Editor.Assets

The editor's live view of the open project's assets. It lists the assets of the
project, its mounted libraries and paks, and the engine content, one entry per
logical asset, each with its source, cook and preview state. Use it in any
editor feature that shows an asset, lets the user pick one, or must know what a
reference points to, as the content explorer, the inspectors and the material
editor do.

For asset file formats, file types and the catalog interfaces, use
[Oxygen.Managed.Assets](../Oxygen.Managed.Assets/README.md), which the editor
shares with the engine's tools.

## Use the feed

Take `IAssetFeed` from the project session's container. Subscribe to `Items`,
filter with an `AssetRule` for what your property accepts, then ask for a
refresh:

```csharp
// assets is the injected IAssetFeed; uiScheduler delivers on the UI thread.
subscription = assets.Items
    .ObserveOn(uiScheduler)
    .Subscribe(entries =>
        choices.Update(AssetRule.For(AssetKind.Texture).Apply(entries)));

await assets.RefreshAsync();
```

To look up a single reference:

```csharp
var entry = await assets.ResolveAsync(identity, cancellationToken);
```

- `Items` replays the latest list, which is empty until the first listing. It
  publishes on the thread that caused the change, often a background one, so
  switch to the UI thread yourself. Return quickly: the feed publishes while
  holding its lock.
- `RefreshAsync` completes when the published entries include every change the
  feed has been told about. It does not force a new scan when they are current.
  Await it before you rely on the list being complete.
- `ResolveAsync` returns a `Missing` entry for a reference that nothing
  provides, and `null` when the project's content changed while it was
  resolving.

## How it works

```mermaid
flowchart LR
  files[("Project, library<br/>and engine files")] --> catalog[AssetCatalog]
  catalog --> feed[AssetFeed]
  cook["Cook status<br/>and runs"] --> feed
  docs["Unsaved<br/>documents"] --> feed
  preview[Live preview] --> feed
  feed -->|Items| rule[AssetRule]
  rule --> ui([Pickers and views])
```

`AssetCatalog` watches the project's files and reads the cooked content of its
current cook publication. `AssetFeed` applies the identity rules once, so that a
source, its descriptor and its cooked output are one `AssetEntry`, then adds the
cook, document and preview state. It also follows the editor's own moves,
deletes and new files. You never have to tell it that something changed.

An entry is identified by its `AssetPath` and carries three separate states:

| Property              | Answers                                                                                   |
| --------------------- | ----------------------------------------------------------------------------------------- |
| `PrimaryState`        | What the asset is now: in a pak, source, descriptor, cooked only, missing, broken         |
| `DerivedState`        | Whether its published cooked output is current, stale or gone; can be `null`              |
| `RuntimeAvailability` | What the running preview has done with it; applies to materials, geometry and scenes only |

`RuntimeReason` says why the preview cannot show an asset. For the text of a
status, use `AssetStatusText`, so that every view words it the same way.

### Choose a rule

| Rule                        | Accepts                                                                 |
| --------------------------- | ----------------------------------------------------------------------- |
| `AssetRule.For(kind)`       | Usable assets of the kind; the editor cooks them when needed            |
| `AssetRule.ForCooked(kind)` | Only those with cooked output, for references the engine loads directly |

Neither offers a missing or broken asset, or one under `/Engine/Internal`. Pass
the property's current assignments to `Apply(entries, keeping)` to keep them in
the list even when they would not be offered.

## Register and implement ports

`AssetsSessionModule` registers the catalog and the feed, one of each per
project session. The composition root adds it in
[ProjectSessionModule](../Oxygen.Editor.Composition/src/Sessions/ProjectSessionModule.cs),
together with the modules that provide what the feed reads.

Other modules reach into it through two interfaces that it declares:

- `IAssetRuntimeStatusSource` reports what the preview has mounted, is loading
  or failed to apply. `Oxygen.Editor.LivePreview` implements it.
- `IAssetPublicationTarget` lets the code that accepts a cook publication show
  exactly that publication in the catalog.

## Build and test

`open.cmd` in this folder generates and opens a solution for the module. See
[building and testing managed code](../../rules/managed-code.md) for the
commands.

| Folder               | Holds                                                               |
| -------------------- | ------------------------------------------------------------------- |
| `src/`               | The module                                                          |
| `testing/`           | [Test kit](testing/README.md): ready-made entries for other modules |
| `tests/Unit/`        | Identity rules, feed composition, catalog and asset rules           |
| `tests/Integration/` | The feed over a real native import; needs the installed engine SDK  |
| `tests/Benchmarks/`  | Publishing a large project through the feed                         |

## Where to go next

- [Assets module design](../Oxygen.Editor/design/assets/assets-module.md):
  ownership, decisions, the publication seam and how changes reach the editor.
- [Asset identity](../Oxygen.Editor/design/assets/asset-identity.md):
  identities, references and collisions.
- [Content pipeline](../Oxygen.Editor.ContentPipeline/README.md): cooking,
  publications, relocation and asset creation.
- [Pickers](../Oxygen.Editor.Pickers/README.md): the shared asset picker.
- [Content explorer](../Oxygen.Editor.ContentExplorer/README.md): browsing
  assets.
