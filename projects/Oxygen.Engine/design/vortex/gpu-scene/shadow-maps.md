# Shadow maps of lights

- **Purpose:** How the shadow maps of point and spot lights are kept right when
  much moves, for the least work in a frame.
- **Status:** Built. The [plan](../../../plan/VX-SCENE-01-gpu-scene.md) has the
  proof.
- **Reviewed:** Not yet

[Why](#why) · [What happens](#what-happens) · [Before](#before) ·
[The idea](#the-idea) · [Terms](#terms) · [Design](#design) ·
[Decisions](#decisions) · [Limits](#limits) · [Proof](#proof) ·
[Impact](#impact) · [Reference](#reference)

For brevity, **light** means a local light in this document: a point light or a
spot light. A **directional light** is called by its full name.

This is a part of [the GPU scene](README.md).
[What shadows do with it](README.md#what-shadows-do-with-it) says how the lights
are found whose shadows a moved shape touches. This document says how their maps
are then drawn: all of them together, only the sides that changed, and without
drawing again what stands still.

## Why

In the harbour, a wind moves the crates that hang from the cranes. Each of them
hangs beside a light, and 64 lights cast shadows. In each frame, 64 shadow maps
have to be drawn again, with six sides each.

Before this design, the game then ran at 2 frames per second. With 144 lights,
it ended. The quays, the walls and the ships did not move at all, but they were
drawn again into each side of each map.

In scope: the maps of point lights and spot lights. Not in scope: the maps of
directional lights, which follow the camera, how a shader filters a map, and
[virtual shadow maps](../../proposals/virtual-shadow-maps/README.md).

## What happens

| #      | Situation                                                  | What the player sees                                                                                               |
| ------ | ---------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------ |
| SM-S1  | Nothing near a light changes                               | Its shadows. No work is done for them                                                                              |
| SM-S2  | A crate swings beside a light                              | Its shadow moves with it, in the same frame. Only the sides of the map that it touches are worked on               |
| SM-S3  | Crates swing beside 144 lights                             | The same for all of them, in one go                                                                                |
| SM-S4  | A light swings                                             | All of its shadows move with it, in the same frame                                                                 |
| SM-S5  | A door that was never opened opens                         | Its shadow moves in the same frame. In this one frame, the sides that it touches are drawn anew                    |
| SM-S6  | A crate is destroyed, hidden or painted, or a mesh arrives | The shadow is right in the same frame                                                                              |
| SM-S7  | The camera runs through a street with 100 lights           | Shadows get finer a few frames after the light comes near. They are never wrong, and the frame does not get longer |
| SM-S8  | A level is loaded                                          | All shadows are there in the first picture. This frame is longer                                                   |
| SM-S9  | There is no memory for a second map of a light             | The same shadows, with more work for this light                                                                    |
| SM-S10 | The submission fails                                       | [The view is not drawn](../lighting-service.md#4-capacity-failure-and-recovery), and all is tried again            |

## Before

- A map is kept until something in the range of its light changes. This works,
  and stays: 144 lights with shadows cost nothing when nothing near them moves.
- When something changed, all six sides were drawn again with all casters.
- This was done for each side by itself: test all draws of the scene, make a
  list, draw it, make a depth pyramid of the side, test again what was hidden,
  make a second list, and draw this. Each light had a command list and a
  submission of its own.
- `ShadowCasterDependencies` made a record and a hash of each caster of the
  scene, for each view and in each frame, to find out what changed.

Measured in the player, in the city of 1,933 draws, in 2560 × 1440 on a Radeon
RX 9070 XT, with a box that moves beside each light:

| Lights                 | GPU, all shadow maps | Frames per second |
| ---------------------- | -------------------- | ----------------- |
| None. Only the sun     | 1.5 ms               | 60                |
| 144, and nothing moves | 1.5 ms               | 57                |
| 16                     | 9.3 ms               | 16                |
| 64                     | 31.4 ms              | 2                 |
| 144                    | -                    | The program ends  |

- **One light cost 0.47 ms on the GPU.** For 16 lights, most of it went when the
  test for what is hidden was switched off. It saved less than it cost here.
- **The CPU needed far more**, for thousands of small dispatches, barriers and
  buffers.
- **The program ended**, because each of these small buffers took an index that
  shaders use. There are 32,768 of them, and the frames on their way with 144
  lights needed more.

## The idea

**Shadow maps are not drawn one by one. The sides that changed, of all maps, are
one job for the GPU. And what never moved is drawn once and then copied.**

```mermaid
flowchart LR
  changed["What moved"] --> sides["The sides<br/>that it touches"]
  sides --> copy["Copy: these<br/>sides with the<br/>still casters"]
  copy --> find["One dispatch:<br/>which caster<br/>is on which side?"]
  find --> draw["One draw for<br/>each pipeline,<br/>into all sides"]
```

## Terms

- **Side**: one picture of a shadow map. A point light has six, a spot light has
  one. A spot of 90 degrees has six too.
- **Still caster**: a shape that has never moved since the renderer first saw
  it, and whose vertices nothing moves. All others are **moving casters**, from
  their first move on, also while they rest. A plant that bends in the wind is
  one, although its place never changes. The renderer sees this by itself. The
  mark `static` on a node is a hint of its author, and plays no part here.
- **Still map**: a second map of a light, with only the still casters. No shader
  reads it. It is only there to be copied.
- **Full map**: the map with all casters, which the shaders read. Each light
  with a shadow has one.
- **Outdated**: a side that no longer shows how things are.
- **Pair**: a draw and a side on which it can be seen.

## Design

### The parts

| Part                                | Where                | It decides                                                                                | It does not               |
| ----------------------------------- | -------------------- | ----------------------------------------------------------------------------------------- | ------------------------- |
| `ShadowService`                     | Vortex, Shadows      | Which sides are outdated, what is done now and what can wait, and which map a light reads | Test draws against lights |
| `ConventionalShadowTargetAllocator` | Shadows, `Internal/` | Where a map is, and whether there is room for a still map                                 | Know what is in it        |
| `ShadowSidesPass`                   | Shadows, `Passes/`   | Nothing. It draws all sides that it is given, in one command list                         | Know why a side is drawn  |

### Which sides are outdated

`ShadowService` goes over [`ChangedShapes`](handling-changes.md#telling-others)
once in a frame, for all views. `LightReach` finds the lights for the sphere of
a shape, before and after the change. For each of them, the sphere is tested
against the sides: against the four planes of each side of a cube, or the cone
of a spot. This gives a mask of six bits.

| What changed                                                                                            | Still map                  | Full map                                        |
| ------------------------------------------------------------------------------------------------------- | -------------------------- | ----------------------------------------------- |
| A moving caster moved, came, went, or looks different                                                   | Stays                      | The sides that it touched before or touches now |
| A still caster moved for the first time                                                                 | The sides that it touched  | The sides that it touched before or touches now |
| A still caster came, went, or looks different                                                           | The sides that it touches  | The same sides                                  |
| A caster that dissolves reaches the next of its [nine steps](../object-effects/README.md#in-the-shadow) | As when it looks different | The sides that it touches                       |
| The light moved, or its range, its cone or its bias changed                                             | All sides                  | All sides                                       |
| A view wants another resolution, or shows a caster at another LOD                                       | [Can wait](#what-can-wait) | [Can wait](#what-can-wait)                      |

A map that no view reads now is only marked. It is brought up to date when a
view reads it again.

Whether a shape is a moving caster is a field of its row in
[`ShapeRows`](README.md#shaperows). It is written with the new place when the
shape moves for the first time. When only its vertices move, nothing else of the
row is written.

### When a light has two maps

**A light gets a still map when a moving caster changes a side of its full
map.** The full map stays where it is, so nothing changes for the shaders that
read it. The still map is new, and empty. A side of it is drawn when that side
is needed for the first time, and from then on it is only copied.

For each outdated side of a full map, there are two ways:

| The side                                                                             | How it is brought up to date                      |
| ------------------------------------------------------------------------------------ | ------------------------------------------------- |
| Was changed by a moving caster, or is up to date in the still map                    | It is copied, and the moving casters are drawn on |
| Any other: the light itself moved, the map is new, or a still caster came or is gone | It is cleared, and all casters are drawn          |

So a light that swings needs no copy, and a light near which nothing ever moves
has one map.

**A still map only saves time, and never takes the memory that another light
needs for its shadow:**

- It is only made when an eighth of the
  [memory for lighting](../lighting-decisions.md#d6--default-resource-envelope)
  is still free after it.
- When less than that is free, all still maps are let go at the start of the
  next frame, before a full map has to look for room.
- Else a still map stays as long as its full map.

Without a still map, the outdated sides are cleared and drawn with all casters
(SM-S9). Nothing in the picture tells the difference.

**Still maps are in textures of their own.** The state of a texture on the GPU
is one for all maps in it: a texture is read by a copy, or written. With full
and still maps apart, a few barriers are enough for a frame, however many lights
there are.

### Drawing them all

**Promise of `ShadowSidesPass`.** After its command list was submitted, each
side that it was given shows the casters that it was asked for, as they are in
the rows now. It is one command list for all lights of a view, and one receipt.
A map that several views read is drawn for the first of them. When it fails, all
these sides are still outdated.

Its steps, for all sides together:

1. **Draw what is not copied.** Sides of still maps are cleared and get the
   still casters. Sides of full maps that are not copied are cleared and get all
   casters.
2. **Copy.** Each other outdated side of a full map gets the same side of its
   still map.
3. **Draw the moving casters** into the sides that were copied.

To draw casters into sides, in step 1 as in step 3:

- **Find the pairs.** One dispatch for each [bin](README.md#drawbins), without a
  barrier between them. A group takes one map and 64 draws. It leaves out a draw
  whose LOD is not the one shown, and tests the others against the range of the
  light. Then it goes over the outdated sides, and leaves out those that do not
  ask for this caster, still or moving, or on which it cannot be seen. For each
  hit it writes the pair, and a command.
- **Draw.** For each texture that has maps in it, and each bin, one
  `ExecuteIndirect`. The vertex shader reads its pair, takes the matrix of the
  side, and says into which layer of the texture the triangle goes.

**Room for the pairs.** The buffer has room for 1 million pairs, 24 MB, and
nothing can run over: a map can give at most one pair for each draw and each
outdated side. So the CPU knows the most that a map can need. When the maps of a
frame could need more than there is, they are done in several rounds, one after
the other in the same command list. The CPU does not know how many of the draws
are of moving casters, so it counts all of them.

**Nothing is tested for being hidden.** Each side has few casters, and to find
out what hides what costs more than to draw them.

### What can wait

Some changes make a map better, and not right: another resolution, and casters
at another LOD. The map that is there still shows each shadow where it belongs.
These changes come in crowds when the camera moves fast (SM-S7), and so they
stand in line:

- **In each frame, up to 12 sides are done from this line**: two point lights,
  or twelve spots. The one whose resolution is most wrong comes first, and with
  the same error the one that waits longest.
- Until then, the view reads the map that it has.
- When all sides of a map are drawn for another reason, it gets the new
  resolution with it, and leaves the line.
- A map that another view reads too is right for that view, and only one of them
  can have it drawn at its LODs. So when something else changes in it, the view
  that waits gets a map of its own at once.
- A lower limit that somebody sets for the resolution
  [counts at once](../shadow-local-lights.md#resolution-and-strength).

**Nothing else ever waits.** A shadow at a wrong place is a fault that everybody
sees. Also a light without any map does not wait, since it would shine through
walls.

### Walk through

**A crate swings beside light 7** (SM-S2):

```mermaid
sequenceDiagram
  participant T as TransformResolveStage
  participant S as ShadowService
  participant P as ShadowSidesPass
  participant L as Lighting
  T->>S: ChangedShapes: the crate, and where it was
  S->>S: LightReach: light 7, sides 2 and 4
  S->>P: full map of light 7, sides 2 and 4, with its still map
  P->>P: copy both sides from the still map
  P->>P: find the pairs, draw the crate twice
  L->>P: reads the full map
```

The quay, the wall and the ship are in the still map, and are not drawn. Only
when the crate comes to a side for the first time, they are drawn into this side
of the still map.

**The submission fails** (SM-S10):

1. `ShadowService` had put sides 2 and 4 of light 7 into the job. They stay
   marked as outdated until there is a receipt.
2. There is none, so nothing is marked as done, and the views of the scene are
   not drawn.
3. In the next frame, the crate moved on. Its sides now are added to those that
   are still marked.
4. The job has all of them, and works. The shadow is where the crate is.

## Decisions

| #   | Decision                                                                         | Why                                                                                                                                                                                      | Rejected                                                                                                                                                                                                                                                           |
| --- | -------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| SM1 | The sides of all maps are one job, drawn into all layers at once                 | [Measured](#limits): 64 lights need 0.6 ms on the GPU in one job. The CPU gives a few commands, however many lights there are                                                            | Side by side, as before. Or six sides at once, but light by light: still a dispatch, barriers and a submission for each light                                                                                                                                      |
| SM2 | Casters that never moved are in a map of their own, which is copied              | The more there is around a light, the more it saves: 23 lights that reach a whole building go from 44 to 1.1 ms. Unreal does the same, with static and movable things                    | To draw all casters each time: simpler, and as fast in a scene of boxes, but not with real meshes. Or to let the shaders read two maps: each of the 29 comparisons of a pixel would be done twice                                                                  |
| SM3 | A caster is a moving one from its first move on, and for good                    | It needs nobody to mark anything, and is always right. Things of physics move in their first frames, while the level is loaded. So a still map is drawn anew at most once for each shape | To use the mark `static`: it is a hint of the author, which can be missing or wrong. Or to make a caster still again after some time: each time that it starts to move, still maps are drawn anew, and this is what makes a frame long                             |
| SM4 | The side is what gets outdated, and not the map                                  | A crate touches one to three of six sides                                                                                                                                                | Whole maps, as before. Or rectangles in a side: the GPU cannot copy a part of a depth texture                                                                                                                                                                      |
| SM5 | Only a finer or coarser map can wait. A shadow at a wrong place never does       | Nobody sees that a map comes four frames later. Everybody sees a shadow that stays behind                                                                                                | A limit for all maps: it hides the problem in a wrong picture. Unreal has a limit too, off by default, and also uses it only where the resolution changed. Or no limit at all: each light in a street is drawn anew when the camera passes, in the same few frames |
| SM6 | Maps of lights do not look for what is hidden                                    | Two thirds of the time on the GPU went when it was off. In a still map, a caster is drawn once                                                                                           | A depth pyramid for each side, as before                                                                                                                                                                                                                           |
| SM7 | The buffer of pairs is large enough by calculation, and otherwise done in rounds | Nothing can be left out, and nobody has to wait for the GPU to say how much it needed                                                                                                    | To let it grow from what was needed: a frame with a crowd would lack shadows. Or to count first and then write: one dispatch and one barrier more, in each frame                                                                                                   |
| SM8 | A light keeps its map as the full one, and the still map is new                  | The records that shaders read stay as they are. Only the sides that something touches are worked on. Still maps have their own textures, so a few barriers do for all lights             | To make the map that a light has its still map, with a new full one: six copies at once, other records in each view, and barriers for each side                                                                                                                    |
| SM9 | A still map stays until memory gets short                                        | Nobody has to know which moving casters are near a light, only which of them moved now                                                                                                   | To let it go when the last moving caster leaves: a count for each light, which has to be corrected with each move of a light or a caster                                                                                                                           |

## Limits

These times are from a program of its own, on the same machine. Its lights have
a range of 12 m, and beside each light moves one box. In the last row, the
lights reach everything, as in New Sponza. "All casters" is what a map costs
without a still map, or when the light itself moves.

| Lights | Side in pixels | Draws in the scene | Triangles for each | All casters | Copy and moving casters |
| ------ | -------------- | ------------------ | ------------------ | ----------- | ----------------------- |
| 16     | 512            | 2,000              | 12                 | 0.08 ms     | 0.07 ms                 |
| 64     | 512            | 2,000              | 12                 | 0.59 ms     | 0.45 ms                 |
| 144    | 512            | 2,000              | 12                 | 1.42 ms     | 0.83 ms                 |
| 144    | 512            | 12,000             | 1,200              | 8.10 ms     | 1.04 ms                 |
| 340    | 256            | 12,000             | 1,200              | 17.2 ms     | 1.29 ms                 |
| 23     | 1,024          | 2,000              | 4,800              | 43.8 ms     | 1.09 ms                 |

- **What can be set while the game runs**, in the console:

  | Variable                                    | What it sets                                                   | Default          |
  | ------------------------------------------- | -------------------------------------------------------------- | ---------------- |
  | `vtx.lighting.memory_limit_mib`             | The most memory for all lighting and shadows                   | That of the host |
  | `vtx.local_shadows.max_resolution`          | The largest side of a map, down to the next power of two       | 2048             |
  | `vtx.local_shadows.refined_sides_per_frame` | Sides that are drawn in a frame for a better resolution or LOD | 12               |
  | `vtx.local_shadows.still_maps`              | Whether lights can have the second map                         | On               |

- **To find the pairs** takes 0.02 ms for 144 lights and 12,000 draws, and the
  CPU gives all commands in 0.4 ms. Most of this is a clear for each light.
- **The target** is less than 1.5 ms on the GPU for 144 lights with something
  that moves beside each, in the engine, and less than 0.5 ms on the CPU.
- **A light that itself moves** needs all casters in each frame. In the building
  of the last row, this is 1.9 ms for one light. Its range decides this, and no
  way of drawing changes it.
- **The first move of a thing** (SM-S5) costs all casters of the sides that it
  touches, once: 0.01 ms for a side in the town, and 0.3 ms for a side in the
  building.
- **The first picture of a level** (SM-S8) draws all maps: 8 ms for the 144
  lights, and 44 ms for the building.
- **Memory**: a point light with 512 pixels has 6 MB, and with 1,024 it has 24
  MB. A light with a still map has this twice. The
  [limits of lighting](../lighting-decisions.md#d6--default-resource-envelope)
  stay.
- **The GPU has to take the layer from the vertex shader.** In Direct3D 12 this
  is
  `VPAndRTArrayIndexFromAnyShaderFeedingRasterizerSupportedWithoutGSEmulation`.
  The renderer asks for it when it starts, and names it when it is missing.

## Proof

| #      | Shows       | Given, when, then                                                                                                                                                                             | How                                 |
| ------ | ----------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------- |
| SM-P1  | SM-S1       | Given lights with shadows, when only the camera moves and no resolution changes, then no side is drawn or copied                                                                              | Unit test, by counting              |
| SM-P2  | SM-S2, SM4  | Given a crate that moves on two sides of a map, then only these are copied, and only the crate is drawn                                                                                       | Unit test, by counting              |
| SM-P3  | SM-S2 to S6 | Given a scene with lights, when thousands of random things move, come, go, are hidden or are painted, then after each frame all maps are the same as if they were drawn anew with all casters | GPU test, 16 seeds                  |
| SM-P4  | SM-S3       | Given 144 lights with a moving box beside each, then the target is met, and the number of indices for shaders that a frame takes does not grow with the lights                                | Player with the profiler, unit test |
| SM-P5  | SM-S4       | Given a light that moves, then all its sides are drawn with all casters, in the same frame                                                                                                    | GPU test                            |
| SM-P6  | SM-S5, SM3  | Given a door, when it moves for the first time, then the still map is drawn anew once. When it rests and moves again, then it is not                                                          | Unit test, by counting              |
| SM-P7  | SM-S7, SM5  | Given a camera that passes 100 lights, then no frame draws more than 12 sides for it, each light gets its resolution in the end, and in each frame each shadow is at its place                | Unit test, GPU test                 |
| SM-P8  | SM-S8       | Given a scene that was never drawn, then its first picture has all shadows                                                                                                                    | GPU test                            |
| SM-P9  | SM-S9       | Given no room for still maps, then the shadows are the same as with them                                                                                                                      | GPU test                            |
| SM-P10 | SM-S10      | Given a submission that fails, when the next one works, then all maps are right                                                                                                               | GPU test                            |
| SM-P11 | SM7         | Given lights that could need more pairs than there is room for, then all casters are drawn, and nothing is written past the end                                                               | GPU test                            |
| SM-P12 | Point, spot | Given the reference scenes of shadows, then the pictures are those of before                                                                                                                  | GPU test, reference images          |

## Impact

- **`ShadowSidesPass`** has the maps of lights, and `ShadowDepthPass` those of
  directional lights, with their test for what is hidden. The shader of the
  depth has a variant that reads its pair and gives the layer.
- **`ShadowCasterDependencies`** is gone, with its records and hashes.
- **Sharing of maps between views** stays. What changes in
  [its design](../conventional-shadow-sharing.md) is that all lights are
  recorded in one command list with one receipt.
- **[Shadows of local lights](../shadow-local-lights.md)** says which resolution
  a map has.
- **The times that the GPU reports** have an entry for the maps of lights,
  beside the one of the sun.

## Reference

```cpp
// One side to draw. The array of all of them is read by the shaders
struct ShadowSide {
  glm::mat4 light_view_projection;
  glm::vec4 shadow_bias_parameters;
  glm::vec4 light_direction_to_source;
  glm::vec4 light_position_and_inv_range;
  std::uint32_t layer;    // in the texture that has the map
  std::uint32_t casters;  // still, moving or both
};

// A full map. All views that want the same one share it
struct LocalShadowMap {
  std::uint32_t resolution;
  std::optional<LocalShadowDepth> depth; // none when the light is another one
  ShadowSides outdated;                  // one bit for each side
  ShadowSides crossed;                   // of these: by a moving caster
  std::shared_ptr<ShadowMapOwner> drawn; // none before the first time
  StillShadowMap still;                  // what is outdated in it, and drawn
};
```

```hlsl
struct ShadowPair { uint draw; uint side; };
```
