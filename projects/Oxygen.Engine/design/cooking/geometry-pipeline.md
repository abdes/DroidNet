# Geometry pipeline

Read [surface provenance](#surface-provenance) and
[buffer ownership](#buffer-ownership) for source and cooked identity rules.

## Buffer ownership

Vertex, index and skinning buffer indices belong to the geometry's own cooked
root. Geometry descriptors may reference existing `.obuf` sidecars in that root;
foreign-root sidecars are rejected with `geometry.buffer.foreign_root`. Copying
their numeric indices would address unrelated buffers in the destination.

Reuse another mount's geometry asset when sharing a complete mesh. To create new
geometry from external source data, import its raw buffers into the destination
root. Ordinary glTF/FBX import and references to another mount's geometry retain
these workflows. Cross-root raw-buffer borrowing is not an authoring capability.

## Surface provenance

Adapters preserve source declarations independently of default material keys.
Mesh optimization may combine ranges of the same declaration; equal material
keys cannot merge distinct declarations. glTF primitives using the same material
index share a declaration; distinct material indices remain distinct even when
their payloads match. Unassigned primitives use a separate default declaration.
FBX retains its mesh-local declarations before resolving global material
references.

A surface is known by its declaration key, which `AllocateSurfaces` derives from
the source material of its slot: the material's name (`Paint`), a name that
repeats in one mesh numbered in slot order (`Paint[2]`), `#unnamed[n]` for a
material without a name, by its place among those, and `#unassigned` for no
material. It is the source's own name, never the cooked one. Geometry and
material contents take no part in it, so editing vertices or polygons, changing
a material's parameters and reordering slots or materials keep every SurfaceId.

- A key the recorded provenance holds for the geometry keeps its ID.
- If exactly one key vanished and exactly one appeared in the geometry, the new
  one is a rename and keeps the ID, as a DCC's cleanup of `Material.001` to
  `Paint` needs.
- Any other new key derives its ID from the source identity, the geometry's
  anchor and the key, so a removed name that returns has the ID it had. If a
  surface of the geometry holds that ID, because it was renamed from that name,
  the new one derives another.

Each change is reported as `import.surfaces_changed` (info). A key that vanished
also warns where something still names its surface:
`import.setting_target_missing` for `geometry_defaults` and
`scene.descriptor.surface_invalid` for a scene descriptor.

Limits: two slots renamed in one import get new IDs, since nothing says which is
which. A surface renamed from a name that later returns keeps the ID, so that
name gets another. A renamed mesh is another geometry anchor, and an unnamed
mesh `mesh_<ordinal>` follows file order, so either gets new IDs. Two materials
of one name swap IDs when their order in the mesh swaps.

The model import record owns provenance. Cooking returns candidate provenance to
the publication owner and never overwrites source settings itself. The owner
commits provenance and compatible geometry/scene outputs together. Runtime
geometry stores SurfaceIds and bindings, not declaration keys.

The built-in catalog's surface inventory describes its authored `asset_uri` and
the exact native runtime geometry. Its separate `virtual_path` and descriptor
describe the cooked contribution. Both preserve the same semantic SurfaceIds;
scene cooking resolves them against the contribution and records its current
layout revision. Live edits validate the authored geometry's own revision.

UE5.7 reference: `Engine/Classes/Engine/StaticMesh.h` separates imported slot
names from material objects; `UnrealEd/Private/Fbx/FbxStaticMeshImport.cpp`
restores imported assignments by name. Oxygen retains opaque identity because
duplicate names are valid and must remain independently editable.

**Status:** Complete Design (Phase 5) **Date:** 2026-01-15 **Parent:**
[importing content](importing/README.md)

---

## Overview

This document specifies the **GeometryPipeline** used by async imports to
finalize geometry _descriptors_ produced by the mesh build stage. The heavy mesh
cooking (vertex/index expansion, attribute policy application, tangent and
normal generation, and creation of buffer payloads and descriptor content) is
performed by the **MeshBuildPipeline**. The `GeometryPipeline` is a
descriptor-finalization stage that binds the buffers once all their indices are
known and encodes the descriptor. It does not hash the descriptor;
`AssetEmitter` records the header `content_hash` when it emits it.

Core properties:

- **Descriptor finalizer**: binds the buffers of a `data::GeometryContent`,
  collects its references and encodes it with `data::EncodeGeometry`, the one
  place that lays out a geometry.
- **No I/O**: does not write files or emit buffers – it produces finalized
  descriptor bytes; `BufferEmitter` / `AssetEmitter` still perform writes.
- **Job-scoped**: created per job and started in the job’s child nursery.
- **Synchronous**: finalization only binds and encodes; it uses no
  `co::ThreadPool` and has no hash step.
- **Strict failure policy**: finalization failures surface as explicit
  diagnostics; no silent fallbacks are performed.
- **Planner‑gated**: the planner submits finalization work only after buffer
  indices (bindings) and resolved material keys are available.

---

## Alignment With Current Architecture

The concurrency and lifetime model of all pipelines is defined in
[import jobs](importing/import-jobs.md).

### Pipeline vs Emitter Responsibilities

- **MeshBuildPipeline**: performs CPU-bound mesh cooking. It produces cooked
  buffer payloads and the content of the geometry descriptor, without its
  buffers, plus the scene surface of each submesh.
- **WorkDispatcher**: sets the material key of each submesh of the content from
  its surface.
- **GeometryPipeline**: finalizes the geometry descriptor by binding its buffers
  and encoding it.
- **BufferEmitter**: assigns stable buffer indices, writes `buffers.data` and
  `buffers.table`, and makes the binding indices available for finalization.
- **AssetEmitter**: writes `.ogeo` geometry descriptor files using the finalized
  descriptor bytes produced by `GeometryPipeline`, and records the descriptor
  `header.content_hash` (`data::StampDescriptorHash`) in them.

---

## Data Model

### Static node-transform baking (implemented and test-validated, 2026-09-15)

`coordinate.bake_transforms_into_meshes` applies an eligible static mesh node's
**local** transform to its geometry and resets that node's local transform to
identity. The parent hierarchy is retained. Baking is deferred with a diagnostic
for nodes whose transform carries attachment, camera/light, animation, skinning,
morph, or other deformation semantics, and for non-invertible transforms.

Both glTF and FBX adapters must use a common deterministic variant plan for mesh
work emission and scene geometry-key assignment. A source mesh may produce an
unbaked variant and several baked variants. Equal local transforms with equal
material bindings share a variant; distinct transforms produce distinct
variants. The first referencing source-node ordinal names a baked variant using
`<mesh>__baked_<ordinal>` before the normal naming service resolves collisions.
The unbaked variant retains the source mesh name; additional material-binding
variants use `<mesh>__material_<ordinal>`. Output order is source-mesh order,
then first referring node order. Variant identities follow the existing virtual
path-to-AssetKey rule. Enabling baking therefore deliberately changes geometry
identities; no cooked index or already-published identity is patched in place.

MeshBuildPipeline applies the bake to the source's corners, before the normals
and tangents it generates, which then follow the baked surface, and before
bounds and descriptors: positions use the affine transform, authored normals use
inverse transpose, and authored tangent directions use the linear transform. A
tangent or bitangent without a direction stays so for the frame repair. Negative
baked determinants reverse triangle indices exactly once to preserve the
authored exterior. Retained node transforms do not change shared mesh winding;
the runtime renderer owns their determinant correction.

Required proof: fast variant and adapter tests for enabled/disabled baking,
positive and reflected transforms, shared equal/distinct transforms, retained
attachments/deformation semantics, material binding, hierarchy, and matching
world-space output. Native cooked-buffer checks must verify bounds, normal/
winding agreement, and scene-to-geometry references.

### WorkItem (GeometryPipeline)

GeometryPipeline receives _finalization_ work items produced by the planner once
the mesh has been cooked by `MeshBuildPipeline` and buffer indices have been
assigned. A GeometryPipeline work item contains the following logical fields:

- `source_id`: a correlation string (used for diagnostics and lookup).
- `cooked`: the `CookedGeometryPayload` produced by `MeshBuildPipeline`. This
  includes the descriptor's `content`, with its material keys set, and the
  cooked buffer payloads for each LOD.
- `bindings`: a vector of buffer bindings (one binding per LOD) that supplies
  the resource indices each mesh references (vertex/index/joint buffers).
- `on_started` / `on_finished`: optional callbacks invoked when a worker
  begins/finishes processing the item.
- `stop_token`: cancellation token scanned by the pipeline; cancellation must
  produce a non-successful `WorkResult` with no partial outputs.

Notes:

- Mesh construction (vertex expansion, attribute application, tangent
  generation, auxiliary buffer creation) is the responsibility of
  `MeshBuildPipeline`. GeometryPipeline expects the content to be produced by
  that earlier stage.

### WorkResult

A completed GeometryPipeline work item produces a `WorkResult` that contains:

- `source_id`: echoed from the WorkItem for correlation.
- `cooked` (optional): the `CookedGeometryPayload` when finalization succeeded
  (otherwise `std::nullopt`), without its content.
- `descriptor`: the encoded `.ogeo` bytes and their references.
- `diagnostics`: any `ImportDiagnostic` entries produced during finalization.
- `telemetry`: per-item timing/telemetry (e.g., `cook_duration`).
- `success`: true on success; false if canceled or any errors occurred.

Notes:

- The planner must ensure that buffer indices are available (via `bindings`) and
  that the content names every submesh's material.

---

## Public API (Pattern)

The implemented `GeometryPipeline` exposes the usual pipeline control functions
and a public helper for descriptor finalization:

- `Config` — configuration with `queue_capacity` (default 32) and `worker_count`
  (default 1 in the implementation).
- `explicit GeometryPipeline(std::optional<Config> config = {})` — create the
  pipeline.
- `Start(co::Nursery&)` — starts worker coroutines.
- `Submit(WorkItem)` / `TrySubmit(WorkItem)` — submit work (blocking / non-
  blocking variants).
- `Collect()` — receive one completed `WorkResult` (suspends until ready or
  closed).
- `Close()` — close the input queue.
- `HasPending()` / `PendingCount()` / `GetProgress()` — progress and counters.
- `InputQueueSize()` / `OutputQueueSize()` — inspect channel sizes.
- `FinalizeDescriptor(bindings, content, diagnostics)` — public static function
  that binds the buffers of `content` and encodes it. It returns a
  `std::optional<FinalizedDescriptor>` holding the bytes and their references,
  or `std::nullopt` on failure. Diagnostics are appended to the provided
  diagnostics vector.

---

## Worker Behavior

Workers run as coroutines and process descriptor-finalization work items from
the bounded input queue. GeometryPipeline workers are lightweight: they call
`FinalizeDescriptor()`.

For each work item the worker performs:

1. Check cancellation; if canceled, report a cancelled `WorkResult` and
   continue.
2. Invoke `on_started()` (if provided).
3. Call `FinalizeDescriptor(bindings, cooked.content, diagnostics)`, which:
   - Verifies there is one of `bindings` per mesh.
   - Sets each mesh's buffer fields, by `mesh_type`, to the references of the
     buffers in its binding: vertex and index, and for a skinned mesh its joint,
     weight, inverse bind and remap buffers. A procedural mesh has none.
   - Encodes the content, or returns `std::nullopt` with `mesh.finalize_failed`
     when the format cannot hold it.
4. Load the finalized descriptor with the runtime's own loader to read the
   surface inventory for provenance. A descriptor it refuses is an error,
   `mesh.descriptor_invalid`.
5. Determine `success = finalized.has_value() && diagnostics.empty()`.
6. Assemble and send a `WorkResult` containing the `source_id`, optional
   `cooked` payload (present on success), `descriptor`, any diagnostics,
   `telemetry` (e.g., `cook_duration`) and the `success` flag.
7. Invoke `on_finished()` if provided.

All errors are reported as `ImportDiagnostic` entries; no exceptions cross async
boundaries.

---

## Pipeline Stages (Complete)

### Mesh build (performed by `MeshBuildPipeline`)

1. **LOD validation**
   - Validate each LOD for positions/indices and other stream prerequisites.
   - Record diagnostics for missing or invalid streams.

2. **Corner expansion**
   - Expand each triangle to its corners, dropping or repairing what no renderer
     can draw (see
     [Source Data No Renderer Can Draw](#source-data-no-renderer-can-draw)).
     Adapters have already converted coordinates to engine space.
   - Apply the transform bake, then weld the corners of the source's own
     surfaces: this is what LOD simplification reads.

3. **Attribute policy application**
   - Expand each LOD's triangles to corners again, and enforce `normal_policy`
     and `tangent_policy`, generating attributes for that LOD's own triangles.
     Emit diagnostics for missing prerequisites.
   - Weld the result: corners left equal share a vertex, and a hard edge or a
     faceted surface keeps its corners apart.
   - Validate authored tangent frames: a triangle's frame follows its UVs when
     its tangent lies within 45 degrees of dP/dU and its bitangent of dP/dV. A
     mesh whose authored frames follow them on less than 90% of its triangles is
     compared with generated frames; when those follow them on at least 10
     points more, it warns `mesh.tangents_unusable`, and the `generate` policy
     generates its frames while `preserve` keeps them. Authored frames that no
     generated frame improves on stay: where vertex normals lean far from their
     faces, no frame follows the UVs.
   - Frames are generated by the reference MikkTSpace implementation
     (`Import/Internal/mikktspace`, unmodified), the basis normal-map bakers use
     and glTF prescribes. Fed V-down UVs, its bitangent `sign * cross(N, T)`
     runs along +dP/dV, so it is the engine's B and w = -sign. It welds corners
     itself and splits them at mirror seams. Every frame is then made
     orthonormal: the tangent in the surface plane, B = -cross(N, T) * w with
     its handedness, and w = +1 without a usable bitangent.

4. **Material bucketing**
   - Group triangle ranges by material slot and sort buckets by slot index.

5. **Submesh + view layout**
   - Construct `SubMeshDesc` and `MeshViewDesc` entries (tight ranges).
   - **Spatial split.** A static submesh with more than `kMaxMeshViewTriangles`
     (4096) triangles is split into several views:
     1. Order its triangles by the 30-bit Morton code of their centroids,
        quantized within the submesh bounds. The sort is stable, so equal codes
        keep source order.
     2. Cut the ordered triangles into consecutive runs of at most 4096.
     3. Make each run one view, with tight local bounds.

     Each run takes its own vertices and is ordered for the GPU, so it is one
     contiguous index range and one contiguous vertex range.

   - **Why views.** Each view is one draw and one
     [occlusion culling unit](../vortex/occlusion.md#21-culling-units-and-records),
     so a large mesh is culled in parts.
   - **Not split.** Skinned and morphed submeshes stay one view: deformation can
     move triangles outside a run's bind-pose bounds.
   - **Unchanged by the split.** The output is deterministic for the same
     source. Submeshes, surfaces and material ranges are unchanged; only the
     view table grows.

6. **Buffer payloads**
   - Build `CookedBufferPayload`s for vertex/index buffers and optional
     auxiliary buffers (skinning, morph targets, etc.).
   - Compute buffer-level content hashes as part of buffer emission processes
     (outside MeshBuildPipeline when buffers are written).

7. **Geometry descriptor content**
   - Fill a `data::GeometryContent`: the asset record, a mesh per LOD with its
     submeshes and views, and the surface defaults.
   - Record the scene surface of each submesh, from which its material is set.

### Descriptor finalization (performed by `GeometryPipeline`)

1. Verify that the number of `bindings` matches the number of meshes.
2. Bind each mesh's buffers from the corresponding `bindings` entry, and
   reference each submesh's material.
3. Encode the content, or return an error diagnostic.

---

## Cooked Output Contract

`kGeometryAssetVersion` is the sole version of this descriptor; readers accept
only the current one.

### Geometry Descriptor (`.ogeo`)

Packed binary blob:

```text
GeometryAssetDesc (169 bytes)
MeshDesc[ lod_count ]
  SubMeshDesc[ submesh_count ]
  MeshViewDesc[ mesh_view_count ]
SurfaceDesc[ surface_count ]
string table
```

Requirements:

- `GeometryAssetDesc.header.asset_type = AssetType::kGeometry`
- `GeometryAssetDesc.header.version = kGeometryAssetVersion`
- `GeometryAssetDesc.header.content_hash` is recorded by `AssetEmitter` over the
  **complete** finalized descriptor bytes; the pipeline does not write it
- `lod_count = lods.size()`
- `SubMeshDesc::material_asset_key` populated for each submesh

### Source Data No Renderer Can Draw

The renderer refuses a whole mesh over one vertex whose position, normal or UV
is NaN or infinite, and the loader refuses a whole geometry over one view that
draws nothing. So the build repairs what it can and warns:

| Found                                     | What the build does                          | Code                     |
| ----------------------------------------- | -------------------------------------------- | ------------------------ |
| Position that is not finite               | Drops the triangles using it                 | `mesh.invalid_positions` |
| Authored normal zero or not finite        | Takes the generated normal, that corner only | `mesh.invalid_normals`   |
| UV of either set that is not finite       | Zeroes it                                    | `mesh.invalid_uvs`       |
| Surface left with no triangle, in any LOD | Drops the submesh; its surface ID is kept    | `mesh.surface_empty`     |

### Two UV Sets

A vertex holds two UV sets, and each
[slot of a material](../content/material-asset.md#slots-and-how-each-is-sampled)
reads one of them.

| Decision                                                                                                                        | Why                                                                    | Rejected                                                                                          |
| ------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------- |
| The second set is the last field of `data::Vertex`, which grows from 72 to 80 bytes                                             | Every pass reads one form of vertex                                    | An optional stream for the meshes that have one. Every pass would branch on it, to save 8 bytes   |
| A mesh with one set repeats it as the second, also a procedural one                                                             | A slot that reads the second set then shows the same as with the first | Zeros. The whole surface would show one texel                                                     |
| A glTF mesh keeps sets 0 and 1. The others are reported (`mesh.uv_sets_dropped`)                                                | The numbers in the materials stay true                                 | Move the third set into the place of the second. Other slots would read what they did not ask for |
| An FBX mesh keeps its first set and the one that an image of its materials names, or else its second                            | FBX names sets, and the one that is used is not always the second      | Always the first two                                                                              |
| Tangents are made for the UV set that the normal image of the surface reads. The adapter states it with each range of triangles | glTF asks for it, and the directions in the image belong to that set   | Always the first set. Normals on the second set would be lit wrongly                              |

### Mesh Types

`MeshDesc.info` holds a mesh's resource references by `mesh_type`. A standard
mesh has its vertex and index buffers and bounds. A skinned mesh adds
`joint_index_buffer`, `joint_weight_buffer`, `inverse_bind_buffer`,
`joint_remap_buffer`, `joint_count` and `influences_per_vertex`. The finalizer
sets the references from the supplied `bindings`. Procedural meshes are cooked
by the descriptor job, which writes their parameters; this pipeline refuses them
with `mesh.procedural_unsupported`.

### Buffers (`buffers.data` / `buffers.table`)

Buffers are emitted via `BufferEmitter` using `CookedBufferPayload`:

- Vertex buffer alignment = `sizeof(Vertex)`
- Index buffer alignment = `alignof(uint32_t)`
- Skinned meshes emit joint index/weight buffers (alignment = 16 bytes)
- `content_hash` (full SHA-256) is populated for every buffer payload by
  `BufferPipeline` on the ThreadPool; the descriptor JSON carries no
  `content_hash` input

---

## Feature Completion Requirements

- **Attribute policies**: `normal_policy` and `tangent_policy` are fully
  honored, with diagnostics when prerequisites are missing.
- **LOD support**: all authored LODs are serialized in order.
- **Mesh types**: `kStandard` and `kSkinned`. Skin data that cannot bind a mesh
  warns and the mesh cooks as static geometry in its bind pose.
- **Header metadata**: `header.version` is populated by the pipeline;
  `AssetEmitter` records `header.content_hash` when it emits the finalized
  descriptor.
- **Failure policy**: what a source states that cannot be drawn is dropped or
  repaired with a warning, so the rest of the model imports; a geometry left
  with nothing to draw fails with `success=false`.

### Importer/Orchestrator Responsibilities

- Mesh name resolution and disambiguation (`BuildMeshName`,
  `DisambiguateMeshName`, `NamespaceImportedAssetName`).
- Effective material key resolution (`BuildEffectiveMaterialKeys`, default
  material fallback).
- Import content flags (geometry/scene/materials).
- LOD construction (ordering and naming), plus mesh-type selection.
- Diagnostics enrichment and policy decisions (e.g., abort vs continue).

---

## Adapter Design (Format Bridges)

The import adapter layer is format-agnostic. Importers must provide adapters
that translate FBX (`ufbx`) and glTF/GLB (`cgltf`) into `WorkItem` payloads for
`MeshBuildPipeline` (cooking) while preserving authored intent and attaching
full diagnostics context. `GeometryPipeline` consumes the cooked payloads and
finalizes descriptors.

### Adapter Contract (Common)

Adapters are responsible for **source acquisition**, **naming**, and
**material/LOD mapping**. The output must be a fully-populated `WorkItem`:

- **Identity**
  - `source_id`: stable diagnostic ID (e.g., `scene_path::mesh_name` or
    `scene_path::mesh_name::prim_2`).
  - `source_key`: stable pointer or hash of the source mesh/primitive.
- **Naming** (must be resolved before submission)
  - `mesh_name`, `storage_mesh_name` computed via `BuildMeshName` /
    `DisambiguateMeshName` / `NamespaceImportedAssetName`.
- **LOD Construction**
  - LOD order is importer-defined; `lods[0]` is highest detail.
  - `MeshLod::source_owner` must keep source data alive.
- **Material Mapping**
  - `material_keys` aligned with scene material array.
  - `default_material_key` used when a surface is missing.
  - `want_textures` and `has_material_textures` set from importer material
    analysis to drive UV diagnostics.
- **Coordinate Conversion**
  - Adapter declares source space and sets `ImportRequest.options.coordinate` to
    achieve the engine contract (right-handed, Z-up, forward = -Y).
- **Diagnostics**
  - Emit `ImportDiagnostic` for unsupported topology, missing attributes,
    invalid indices, and any lossy conversions (e.g., joint trimming).

### FBX Adapter (ufbx)

**Goal:** Map `ufbx_scene` into `WorkItem` entries with full material and LOD
coverage.

- **Standard meshes**
  - Preferred: emit `UfbxMeshView` (when supported) for zero-copy access.
  - Otherwise require triangle faces and emit explicit indices/ranges.
- **Skinned meshes**
  - Must emit `TriangleMesh` with `joint_indices`/`joint_weights`.
  - If >4 influences, keep highest 4, renormalize, emit warning diagnostic.
  - If joints/weights missing, emit `mesh.missing_skinning` and skip mesh.
- **Material slots**
  - Create one `TriangleRange` per material slot in the mesh (sorted).
  - Map `ufbx_material` index to `material_keys`.
- **Axes**
  - ufbx converts units in the geometry but leaves the axis change as a rotation
    on the top-level nodes. The adapter moves it into the geometry, as the glTF
    adapter does: vertices, normals and tangents are rotated into Oxygen axes (Z
    up, forward -Y), and every node's local transform is re-expressed for them,
    so a geometry is upright without its model's nodes.
  - Cameras and directional or spot lights keep their frames on a child node
    whose local rotation is that axis change.
- **LOD mapping**
  - An FBX LodGroup node is one geometry, named after the group and shown by the
    group's node: its children, in order, are LOD0, LOD1, …. Sibling meshes
    named `<base>_LOD<n>` (`LOD` in any case, `n` from 0) are one geometry named
    `<base>`, shown by the `_LOD0` node; they need a usable LOD0 and LOD1. Level
    nodes are not imported as scene nodes.
  - A level is usable when it holds a static mesh, directly or on its geometry
    transform helper, and has no children, camera or light. A group keeps its
    levels up to the first missing or unusable one, at most 8, and reports each
    level it leaves out (`import.lod.level_skipped`); a group with no usable
    LOD0 imports as separate nodes (`import.lod_group.ignored`).
  - Each level's transform into the group's space is its `MeshLod`
    `bake_transform`. With `bake_transforms_into_meshes`, the host node's own
    transform bakes into the whole geometry and the host keeps an identity
    transform, under the same rules as any mesh's node. Coarser LODs renumber
    their material slots to LOD0's by material, so a material is one surface
    with a binding per LOD.
  - FBX level distances are not mapped. A model geometry with several LODs takes
    a Screen-space error policy: boundary `i` enters its finer LOD at a
    projected radius of 256 / 2^i pixels and its coarser LOD at 0.8 of that
    (`MakeImportedLodPolicy`); a single LOD keeps the schema's Fixed LOD0.
  - Any other mesh is a single `LOD0` entry.
- **Tangents/bitangents**
  - Use `ufbx` tangent layers when present; otherwise rely on pipeline
    generation based on `tangent_policy`.

### glTF/GLB Adapter (cgltf)

**Goal:** Map `cgltf_data` meshes and primitives into `TriangleMesh`-based
`WorkItem` entries.

- **Primitive handling**
  - Default: one `WorkItem` per primitive to avoid mismatched attribute sets.
  - Optional: merge primitives only when attribute layouts are identical and
    topology is triangle-list.
- **Topology**
  - Accept triangle-list primitives only; emit diagnostic for other modes.
- **Indices**
  - Convert index buffers to `uint32_t`; if missing, generate sequential indices
    for triangle-list primitives and emit a warning diagnostic.
- **Attributes**
  - Required: `POSITION`.
  - Optional: `NORMAL`, `TEXCOORD_0`, `TEXCOORD_1`, `COLOR_0`.
  - `TANGENT` is `vec4`; glTF's bitangent,
    `cross(normal, tangent.xyz) * tangent.w`, points up the image, so the
    engine's is its negation.
- **Skinning**
  - Use `JOINTS_0`/`WEIGHTS_0` as `uvec4`/`vec4` (4 influences).
  - If more than 4 influences exist, trim + renormalize and emit diagnostic.
- **Materials**
  - Map `cgltf_material` to `material_keys`; null material uses
    `default_material_key`.
  - Set `has_material_textures` when any bound texture exists (base color,
    normal, metallic-roughness, occlusion, emissive).
- **LODs**
  - A node with `MSFT_lod` is one geometry shown by that node, which is LOD0;
    the nodes its `ids` list are LOD1, LOD2, …. Otherwise sibling nodes named
    `<base>_LOD<n>` are one geometry named `<base>`, by the rule the FBX adapter
    shares (`ModelLodNames.h`). A usable level holds a mesh without skin or
    morph targets, and has no children, camera or light; what is left out is
    reported (`import.lod.level_skipped`, `import.lod_group.ignored`). Level
    nodes are not imported as scene nodes.
  - `MSFT_screencoverage` is reported and not imported; the LODs switch by the
    same Screen-space error policy as FBX levels. `MSFT_lod` on a material is
    reported and not imported.
  - Any other mesh is a single `LOD0` entry.

### Adapter Outputs and Post-Processing

- Adapters must preserve `source_owner` lifetimes for all `MeshSource` data.
- Adapters should attach `object_path` (scene node path) to diagnostics for
  precise tooling feedback.

---

## Adapter API (Modern C++20)

The adapter layer should be modeled as **value-type adapters** with a
lightweight data contract and a concept-based interface. This keeps the job
orchestrator free of virtual dispatch and allows format-specific logic to be
compiled out when not used.

### Data Contracts

```cpp
struct GeometryAdapterInput final {
  std::string_view source_id_prefix;   // For stable diagnostic IDs
  std::string_view object_path_prefix; // For object_path diagnostics

  std::span<const data::AssetKey> material_keys;
  data::AssetKey default_material_key;

  ImportRequest request;               // Includes naming + coordinate policy
  std::stop_token stop_token;
};

struct GeometryAdapterOutput final {
  std::vector<GeometryPipeline::WorkItem> work_items;
  std::vector<ImportDiagnostic> diagnostics;
  bool success = true;
};
```

### Concept-Based Adapter Interface

```cpp
template <typename T, typename SourceT>
concept GeometryAdapter = requires(T adapter,
  const SourceT& source,
  const GeometryAdapterInput& input) {
  { adapter.BuildWorkItems(source, input) }
    -> std::same_as<GeometryAdapterOutput>;
};
```

### Adapter Implementations (Value Types)

```cpp
struct FbxGeometryAdapter final {
  GeometryAdapterOutput BuildWorkItems(
    const UfbxSceneView& scene, const GeometryAdapterInput& input) const;
};

struct GltfGeometryAdapter final {
  GeometryAdapterOutput BuildWorkItems(
    const CgltfSceneView& scene, const GeometryAdapterInput& input) const;
};
```

### Orchestrator Usage Pattern

```cpp
FbxGeometryAdapter adapter;
GeometryAdapterInput input { /* filled from job state */ };
auto output = adapter.BuildWorkItems(scene, input);
if (!output.success) {
  // diagnostics already populated
}
for (auto& item : output.work_items) {
  co_await geometry_pipeline.Submit(std::move(item));
}
```

### Design Notes

- **No shared ownership required**: `MeshLod::source_owner` carries lifetime.
- **No virtual dispatch**: concept + value type encourages inlining.
- **Strict, explicit inputs**: adapters do not reach into job globals.
- **Cancellation-aware**: adapters must check `input.stop_token` and return
  `success=false` with a cancellation diagnostic when requested.

---

## Implementation Readiness Checklist

The design is ready for implementation when the following are true:

- `GeometryAdapterInput` / `GeometryAdapterOutput` are defined in a shared
  header and used by both FBX and glTF adapters.
- `GeometryAdapter` concept is used to enforce the `BuildWorkItems(...)`
  signature at compile time.
- Adapter output is **zero-copy** where possible (spans + `source_owner`).
- Adapters emit diagnostics with `source_id` and `object_path` context.
- Jobs submit `WorkItem`s only; pipelines never touch format APIs.

---

## Adapter API Summary (Final)

```cpp
// Shared contract
struct GeometryAdapterInput final {
  std::string_view source_id_prefix;
  std::string_view object_path_prefix;
  std::span<const data::AssetKey> material_keys;
  data::AssetKey default_material_key;
  ImportRequest request;
  std::stop_token stop_token;
};

struct GeometryAdapterOutput final {
  std::vector<GeometryPipeline::WorkItem> work_items;
  std::vector<ImportDiagnostic> diagnostics;
  bool success = true;
};

template <typename T, typename SourceT>
concept GeometryAdapter = requires(T adapter,
  const SourceT& source,
  const GeometryAdapterInput& input) {
  { adapter.BuildWorkItems(source, input) }
    -> std::same_as<GeometryAdapterOutput>;
};
```

---

## Separation of Concerns

- **GeometryPipeline**: compute-only; no I/O.
- **BufferEmitter**: dedupe + async data writes.
- **AssetEmitter**: `.ogeo` write.
- **ScenePipeline**: consumes `geometry_keys` to build `.oscene`.

---

## Cancellation Semantics

Pipeline must honor `WorkItem.stop_token`. Cancellation returns `success=false`
without partial outputs.

---

## Backpressure and Memory Safety

Use bounded queues. The job must `co_await Submit()` before reading the next
mesh to avoid unbounded vertex/index buffers in memory.

---

## Progress Reporting

Pipeline tracks submitted/completed/failed counts and exposes
`PipelineProgress`. The job maps this to `ImportProgress`.

---

## Robustness Rules (Do Not Violate)

1. Pipeline never writes output files.
2. Pipeline never calls emitters.
3. Geometry descriptors must be packed with alignment = 1.
4. Buffer content hashes must be computed for data integrity.
5. All errors cross boundaries as `ImportDiagnostic`.
6. Coordinate conversion is applied **once** and only if required by the
   importer’s declared source space.

---

## Coordinate Conversion Policy (Definitive)

The engine space is **right-handed, Z-up, forward = -Y** as defined in
[src/Oxygen/Core/Constants.h](../../src/Oxygen/Core/Constants.h). Coordinate
conversion must be **one-shot** and applied **only if** the importer declares
that the source space differs from engine space.

Rules:

1. The importer must provide the **source space** metadata for each mesh.
2. The pipeline applies at most one conversion, producing final engine space.
3. No additional “unmapping” or multiple remappings are allowed.
4. If the importer declares the source space already matches engine space,
   conversion is a no-op.

This conversion policy is **pluggable** by design. The pipeline exposes a
`CoordinateConversionPolicy` interface (or equivalent) that the importer
supplies per job. The policy must define deterministic transforms for positions,
normals, tangents, and bitangents, and must re-normalize directions after
conversion.

Diagnostics:

- If source-space metadata is missing or inconsistent, emit a **blocking error**
  diagnostic and fail the work item.

---

## Limits and Validation (Industry-Style Defaults)

The pipeline must validate inputs and emit diagnostics for out-of-range or
invalid data. Use conservative defaults aligned with common engine practices:

- `lod_count`: 1..8 (error if 0 or > 8).
- Per-LOD `index_count`: must be > 0 and a multiple of 3.
- Per-LOD `vertex_count` and `index_count`: must fit in `uint32_t`.
- Per-LOD `submesh_count` and `mesh_view_count`: must fit in `uint32_t` and be
  non-zero if indices are present.
- Buffer payload sizes must be ≤ `kDataBlobMaxSize` and respect alignment
  (`sizeof(Vertex)`, `alignof(uint32_t)`, and 16-byte alignment for skinning
  buffers).
- Names are stored whole in the descriptor string table; they are never
  truncated.

---

## See Also

- [Cooking textures](textures.md)
- `src/Oxygen/Cooker/Import/emit/GeometryEmitter.*` (legacy behavior)
- `src/Oxygen/Data/PakFormat.h` (GeometryAssetDesc/MeshDesc/SubMeshDesc)
