# Shadows of local lights

- **Purpose:** Which shadow map a point light or a spot light gets in a view:
  its shape, its resolution, its strength and its storage, and how a receiver
  reads it.
- **Status:** Built.
- **Reviewed:** Not yet

[The shape of a map](#the-shape-of-a-map) ·
[Receiving a shadow](#receiving-a-shadow) ·
[Resolution and strength](#resolution-and-strength) · [Storage](#storage) ·
[Publication](#publication) · [Proof](#proof)

For brevity, **light** means a local light in this document.

These documents have the rest:

| Question                                                         | Where                                                                      |
| ---------------------------------------------------------------- | -------------------------------------------------------------------------- |
| When is a map outdated, and how are the maps drawn?              | [Shadow maps of lights](gpu-scene/shadow-maps.md), a part of the GPU scene |
| When do two views share a map, and when can it be written again? | [Conventional shadow sharing](conventional-shadow-sharing.md)              |
| How does a shader filter the map of a point light?               | [Point-shadow filtering](point-shadow-filtering.md)                        |
| Why has a map no stencil, and what does it cost?                 | [Shadow memory](shadow-memory.md)                                          |
| What happens when there is not enough memory?                    | [Lighting service](lighting-service.md#4-capacity-failure-and-recovery)    |

## The shape of a map

- **A spot light** has one projected map, along its axis, also when its source
  has a size. Its position, direction, outer cone and range give the projection.
- **A point light** has a cube of six sides of 90 degrees, and so has a **soft
  spot of 90 degrees**, whose view no single projection covers.

The depth is D32, reversed. A cube keeps projected depth. A spot keeps linear
depth along its axis, with its bias in it.

A cube array was chosen for point lights among these:

| Option                                      | Verdict                                                                                                                        |
| ------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------ |
| Cubes in a cube array                       | **Chosen.** Clean sides, and the hardware compares and filters on a cube. The GPU has to take the layer from the vertex shader |
| Six sides in an atlas                       | Rejected: harder to keep the sides apart, and still a cube, with more packing                                                  |
| Dual paraboloid, or another compressed form | Rejected: fewer targets, but harder projection and filtering, and artifacts of its own                                         |

## Receiving a shadow

Projected-spot receiver offsets use the texel footprint at the receiver's
positive axial depth, not at the projection far plane. The published
`world_texel_size` is the far-plane footprint; multiply it by receiver depth
divided by `far_plane_m`, using unbiased clip W. Authored normal bias remains in
metres and separate from this projection-derived footprint.

A texel of a perspective map with half-angle `theta` and resolution `N` spans
`2*z*tan(theta)/N` at depth `z`. The record stores the span at the far distance
`R`, so the receiver uses `published * z/R`. Without it, a 4,096 m light with a
1,024 map would move a receiver by several metres, through a wall or past the
light.

Native cube sampling uses the receiver-to-light vector; physical face views
therefore look along the negative cube axes. Its bias is on the side of the
receiver, and the approved Low/Medium/High/Ultra comparison counts are
1/5/29/29. Projected spots use 3x3 PCF.

Opaque and transparent surfaces read the same maps with the same function.

## Resolution and strength

Treat the authored resolution hint and renderer tier as the maximum resolution.
For a camera outside the light volume, derive a conservative projected radius
from the resolved viewport/projection and the light's near-side view depth. Use
1.27324 texels per pixel for cube projections and twice that for ordinary spots.
For perspective views, a camera inside the volume requests the authored/tier
ceiling. Orthographic views always use projected size, including when the camera
enters the volume; translation along the viewing axis does not change quality.
Choose power-of-two resolutions; retain the previous bucket until demand falls
below 75% of it or reaches the next doubled bucket. An authored ceiling
reduction takes effect immediately. Another change of the resolution
[can wait](gpu-scene/shadow-maps.md#what-can-wait), since the map that is there
still shows each shadow at its place. Growing back to a previously used
resolution must not resurrect stale cached contents.

Fade map visibility smoothly from zero at 32 desired texels to full strength at
64 desired texels. A zero-strength request publishes `QualityOmitted` without a
map. Other local records publish `shadow_strength`; both shading families apply
it once as `lerp(1, map_visibility, shadow_strength)`. This is the normal
selected quality policy, not a response to memory exhaustion: a lack of memory
is an explicit failure, and never takes away a shadow or its resolution.

## Storage

Store each resolution bucket in appendable array chunks targeting 64 MiB, with
at most 64 lights per chunk and at least one complete projection. This limits
allocation replacement peaks when the visible light count grows. It does not
limit scene light count. Keep existing chunks when adding another, and retry
without unused spare layers if that spare capacity alone exceeds the budget.
Retire unused chunks through the existing deferred fence mechanism. Failure to
allocate the required layers remains an explicit preparation failure.

Each physical slot identifies one resolution bucket, chunk and layer range.
Adding, removing or reordering unrelated lights cannot reinterpret its content.
A view that is not drawn with its scene lets go of its maps. While the scene is
not drawn at all, they stay, and they go when it ends.

`IndexReuse<ShadowSlotIndex>` and retirement tickets separate generation
invalidation from safe reuse. A version owns its slot and shared backing;
recording/GPU uses pin both. Removing the final allocation owner starts
retirement, but finalization waits for all uses. Closing a view cannot
unregister descriptors still owned by another view, retained content or
submitted work. Stable weak return targets avoid callbacks into a destroyed
allocator.

## Publication

`ShadowFrameBindings` has the
[records of the shadows](lighting-gpu-abi.md#shadow-association-and-deferred-draws)
for each view, with the kind of the map of each light. It does not say how maps
are stored. So [virtual shadow maps](../proposals/virtual-shadow-maps/README.md)
can become another kind, and those who read a shadow go through the same
function.

## Proof

- Shadows of spot and point lights are right in opaque and in transparent
  surfaces, against the
  [reference scenes](../../src/Oxygen/Vortex/test/Lighting/Reference/README.md).
- The resolution follows the size on the screen, and does not change back and
  forth at a border.
- That each map shows its scene as it is now is in the
  [proof of the maps](gpu-scene/shadow-maps.md#proof).
