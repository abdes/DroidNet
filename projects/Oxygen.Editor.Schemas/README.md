# Oxygen.Editor.Schemas

Shared property identities, descriptors, edit snapshots, bindings, and schema
overlay utilities for editor authoring features.

## Schema ownership

Engine JSON schemas define the field set, types, and validation constraints.
Sibling editor overlays add presentation metadata in `x-editor-*` annotations.
The editor consumes those engine schemas rather than maintaining a second copy
of their constraints.

| File                   | Owner  | Purpose                                                |
| ---------------------- | ------ | ------------------------------------------------------ |
| `*.schema.json`        | Engine | Authored fields, types, constraints.                   |
| `*.editor.schema.json` | Editor | Labels, groups, widget choices, and other annotations. |

[EditorSchemaCatalog](src/EditorSchemaCatalog.cs) loads and evaluates schemas.
[EditorSchemaOverlay](src/EditorSchemaOverlay.cs) extracts annotations, lints
the annotation namespace, and checks coverage of engine authoring paths. The
[project file](src/Oxygen.Editor.Schemas.csproj) copies schemas from the
installed engine SDK into the editor output instead of duplicating them in
source control, and the overlays in [src/Schemas](src/Schemas) beside them.
Cooked binary serialization remains owned by the engine cooker.

[EditorSchemaOverlayTests](tests/EditorSchemaOverlayTests.cs) checks repository
overlays for permitted keywords, sibling schema references and authoring
coverage. Material validation also checks agreement between engine and merged
schemas. These checks protect the engine's validation authority while allowing
editor-specific presentation.

## Scene components generator

[Generators](Generators/README.md) holds `SceneComponentsGenerator`, which
generates the editor's scene component kinds, typed property ids and engine wire
vocabulary from the engine's scene components schema.

## Shared editing mechanisms

| Type                    | Responsibility                                                      |
| ----------------------- | ------------------------------------------------------------------- |
| `PropertyId<T>`         | Typed property identity.                                            |
| `PropertyDescriptor<T>` | Model reader/writer, validator, annotation, and engine command key. |
| `PropertyEdit`          | Descriptor-addressed value map.                                     |
| `PropertyApply`         | Shared apply path for forward edits and history restoration.        |
| `PropertyBinding<T>`    | Multi-selection values, including mixed-value state.                |

[PropertyApply](src/PropertyApply.cs) writes the values of an edit to one target
through its descriptors. It knows no world model and no C++/CLI facade. The same
call writes a new edit and restores the values that an earlier one replaced, so
undo never takes another path than the edit.

[PropertyWrites](../Oxygen.Editor.Scenes/src/Edits/Properties/PropertyWrites.cs)
captures, for each target, exactly the values that its writes replaced. A
continuous edit, such as a drag, is a
[gesture](../Oxygen.Editor.Scenes/src/Authoring/SceneGesture.cs) of the scene:
it previews many times and records once.

## Feature integration and limits

The feature command layer owns validation orchestration, history registration,
dirty state, operation results, and concrete runtime adapters. A descriptor or a
call to `PropertyApply` alone does not supply those integrations.

The scene edits of `Oxygen.Editor.Scenes`
([property writes](../Oxygen.Editor.Scenes/src/Edits/Properties/PropertyWrites.cs))
apply property values through `PropertyApply`, and record them into the scene
document's history. Material edits do the same for the material document,
through
[MaterialEdits](../Oxygen.Editor.Materials/src/Documents/MaterialEdits.cs).

[SceneGestureTests](../Oxygen.Editor.Scenes/tests/Authoring/SceneGestureTests.cs)
covers a property edit that previews many times and records once, its refusals,
invalid previews and no-op commits.
[PropertyPipelineContractTests](tests/PropertyPipelineContractTests.cs) covers
the shared mechanisms. This documents test coverage in source, not a current
execution result.

## Design and dependencies

- [Property pipeline LLD](../Oxygen.Editor/design/scenes/property-pipeline.md).
- [Documents and commands LLD](../Oxygen.Editor/design/documents/documents-and-commands.md).
- [Implementation status](../Oxygen.Editor/plan/IMPLEMENTATION_STATUS.md).
- `JsonSchema.Net` provides schema evaluation; package versions are centrally
  managed.
