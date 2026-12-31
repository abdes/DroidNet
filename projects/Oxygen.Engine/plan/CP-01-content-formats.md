# CP-01: the last format changes

- **Purpose:** Deliver the last format changes before the release, from the
  issues of each slice.
- **Status:** Planned. Its branch is decided when it starts.
- **Reviewed:** Not yet

At the end, cooked content holds everything V0.1 needs: better compressed
textures, complete materials, material variants and area lights. Three other
formats change before the release: that of input, which
[ED-M10](../../Oxygen.Editor/plan/ED-M10-input-authoring.md) makes and cooks
again itself, that of physics, which changes with the work on solid things, and
that of material graphs, in [VX-MATERIAL-04](../ROADMAP.md#vx-material-04).

## Not included

- **Drawing it.** Complete materials are
  [VX-MATERIAL-01](../ROADMAP.md#-vortex), area lights are VX-LIGHT-01, both in
  Vortex.
- **Positions in double precision**: [SN-01](SN-01-double-precision-world.md).
  It changes the format of a scene just before S3, in the same window.
- **Editing it.** The import settings, the inspector and the documents are items
  41 and 42 of
  [ED-M09](../../Oxygen.Editor/plan/ED-M09-v01-gaps-and-blocking-issues.md).
- Wrap modes, several texture coordinates and texture transforms: they are done
  ([#107](https://github.com/abdes/DroidNet/issues/107),
  [#113](https://github.com/abdes/DroidNet/issues/113)).

## Slices

The three slices follow the record they change, so each format and each asset
version goes up once. The importer test pairs each revision with its golden
result, so the glTF and FBX revisions go up once in each slice too. The
maintainer cooks everything again once, after S3.

Reading the code of each before it starts settles the sizes. The slicing is
final.

| Slice             | Result                                                                       | Needs                                                        | Size      | State       | Proof |
| ----------------- | ---------------------------------------------------------------------------- | ------------------------------------------------------------ | --------- | ----------- | ----- |
| S1                | Textures: more formats, a maximum size, alpha and channels, bumps to normals | VX-VIS-01, ED-M09 items 35 to 37, emission in ED-MATERIAL-01 | Not sized | Not started | -     |
| S2                | Materials and geometry keep what their files hold                            | S1, emission in ED-MATERIAL-01                               | Not sized | Not started | -     |
| S3                | Scenes: material variants and area lights                                    | S2, [SN-01](SN-01-double-precision-world.md)                 | Not sized | Not started | -     |
| Full verification | Once, for the whole feature                                                  | S3                                                           | -         | Not started | -     |

## S1: textures

[#87](https://github.com/abdes/DroidNet/issues/87) and
[#117](https://github.com/abdes/DroidNet/issues/117).

- BC5, BC4 and BC6H come first, because they save the most memory. Then a
  maximum size, the handling of alpha, and channels packed from several images.
- A bump map becomes a normal map when it is cooked. Today an FBX material with
  one loses it. **How the conversion works is not designed yet**: settle it in
  the [texture design](../design/cooking/textures.md) first.
- Each setting has one owner for its key in the schema, its mapping in the
  request builder, its cooker code and native tests. The place to start is
  `TextureCooker.cpp` and the descriptor schema.
- The editor's Texture Editor shows a new setting by itself, through
  `inspect-texture`. Add no editor code for it. Its
  [design](../../Oxygen.Editor/design/proposals/texture-editor/README.md) says
  how.

**Done when** the two issues are, and each setting has a native test.

## S2: materials and geometry

[#114](https://github.com/abdes/DroidNet/issues/114), and the engine's part of
[#98](https://github.com/abdes/DroidNet/issues/98).

- The material format holds the specular colour, the anisotropy, and the
  roughness textures of sheen and clearcoat, which an import loses today.
- The map that packs occlusion, roughness and metalness, which an FBX Specular
  slot drops, is imported.
- An import request can carry, for each geometry, the default level-of-detail
  policy and, for each surface, whether it is visible and casts shadows. The FBX
  and glTF adapters write them into the geometry, or the defaults of the schema.

It comes after the editing of emission in
[ED-MATERIAL-01](../../Oxygen.Editor/ROADMAP.md#ed-material-01), because that
makes the path that edits a material, which the new fields use.

**Done when** the format holds these values, a test covers each, and the
maintained models of the issues import without a warning that something was
dropped.

## S3: scenes

[#115](https://github.com/abdes/DroidNet/issues/115), and the format, the scene
and the import of [#116](https://github.com/abdes/DroidNet/issues/116).

- A model keeps its named material variants, and a scene chooses one for each
  instance.
- Area lights, as a rectangle or a sphere with a size, exist in the scene and
  the format. An FBX area light is imported as one.

It comes last because it builds on settled lights and visibility, and on settled
materials and geometry.

**Done when** the issues are, except for their rendering and their editing.
