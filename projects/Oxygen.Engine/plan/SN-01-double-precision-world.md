# SN-01: positions in double precision

- **Purpose:** Deliver positions in double precision:
  [#49](https://github.com/abdes/DroidNet/issues/49).
- **Status:** Planned. Its branch is decided when it starts.
- **Reviewed:** Not yet

At the end, an object placed a thousand kilometres from the origin stays exactly
where it was placed, and moves smoothly. Today positions are float: they jump by
8 mm at 100 km, and by 6 cm at 1,000 km.

## Not included

- Drawing it precisely: [VX-VIEW-03](VX-VIEW-03-camera-relative-rendering.md)
  comes first.
- Double positions in the inspector and the documents of the editor: item 42 of
  [ED-M09](../../Oxygen.Editor/plan/ED-M09-v01-gaps-and-blocking-issues.md).
- Moving the origin with the camera. It was rejected.

## Slices

One slice: a scene that is double in the file and float while it runs, or the
reverse, gives nothing. What could change that is the build of Jolt in double
precision. If it breaks more than the joints, physics becomes a slice of its
own.

| Slice             | Result                                        | Needs                                                                                                                             | Size      | State       | Proof |
| ----------------- | --------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------- | --------- | ----------- | ----- |
| S1                | A position is double from the file to physics | [CP-01](CP-01-content-formats.md) S2, [VX-VIS-01](VX-VIS-01-visibility.md), [VX-VIEW-03](VX-VIEW-03-camera-relative-rendering.md) | Not sized | Not started | -     |
| Full verification | Once, for the whole feature                   | S1                                                                                                                                | -         | Not started | -     |

## S1: double positions

- **The file.** The position of a node, `NodeRecord::translation`, becomes three
  doubles. The version of a scene goes up together with the changes of CP-01 S3,
  and so do the importers that write scenes, the loaders, the writers, PakDump
  and the schema.
- **The scene.** `TransformComponent` keeps local and world positions in double.
  Rotation and scale stay float.
- **Physics.** Jolt is built with `JPH_DOUBLE_PRECISION`, and positions reach it
  unshortened. A cooked joint holds Jolt's own data, so joints are cooked again
  too. The maintainer builds the engine.

It lands on settled formats of materials and geometry, and on settled lights and
visibility. Everything is cooked again once, after CP-01 S3.

**Done when:**

- A node at 1,000 km survives cooking, packing and loading with no loss. A
  native test shows it.
- An object and a physics body at 100 km move without steps, in a test of the
  scene and one of physics.

## Decided

- **It is in V0.1 whole**: format, scene, physics, rendering and editor. Before
  the first release it costs one new cook and no migration. Rejected: moving it
  after V0.1, and changing only the format now, which would leave the running
  scene in float.
