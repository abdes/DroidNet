# Scripting pipelines

**Status:** Implemented

**Last updated:** 2026-12-10

**Parent:**
[importing content](../../../../../design/content/importing/README.md)

Two pipelines cook scripting content:

- **ScriptAssetImportPipeline** cooks one script source into a script asset: its
  descriptor, its declared parameters and, when embedded or compiled, its
  payload rows in the cooked root's script tables.
- **ScriptingSidecarImportPipeline** applies a scripting sidecar to a cooked
  scene: it gives nodes script slots with parameter values, and changes the
  parameters of slots inside instanced scenes. The result lives in the scene
  descriptor only.

A scene that is cooked again keeps the scripts its sidecar gave it
(`SceneScripts`), so a model re-import does not need its sidecar re-applied.

## Script assets

`ScriptAssetImportJob` reads the source file and submits one work item.

### Steps

1. Validate the request: the import kind is a script asset, and a compile
   request has a compiler (`script.asset.compiler_unavailable`).
2. Place the asset: its virtual path and descriptor path come from the request,
   its key from the virtual path, its name from the source file's stem.
3. Analyze the declarations. The parameters a script declares come from the
   source, by static analysis (`oxygen.param.*`), never from a manifest. An
   analysis error fails the cook as `script.<analyzer code>`.
4. Compile when asked. Empty bytecode is `script.asset.compile_failed`.
5. Store the source: embedded as a row of the script tables, or external as the
   source's mount path, `/<Mount>/<path>`. A source outside every mount cannot
   be external (`script.asset.external_source_unmounted`).
6. Store the bytecode, when compiled, as a row of the script tables. Bytecode is
   always embedded.
7. Emit the descriptor.

### Options

| Option            | Values                 | Default    |
| ----------------- | ---------------------- | ---------- |
| `compile_scripts` | true, false            | false      |
| `compile_mode`    | `debug`, `optimized`   | `debug`    |
| `script_storage`  | `embedded`, `external` | `embedded` |

### Script tables

Embedded payloads live in a pair of files in the cooked root:
`Resources/scripts.table` holds one `ScriptResourceDesc` per payload, and
`Resources/scripts.data` holds the payload bytes. Row 0 is reserved and empty,
so a payload's index is never 0.

Each import that adds a payload holds the cooked root's script table lock, reads
both files whole, appends its row and bytes, and publishes both files again. It
writes `scripts.data` first, then `scripts.table`:

- An interrupted write leaves either the old pair, or new data whose prefix is
  the old data under the old table. Both are whole.
- Data without a table is what an interrupted first write leaves. Nothing
  indexes it, and the next import writes the pair anew.
- A table without its data is damage: the rows it lists have no bytes. The
  import fails with `script.asset.scripts_pair_mismatch`.

Both files are registered with the cooked root's index.

### Descriptor

The descriptor is a `ScriptAssetDesc`, then one `ScriptParamRecord` per declared
parameter, then the descriptor's string table, which holds the parameter keys,
string defaults and the external source path. The runtime script loader
(`Content/Loaders/ScriptLoader`) is the one reader of this format; the cooker
reads declarations back through it.

## Scripting sidecars

`ScriptingSidecarImportJob` reads the sidecar from the request's inline JSON or
from its source file.

### Document

The schema is `Import/Internal/Schemas/oxygen.scripting-sidecar.schema.json`. A
bare array of bindings is read as `{ "bindings": [...] }`.

- `bindings`: each row gives the node `node_index` the slot `slot_id` (a UUID),
  running `script_virtual_path`, with an optional `execution_order` and
  `params`.
- `instance_bindings`: each row changes `params` of the slot `slot_id` of the
  node `node_path` names below the instance root `node_index`. `node_path` lists
  node IDs, one per level of nesting.
- A parameter is `{ key, type, value }`. Types: `bool`, `int32`, `float`,
  `string`, `vec2`, `vec3`, `vec4`, `asset` (a reference) and `node`
  (`{ "node": <index>, "path": [...] }`, where `path` names a node inside the
  instance rooted at `node`).

A float that does not fit a float, a duplicate key, or two rows for the same
node and slot are refused while the document is read.

### Steps

1. Read and validate the document.
2. Mount the request's cooked root and its context roots, and lock the target
   scene's descriptor until the patched scene is registered (see
   [Two jobs change one scene](../../../../../design/content/importing/publishing-results.md#two-jobs-change-one-scene)).
3. Find the target scene: an in-flight scene of the same import first, then a
   mounted context root, then the scene the cohort of the cooked root would
   commit, which holds the edits of the cohort's other jobs.
4. Read the declarations of every script the rows bind, and of the scripts of
   the slots of every instanced scene, through the runtime script loader.
5. Build the scripts, row by row:
   - The node index must be in the scene, and the script reference must name a
     mounted script asset.
   - The script's declarations must be readable
     (`script.sidecar.script_declarations_unreadable`).
   - Each parameter must be declared (`script.sidecar.param_undeclared`), with
     the declared type (`script.sidecar.param_type_mismatch`). An asset value
     must name an asset of the declared kind. A node value must be a node of the
     scene; with a path, the node must be an instance root.
6. Merge: a node the sidecar names has its slots replaced; other nodes keep
   theirs. Changes of the instance roots the sidecar names are replaced; other
   changes are kept.
7. Check each instance change by composing the instanced scene with it, as an
   instantiation does:

   | Outcome                                        | Result                                                                       |
   | ---------------------------------------------- | ---------------------------------------------------------------------------- |
   | The value's kind differs from the slot's       | error `script.sidecar.instance_override_invalid`                             |
   | No such node or slot                           | warning `script.sidecar.instance_override_unresolved`; the change is dropped |
   | An instanced scene is not mounted              | warning `script.sidecar.instance_scene_unavailable`; kept                    |
   | An instanced scene cannot be read              | error `scene.descriptor.instance_unreadable`                                 |
   | The instanced scenes form a cycle              | error `scene.descriptor.instance_cycle`                                      |
   | The slot's script is not mounted               | warning `script.sidecar.instance_script_unavailable`; kept                   |
   | The slot's script cannot be read               | error `script.sidecar.script_declarations_unreadable`                        |
   | The change is not declared, or of another type | error, as for a binding row                                                  |

8. Patch the scene descriptor and emit it. The scene's references drop the
   script and asset keys only its old scripts named, and gain those its new
   scripts name.

Any error leaves the scene as it was. It does not undo script assets that the
same run has already cooked: each request is committed on its own. Two in-flight
scenes with the target's virtual path are an error, never a choice.

### Result

Everything the sidecar gives lives in the scene descriptor:

- the `kScripting` component table: per scripted node, its range of slots;
- the script slot table: per slot, its ID, script key, execution order and range
  of parameters;
- the parameter records, after the slots; string values and keys join the
  scene's string table;
- the `kScriptParamOverride` component table: the instance changes, sorted by
  node, path, slot and key;
- the node path tables, rewritten to hold only the paths still referenced.

## Scene recooks

A scene that is cooked again replaces the descriptor its cooked root lists.
Before it is emitted, `KeepListedSceneScripts` carries the listed scene's
scripts into the new descriptor. The listed scene is the one the cohort would
commit, read under the scene's descriptor lock, so a sidecar of the same cohort
is kept:

- Nodes match by node ID, not by index. A node the new scene scripts itself
  keeps its own slots.
- The slots of a node that is gone are dropped, with the warning
  `scene.scripts.node_missing`.
- A node value naming a node that is gone, or naming a node by path below a node
  that no longer roots an instance, is unset, with the warning
  `scene.scripts.node_value_missing`.
- An instance change whose node is gone, or no longer roots an instance, is
  dropped, with the warning `scene.scripts.change_node_missing`.

When the listed scene cannot be read, the cook fails with
`scene.scripts.carry_failed` rather than dropping its scripts.

## Decisions

- One encoder (`data::EncodeScript`) writes the script descriptor, for the cook
  and for PakTool's sealing, and the runtime script loader reads it. The sidecar
  reads declarations through the loader, never with a copy of the layout.
- A sidecar checks what the mounted content lets it check, and leaves the rest
  to instantiation with a warning: a missing scene or script can be cooked
  later. Content that is there but cannot be read is an error, since no later
  cook makes it readable.
- `scripts.data` is published before `scripts.table`, so every interruption
  leaves a pair the next import can read or rewrite.
