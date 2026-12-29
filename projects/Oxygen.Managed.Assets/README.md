# Oxygen.Managed.Assets

Shared asset identities, authoring models and catalog queries for the editor.
Start with [catalogs](#catalogs), [authoring](#authoring) or
[cooked metadata](#cooked-metadata).

## Catalogs

`IAssetCatalog` provides scoped enumeration and change notifications. Providers
cover authoring files, loose cooked indexes and paks, including the engine's
`engine.pak`. The Content Explorer combines their records with project mount
order and cooking status.

```csharp
var scope = new AssetQueryScope(
    Roots: [AssetPath.Parse("/Content/Textures")],
    Traversal: AssetQueryTraversal.Descendants);
var results = await catalog.QueryAsync(new AssetQuery(scope, SearchText: "wood"));
```

Assets are identified by their virtual path (`AssetPath`), file type included:
`/Content/Materials/Wood.omat` for project content,
`/Engine/Generated/BasicShapes/Cube.ogeo` for engine content. Preserve these
identities when selecting, referencing or displaying assets.

## Authoring

`Authoring/Materials` and `Authoring/Textures` own the material and texture
descriptor models, `*.omat.json` and `*.otex.json`, with their readers and
writers. Both check a descriptor against the engine schema embedded in this
library and report problems by code (`MaterialSourceCodes`,
`TextureSourceCodes`); every editor module reads these formats through them.

An authored file's identity comes from its location, so every reader and writer
takes it: a reference resolves against it and is spelled from it through
`AssetPath`, and one that does not resolve is refused with its `vpath.*` code. A
file reference, such as a texture's `source`, becomes a file through
`IFileReferenceLocator`, which the project implements. An input mapping's action
is a reference when it ends with `.oiact`, and a local name otherwise.
`AssetFileTypes` also owns what follows from a file's type: a model's import
record maps to the model's identity (`Truck.fbx.import.json` is `Truck.fbx`), a
source's companions, and each format's reference fields, which a test compares
with the installed engine schemas.

`SchemaIssue` says what a schema refuses in a document: each refused value in
the validator's words, with what is around it apart, and without the rules that
did not have to hold. Every reader that reports a schema error gets it there.

`EngineSchemaSet` builds the engine schemas an assembly embeds with one
registry, so a schema's references to the shared name and reference definitions
resolve to the embedded copies; an assembly embeds every schema its schemas
reference. Scenes link to assets by URI only; this library has no asset object
model. Native source inspection, import, texture cooking and packaging are
coordinated by
[Oxygen.Editor.ContentPipeline](../Oxygen.Editor.ContentPipeline/README.md)
through the shared native tools.

Use the
[content pipeline LLD](../Oxygen.Editor/design/assets/content-pipeline.md) for
authoring and cooking workflows, and the engine's
[virtual path rules](../Oxygen.Engine/design/content/virtual-paths.md),
implemented for the editor by `Oxygen.Managed.Core`'s `VirtualPath`, for asset
naming. Binary runtime formats are owned by native Data and Content.

## Cooked metadata

[The loose index reader](src/Persistence/LooseCooked/README.md) and
[the pak reader](src/Persistence/Pak/README.md) supply catalog metadata without
launching a tool. They read the current native formats only; recook or repack
content when a format changes. `CookedAssetMetadata` names the asset's container
(a loose cooked root or a pak file); the descriptor file and its digest exist
only in a loose root. Catalog metadata preserves each asset's opaque native
reference-table locator and counts without interpreting the block.

Native Cooker owns binary production. Native Content and Inspector own complete
cooked-container integrity verification. Reading an index or a pak for display
does not verify its payload files or make the content ready for publication.
