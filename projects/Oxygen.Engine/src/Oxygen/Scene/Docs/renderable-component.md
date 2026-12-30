# Renderable component

- **Purpose:** What a node keeps to show a geometry: the overrides of its
  surfaces, its bounds, and what its LODs are chosen from.
- **Status:** Built.
- **Reviewed:** Not yet

[Geometry](#geometry) · [Surface overrides](#surface-overrides) ·
[Bounds](#bounds) · [LODs](#lods) · [What changed](#what-changed) ·
[Proof](#proof)

`RenderableComponent` makes a node a shape: something that is drawn. It needs
the transform component of its node. How a shape is drawn is not its business.
The renderer reads it, and keeps what it made of it on the GPU, as
[the GPU scene](../../../../design/vortex/gpu-scene/README.md) says. The scene
knows nothing of the renderer.

## Geometry

A renderable has one `GeometryAsset`, whole: its LODs, and in each LOD the mesh
with its submeshes. `SceneNode::GetRenderable()` is the way to it:

```cpp
auto renderable = node.GetRenderable();
renderable.SetGeometry(geometry);
renderable.SetLodPolicyOverride(FixedPolicy { .index = data::LodIndex { 1 } });
```

`GeometryAsset` never changes after it was made. So the bounds of its parts, and
which override belongs to which submesh, are only found when the geometry is
set.

## Surface overrides

`GeometryAsset` owns the immutable surface inventory and, per surface, its
defaults for Visibility and Cast Shadows; it also carries a default LOD policy.
A geometry built at runtime declares none, and the renderable then takes the
scene schema's defaults (`Data/Schema/Generated.SceneComponents.h`).

A renderable stores this instance's overrides of those defaults, which are the
scene schema's asset-sourced properties:

| Override     | API                                                          | Resolution                                      |
| ------------ | ------------------------------------------------------------ | ----------------------------------------------- |
| Material     | `SetMaterialOverride` / `ClearMaterialOverride(SurfaceId)`   | Binds to every submesh of the surface           |
| Visibility   | `SetVisibilityOverride` / `ClearVisibilityOverride`          | A hidden surface neither draws nor casts        |
| CastsShadows | `SetCastsShadowsOverride` / `ClearCastsShadowsOverride`      | Casts when the node casts and the surface shows |
| LOD policy   | `SetLodPolicyOverride(LodPolicy)` / `ClearLodPolicyOverride` | Replaces the geometry's default policy          |

A surface also has an
[effect](../../../../design/vortex/object-effects/README.md) (`SetEffect`): a
tint, a glow and an opacity that lie over its material, whatever that is. It is
no override, since it takes the place of nothing. It has a revision of its own,
and otherwise follows the surface as the overrides do.

Surface overrides are keyed by `SurfaceId`. Edits and geometry replacement
resolve them into an indexed per-submesh state (`IsSubmeshVisible`,
`SubmeshCastsShadows`, `ResolveSubmeshMaterial`), so drawing never looks up an
identity. Replacement keeps the overrides of the surfaces the new geometry still
declares when it has the same identity, and drops them otherwise; ordinal
coincidence never transfers an override. The LOD policy override is kept across
replacement. Missing authored identities remain repair state in the editor;
runtime never guesses a replacement.

The material of a submesh is its override. Without one, it is the material of
the submesh, and without that the default material of the engine.

## Bounds

- **The sphere in the world** is computed again when the place or the geometry
  changes. It is that of the fixed LOD, or of the whole asset when each view
  chooses its own. The scale of its radius is the largest of the three axes, so
  it is never too small.
- **The box of a submesh in the world** is computed from its eight corners when
  somebody asks for it, and kept until the place changes.
- Without a geometry, or without a LOD, there is nothing to draw, and the sphere
  is empty.

## LODs

`LodPolicy` says how a LOD is chosen: a fixed one, by the distance, or by the
error on the screen. For the last two, the border from one LOD to the next has
two values, one to go and one to come back. So a shape at the border does not
change in each frame.

- `GetFixedLod()` gives the LOD that every view shows: that of a fixed policy,
  or the only one there is. It is empty without a geometry, and when each view
  chooses its own. An index past the last LOD means the last one.
- `MakeLodBorders(...)` turns each policy into the same numbers: for each border
  the distance from which a shape goes to the coarser LOD, and the one within
  which it comes back. Whoever chooses LODs reads these, and knows no policies.
- Each view chooses for itself, and keeps what it shows. The renderer does this
  for all shapes
  [in one loop](../../../../design/vortex/gpu-scene/README.md#choosing-the-lods).

## What changed

A renderable has three revisions, for its look, its place and its start. Only
the update of the scene sets them.
[Events and revisions](../../../../design/runtime/scene-changes.md) says when
they get another value, and a copy of a node starts with its own.

## Proof

The tests are in `Scene/test`. They cover:

- to attach, detach and clone a renderable
- the overrides of each kind, and what stays of them when the geometry is
  replaced by the same one or by another
- the borders between LODs, for each policy
- the sphere and the boxes, also with different scales of the axes
