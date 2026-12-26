# Lighting from clusters

- **Purpose:** How the lights of a view are sorted into cells on the GPU, and
  how one pass lights all opaque surfaces from them.
- **Status:** Accepted. Nothing is built yet. The
  [plan](../../../plan/VX-SCENE-01-gpu-scene.md) has the slices.
- **Reviewed:** Not yet

[Why](#why) · [What happens](#what-happens) · [Today](#today) ·
[The idea](#the-idea) · [Terms](#terms) · [Design](#design) ·
[Decisions](#decisions) · [Limits](#limits) · [Proof](#proof) ·
[Impact](#impact) · [Reference](#reference)

This is a part of [the GPU scene](README.md). It does not need the rows: it
works with the records of lights of today, and later with
[`LightRows`](README.md#lightrows).

[D7](../../vortex/lighting-decisions.md#d7--how-lights-are-found) decided that
each pixel finds its lights in clusters. This document says how. The GPU sorts
the lights into cells in two steps, where it needs 18 today. Then one compute
pass reads each opaque pixel once, and adds all lights of its cell. No light has
a volume, and the CPU gives no command for a light.

## Why

The harbour has 1,000 lamps. For the player who stands on the quay, two or three
of them reach any one spot on the ground. The GPU should do the work of these
three.

Today it does much more. First it tests each lamp against each cell of the view,
and does this twice. Then it draws a ball for each lamp. Where three balls lie
over one pixel, the surface there is read three times, and the result is added
to the picture three times.

In scope: sorting lights into cells, and direct light on opaque surfaces. Not in
scope: what the light of one lamp on one surface is. The
[model](../../vortex/physically-based-rendering.md) stays, and so does the
filter of shadows, which [VX-PERF-01](../../../ROADMAP.md#vx-perf-01) makes
faster.

## What happens

| #     | Situation                                                       | What the player sees                                                                                                                     |
| ----- | --------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------- |
| LC-S1 | A view with 1,000 lamps, a few at each spot                     | The picture of today, in less time                                                                                                       |
| LC-S2 | 256 lamps shine on the same wall                                | All of them count. Today, 3% of their light is lost in rounding                                                                          |
| LC-S3 | Lamps with shadows, among them some with contact shadows        | The same shadows as today                                                                                                                |
| LC-S4 | No lamp at all, or none that reaches into the view              | The sun and the sky only. Nothing is spent on lamps                                                                                      |
| LC-S5 | A lamp behind the camera, or the camera inside its range        | It lights what it reaches. It is no special case                                                                                         |
| LC-S6 | Glass in front of a lit wall                                    | Both are lit by the same lamps, with the same numbers                                                                                    |
| LC-S7 | More entries than the memory for lists holds, as in a new scene | The right picture, more slowly for a few frames: cells without room use the list of all lights. The memory grows from what was needed    |
| LC-S8 | Bounds that are no numbers, or a record of commands that fails  | The view is not drawn, and says why, [as today](../../vortex/lighting-service.md#4-capacity-failure-and-recovery). No light goes missing |

## Today

- [SpatialLightGrid.hlsl](../../../src/Oxygen/Graphics/Direct3D12/Shaders/Vortex/Services/Lighting/SpatialLightGrid.hlsl)
  fills the cells: it counts the lights of each cell, adds the counts up in 14
  dispatches for 1920 × 1080, and then tests all again to write the lists. With
  the first and the last step, these are 18 dispatches with a barrier after
  each.
- [DeferredLightPass.cpp](../../../src/Oxygen/Vortex/Lighting/Passes/DeferredLightPass.cpp)
  draws one volume for each light that reaches into the view, with four kinds of
  pipelines, and one triangle over the whole picture for all directional lights.
- [ForwardDirectLighting.hlsli](../../../src/Oxygen/Graphics/Direct3D12/Shaders/Vortex/Services/Lighting/ForwardDirectLighting.hlsli)
  does for transparent surfaces what this design wants for all: one loop over
  the lights of the cell, with shadows and contact shadows. It works, and is
  what opaque surfaces get too.
- [DirectionalShadowCommon.hlsli](../../../src/Oxygen/Graphics/Direct3D12/Shaders/Vortex/Services/Shadows/DirectionalShadowCommon.hlsli)
  can already read another shadow map for each pixel.
- [SceneTextures.cpp](../../../src/Oxygen/Vortex/SceneRenderer/SceneTextures.cpp)
  makes the scene colour so that a compute shader can write it, and publishes
  the index for this.
- What is in the way: only the two passes above.

In the first [benchmark](../../../src/Oxygen/Vortex/Benchmarks/results.md) with
4,096 lights, filling the cells took 10.9 ms, and lighting 3.8 ms. It has been
improved since, but it still tests each cell against each light.

## The idea

**Neighbours have nearly the same lights. So 64 cells are done together, by one
group of 64 threads.** The group finds the lights that reach its block of cells,
and each thread then tests only these against its own cell.

Three things follow:

- The lists need not be planned beforehand. The group knows how much its cells
  need, takes this much from one counter, and writes. There is nothing to add up
  over all cells, and no second dispatch.
- Where a large light fills the whole block, its cells have the same list. They
  share it.
- Once the lists are there, all who shade read them, and a pixel is read once,
  however many lights it has.

```mermaid
flowchart LR
  records["Records of<br/>the lights"] --> bounds["LightBoundsCS<br/>one thread<br/>for each light"]
  bounds --> spheres["Spheres seen<br/>from the camera"]
  spheres --> blocks["LightBlocksCS<br/>one group<br/>for each block"]
  blocks --> lists["Cells and<br/>their lists"]
  lists --> opaque["DeferredLightingCS"]
  lists --> glass["Transparent<br/>surfaces"]
```

## Terms

- **Cell**: a part of what a view sees: 64 × 64 pixels, and one of 64 slices in
  depth. D7 calls it a cluster. It has a list of the lights that reach into it.
- **Block**: 4 × 4 × 4 cells, or fewer at the edge of the picture.
- **Entry**: the index of one light in a list.
- **List of all**: what a cell uses that has no list of its own (LC-S7).

## Design

### The parts

| Part                | Where                         | It decides                                                | It does not                                              |
| ------------------- | ----------------------------- | --------------------------------------------------------- | -------------------------------------------------------- |
| `SpatialLightGrid`  | Lighting, `Internal/`         | Which lights each cell of a view has, and how much memory | Read the depth of the scene, or know who reads the lists |
| `DeferredLightPass` | Lighting, `Passes/`           | When opaque surfaces are lit                              | Go over lights on the CPU                                |
| `LocalLights.hlsli` | Shaders, `Services/Lighting/` | What all lights of a cell add to one surface              | Know whether the surface is opaque                       |

### Filling the cells

**Promise of `SpatialLightGrid`.** After its command list, each cell of the view
has every light whose sphere touches the box around the cell, once, in the order
of the lights. A cell that got no room has the list of all. It holds for each
view by itself, and nothing in it depends on what is drawn.

**1. `LightBoundsCS`**, one thread for each active light. It reads the record of
80 bytes and writes 16: the middle of the light, seen from the camera, and its
range, made larger by the error of the computation. A light without range or
without light gets a range of -1, which touches nothing.

**2. `LightBlocksCS`**, one group for each block:

1. The 64 threads share the lights and test them against the box around the
   block. A light that touches it sets one bit in a mask that the group shares.
   A second mask says which words of the first are not empty.
2. Each thread takes one cell, goes over the bits that are set, tests these
   lights against the box of its cell, and counts.
3. A cell that has all lights of the block does not need a list of its own.
4. The group adds up what its cells need. It takes this much from the counter of
   the view with one atomic addition, in units of 64 entries. So the counter
   does not run over, however many lights there are.
5. Each thread goes over the bits again and writes its list. One thread writes
   the list of the block, when a cell uses it.

The order in which groups get their memory can change from frame to frame. The
order inside a list cannot: bits are read from the lowest up. So a pixel always
adds its lights in the same order, and does not flicker.

**More than 65,536 lights.** The mask is 8 KB and has room for this many. With
more, the group does steps 1 and 2 for one lot of 65,536 after the other, and
steps 1 and 5 again to write. No light is left out, and with fewer lights this
costs nothing.

**Memory.** The counter also says how much would have been needed. The CPU reads
it some frames later and lets the buffer grow, as today. Until then, cells
without room use the list of all.

### Lighting the surfaces

**Promise of `DeferredLightPass`.** After its command list, the scene colour of
each opaque pixel has what it had, plus the light of all directional lights and
of all lights of its cell, each once. Pixels without a surface are not touched.

It is one dispatch, `DeferredLightingCS`, in groups of 8 × 8 pixels. For each
pixel:

1. Read the depth. Where nothing was drawn, it is done.
2. Read the surface once, and prepare what is the same for all lights.
3. Add the directional lights, in a loop, as today.
4. Look up the cell, and add its lights, in a loop. For each light, the cheapest
   test comes first:

   | Step                                                             | Who stops here                                    |
   | ---------------------------------------------------------------- | ------------------------------------------------- |
   | Distance and cone                                                | A light of the cell that does not reach the pixel |
   | Does the surface face it?                                        | A lamp behind the wall                            |
   | Its shadow map, with the function of transparent surfaces        | A pixel in its shadow                             |
   | Contact shadow, if the light has one: 16 steps through the depth | The same                                          |
   | What the surface makes of its light                              |                                                   |

5. Multiply by the exposure once, read the scene colour, add, and write.

Steps 3 and 4 are switched by the view mode, with one constant for each, as the
draws are today. The two modes that show a term of the directional lights keep
their variants of the shader.

**One function for all.** The loop of step 4 is `AccumulateLocalLightsClustered`
of today, and moves to `LocalLights.hlsli`. Opaque and transparent surfaces both
call it, so they cannot differ (LC-S6). It changes in two points: a contact
shadow is only traced where the shadow map leaves light, and the check of the
range of numbers is done once with the sum, and not for each light.

**Shadows of each kind** go through `ComputeLocalShadowVisibility`, which looks
at the kind of the map of this light.
[Virtual shadow maps](../virtual-shadow-maps/README.md) become one more kind
there. They need no mask for each light.

**Materials with their own math**, as cloth, are a question of step 2 and of the
last row of step 4. The surface knows its kind, and
[VX-MATERIAL-01](../../../ROADMAP.md) adds them there, for opaque and
transparent surfaces at once.

### A frame with one lamp more

A lamp is switched on over the quay, among 1,000 others:

```mermaid
sequenceDiagram
  participant S as LightingService
  participant G as SpatialLightGrid
  participant W as ShadowService
  participant P as DeferredLightPass
  S->>G: records of 1,001 lights
  G->>G: LightBoundsCS, LightBlocksCS
  W->>W: draw its shadow map
  Note over P: after the G-buffer
  P->>G: which lights has this cell?
  P->>W: how much of this one arrives?
  P->>P: add once to the scene colour
```

1. The service sends the records. The CPU gives the same two dispatches for
   1,001 lights as for 1.
2. The blocks around the lamp find it, and their cells get one entry more.
3. The shadow service draws its map, as today.
4. The pixels of these cells have one round more in their loop. No other pixel
   notices.

### A frame without enough memory

The player opens a door, and behind it is a hall with 4,000 lamps:

1. The blocks need more entries than the buffer has. The counter goes past its
   end. Each cell compares before it writes, and none writes past the end.
2. Cells without room get the list of all. They go through 4,000 lights for each
   pixel. The picture is right, and the frame is slow.
3. The status has what was needed. Two or three frames later the CPU has read
   it, and makes the buffer a quarter larger than this.
4. From the next frame on, all cells have their lists.

## Decisions

| #   | Decision                                                     | Why                                                                                                                                 | Rejected                                                                                                                                                                                                                                                                                                                                                                                                                                                                                        |
| --- | ------------------------------------------------------------ | ----------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| LC1 | One group fills a block of 64 cells, in one dispatch         | [Measured](#limits): the same lists as today, 2.2 to 5 times faster. No counts and sums for all cells, so three buffers of today go | Each cell against each light, as today. Or a coarse grid in a pass of its own, as Unreal can do (`LightGridInjection.cpp` of 5.7.4, `r.LightCulling.TwoLevel`, off by default): it needs a buffer in between and a barrier. Or each light writes into the cells that it reaches: 3 to 24 times slower than today with up to 4,096 lights, since the whole group waits for its largest light, and its lists have no fixed order. Or to fill them on the CPU: work and data to send for each view |
| LC2 | One compute pass for all direct light on opaque surfaces     | A pixel is read once and written once. With many lights, nothing is lost by rounding after each                                     | Volumes, as today. Or a pass for lamps beside the one for directional lights: all pixels would be read twice                                                                                                                                                                                                                                                                                                                                                                                    |
| LC3 | A cell is 64 × 64 pixels, with 64 slices, in each resolution | [Measured](#limits): the fastest in 1080p, 1440p and 4K, with 1,024 and with 4,096 lights                                           | 32 slices, as today: 17 to 21% slower with 4,096 lights. Or 32 × 32 pixels: a little shorter lists, up to four times the cells, and slower in 4K                                                                                                                                                                                                                                                                                                                                                |
| LC4 | A light is a sphere for the cells, a spot too                | The pixel tests the cone anyway, before anything expensive                                                                          | To test the cone for each cell, as Unreal does. The lists get 40% shorter with one spot for each point light, but filling takes 0.05 to 0.07 ms longer with 4,096 lights, and lighting gains 0.02 to 0.08 ms. Not worth a second kind of test                                                                                                                                                                                                                                                   |
| LC5 | Opaque and transparent surfaces call the same function       | They cannot differ, and each improvement serves both                                                                                | A copy for each, as today                                                                                                                                                                                                                                                                                                                                                                                                                                                                       |
| LC6 | The cells do not look at the depth of the scene              | Glass, fog and probes need lights where no opaque surface is, and the cells are ready before anything is drawn                      | To leave out cells that are hidden, as Unreal can: then others need a second set of lists                                                                                                                                                                                                                                                                                                                                                                                                       |

## Limits

All times are from a program of its own, with these shaders but a simpler
surface model, on a Radeon RX 9070 XT. It shades a town of blocks. The lights
have a range of 5 to 15 m, half of them are spots, and they lie in a square of
400 m. The engine has more to read for each light, so its times are longer. What
counts here is the relation.

**Filling the cells**, with 32 slices as today. The lists were compared entry by
entry, and were the same:

| Lights | 1080p, today | 1080p, blocks | 4K, today | 4K, blocks |
| ------ | ------------ | ------------- | --------- | ---------- |
| 64     | 0.022 ms     | 0.009 ms      | 0.027 ms  | 0.012 ms   |
| 256    | 0.039 ms     | 0.013 ms      | 0.058 ms  | 0.017 ms   |
| 1,024  | 0.120 ms     | 0.039 ms      | 0.204 ms  | 0.041 ms   |
| 4,096  | 0.438 ms     | 0.171 ms      | 0.688 ms  | 0.182 ms   |
| 16,384 | 1.700 ms     | 0.627 ms      | 2.608 ms  | 0.644 ms   |

**The size of a cell**, for 4,096 lights, filling and lighting together:

| Cell                   | 1080p    | 1440p    | 4K       |
| ---------------------- | -------- | -------- | -------- |
| 64 × 64, 16 slices     | 0.421 ms | 0.453 ms | 0.560 ms |
| 64 × 64, 32 slices     | 0.303 ms | 0.318 ms | 0.416 ms |
| **64 × 64, 64 slices** | 0.251 ms | 0.272 ms | 0.355 ms |
| 32 × 32, 32 slices     | 0.290 ms | 0.338 ms | 0.499 ms |
| 32 × 32, 64 slices     | 0.254 ms | 0.312 ms | 0.526 ms |
| 128 × 128, 32 slices   | 0.352 ms | 0.355 ms | 0.436 ms |

**Volumes against clusters**, with 64 slices, and the time to fill the cells
counted in:

| Lights                                                   | 1080p, volumes | 1080p, clusters | 4K, volumes | 4K, clusters |
| -------------------------------------------------------- | -------------- | --------------- | ----------- | ------------ |
| 1,024 in the town                                        | 0.12 ms        | 0.08 ms         | 0.35 ms     | 0.22 ms      |
| 4,096 in the town                                        | 0.44 ms        | 0.31 ms         | 1.18 ms     | 0.71 ms      |
| 256 that all reach the same pixels                       | 4.59 ms        | 2.23 ms         | 19.06 ms    | 9.56 ms      |
| 23 that reach everything, with shadows of 29 comparisons | 1.24 ms        | 1.13 ms         | 4.66 ms     | 4.36 ms      |

- **The last row is New Sponza.** Its lights reach everything, and nearly all
  time goes into the filter of their shadows. No way of finding lights changes
  this. Clusters gain 6 to 9% there. The filter is the first thing that
  [VX-PERF-01](../../../ROADMAP.md#vx-perf-01) looks at.
- **Rounding.** The scene colour has 16 bits for each channel. With volumes, it
  is rounded after each light, and 256 lights lose 3% of their light. In one
  sum, they lose nearly nothing. With 32 bits, both ways gave the same picture.
- **The CPU** needed 0.11 ms to give the commands for the volumes of 4,096
  lights, and 0.001 ms for the dispatches. The engine does more for each volume.
- **Memory** for one view: 8 bytes for each cell, 0.25 MB in 1080p and 1.0 MB in
  4K. The lists took 0.7 MB in 1080p and 2.5 MB in 4K for 4,096 lights in the
  town. For 256 lights on the same pixels, they took 12 and 45 MB. Without
  shared lists of blocks, this case needs more than the 128 MB in 4K that all
  lists together may take.
- **The GPU has to read the scene colour in a compute shader**, in both of its
  formats. In Direct3D 12 this is `TypedUAVLoadAdditionalFormats`. The renderer
  asks for it when it starts, and names it when it is missing.

## Proof

| #      | Shows       | Given, when, then                                                                                                                                                                                           | How                                           |
| ------ | ----------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------- |
| LC-P1  | LC-S1, LC1  | Given lights at random and any view, also orthographic, with an offset, and with a last row of half a cell, then each cell has the lights that a test of each pair on the CPU finds, in order and each once | GPU test, 16 seeds                            |
| LC-P2  | LC-S2, LC2  | Given 256 lights on one wall, then the picture is the sum of 256 pictures with one light each, in 32 bits, within the [limits of the model](../../vortex/lighting-service.md#what-must-be-proven)           | GPU test                                      |
| LC-P3  | LC-S3       | Given the reference scenes of shadows and contact shadows, then the pictures are those of today                                                                                                             | GPU test, reference images                    |
| LC-P4  | LC-S4       | Given no lamp, then neither dispatch for the cells is recorded, and directional lights are there                                                                                                            | Unit test, by counting                        |
| LC-P5  | LC-S5       | Given a camera that moves into the range of a lamp and out again, then its light on a wall does not change                                                                                                  | GPU test                                      |
| LC-P6  | LC-S6, LC5  | Given one surface, drawn once as opaque and once as transparent without letting anything through, then both have the same light from lamps                                                                  | GPU test                                      |
| LC-P7  | LC-S7       | Given a buffer with room for one entry, then the picture is that of a large one, nothing is written past its end, and some frames later all cells have lists                                                | GPU test                                      |
| LC-P8  | LC-S8       | Given a view whose matrix is no number, or a recorder that fails, then the view is not drawn and the reason is given                                                                                        | Unit test, GPU test                           |
| LC-P9  | More lights | Given 70,000 lights, then each cell has the right ones                                                                                                                                                      | GPU test                                      |
| LC-P10 | Limits      | Given the many-light recipes, New Sponza and Instancing, then clusters are faster than volumes in each, for the whole frame. The last run with volumes is made before they are deleted                      | Benchmarks, on the machines of the maintainer |

## Impact

- **`SpatialLightGrid.hlsl`** gets `LightBoundsCS` and `LightBlocksCS` in place
  of `SpatialLightGridCS`. The buffers of counts and of both sums go, and one
  for the spheres comes. The layouts of a cell, of the lists and of the status
  stay, so readers do not change.
- **`LightCullingConfig`** has 64 slices, and spreads them over the same depth.
- **`DeferredLightPass`** becomes one dispatch. Gone are
  `DeferredLightPoint.hlsl`, `DeferredLightSpot.hlsl`,
  `DeferredLightDirectional.hlsl`, `DeferredLightProxyGeometry`,
  `DeferredLightPacketBuilder`, `DeferredLightConstants`, both framebuffers, and
  the counters of what was drawn how. `DeferredLighting.hlsl` comes.
- **The times that the GPU reports** have one entry for this pass. The parts for
  point, spot and directional lights go, since they are in one shader. The view
  modes switch off one or the other, to compare.
- **Designs to correct with it:**
  [deferred lighting](../../vortex/deferred-lighting.md), which describes the
  volumes, a constant buffer for each draw and a draw for the sky that the code
  no longer has, the
  [lighting service](../../vortex/lighting-service.md#4-capacity-failure-and-recovery),
  which describes counting and adding up, and
  [the records of lights](../../vortex/lighting-gpu-abi.md), which has the
  constants of a draw.

## Reference

What `LightBlocksCS` does, without the lots for more than 65,536 lights:

```hlsl
groupshared uint g_BlockLights[2048]; // one bit for each light
groupshared uint g_UsedWords[64];     // one bit for each word above
groupshared uint g_CellCount[64];
groupshared uint g_BlockIsShared;
groupshared uint g_BlockOffset;

// Each thread, for its cell
TestLightsAgainst(block_box, group_index);          // sets the bits
GroupMemoryBarrierWithGroupSync();
uint count = CountLights(cell_box);                 // goes over the bits
bool shares = count > 0 && count == CountBits();    // has all of the block
if (shares) InterlockedOr(g_BlockIsShared, 1);
g_CellCount[group_index] = shares ? 0 : count;
GroupMemoryBarrierWithGroupSync();
uint offset = (g_BlockIsShared ? CountBits() : 0) + SumOfCellsBefore(group_index);
if (group_index == 63) g_BlockOffset = TakeEntries(offset + g_CellCount[63]);
GroupMemoryBarrierWithGroupSync();
WriteList(shares ? g_BlockOffset : g_BlockOffset + offset, count);
```
