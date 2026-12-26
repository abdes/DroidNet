# Physics Domains Demo Scene

This directory is the canonical physics-sidecar authoring sample for Oxygen
Engine. It demonstrates **all seven sidecar binding families** in a single scene
with scripted controls and runtime hydration. It also checks, while it runs,
that scenes, scripts and physics see each other's work at the right moment.

## What It Shows

| Family           | Objects                                                                          | Highlight                                                          |
| ---------------- | -------------------------------------------------------------------------------- | ------------------------------------------------------------------ |
| **Rigid bodies** | Floor, ramp, bouncy sphere, hinge pair, 4-cube stack, vehicle chassis + 4 wheels | Mixed static/dynamic, `linear_cast` motion quality for fast sphere |
| **Colliders**    | Trigger zone                                                                     | Invisible sensor volume in path of sphere                          |
| **Characters**   | Character capsule                                                                | 90 kg character with slope + step limits                           |
| **Soft bodies**  | Jelly sphere                                                                     | Drops from height; edge/shear/bend compliance visible              |
| **Joints**       | Hinge joint A↔B                                                                  | Two red cubes linked by a hinge constraint                         |
| **Vehicles**     | 4-wheel chassis                                                                  | Green box with 4 dark cylinder wheels                              |
| **Aggregates**   | Anchor node                                                                      | 16-body aggregate surrounding the hinge pair                       |

It also cooks every collision shape type the runtime builds from a cooked
payload or a compound. Each dynamic one starts tilted 10–16 m up and lands on
one of the new static shapes: the cone tips off the pedestal, the bouncy hull
rock bounces off it, and the dumbbell and a ball roll down the sloped terrain
patch. The terrain's render mesh is generated from the same samples
(`Tools/Generators/TerrainPatch.py`), so it is drawn where bodies rest:

| Shape         | Object                   | Cooked as                                                                     |
| ------------- | ------------------------ | ----------------------------------------------------------------------------- |
| Cone          | Cone spire (5.6, 4.5)    | Descriptor parameters; the runtime builds it                                  |
| Convex hull   | Hull rock (5, 4.5)       | Jolt hull of `hull_rock.ogeo`                                                 |
| Triangle mesh | Static pedestal (5, 4.5) | Jolt mesh of `pedestal.ogeo`                                                  |
| Compound      | Dumbbell (2.6, -9.6)     | Child records: a hull child with its own payload, and a cone child            |
| Height field  | Terrain patch (1, -13)   | Jolt height field of 13 × 13 authored samples with a hole; a ball lands on it |

## Keys

Each group of keys is an input context. `player_control.lua` activates the one
of whoever the player controls, so the same key means something else on foot and
in the vehicle.

| Context              | Active                             | Keys                                                                                                                                                                  |
| -------------------- | ---------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `Walking`            | On foot, and at the start          | `W` `A` `S` `D` walk, `Q` and `E` turn left and right, `Space` jumps                                                                                                  |
| `Driving`            | In the vehicle                     | Arrows drive and steer. `Space` brakes, `H` pulls the hand brake                                                                                                      |
| `FollowingOnFoot`    | The camera follows, on foot        | Drag with the right mouse button to turn the character and tilt the camera. The wheel zooms                                                                           |
| `FollowingInVehicle` | The camera follows, in the vehicle | The same, but the camera goes around the vehicle                                                                                                                      |
| `Demo`               | Always                             | `F` takes the wheel, or goes back to walking. `C` follows the player, or views the scene. `G` hangs the sun on its turned arm, `T` hands the parcel to the other post |

While the camera follows, its context claims all movement of the mouse with the
action `KeepMouse`. Otherwise the orbit control of the shell would move the same
camera.

The cameras that follow are nodes below the character and below the vehicle. `C`
only changes which camera is the active one of the scene.

## Checks

The stations stand to the right of the stack. The small cube in front of each is
its lamp: yellow until the station was checked, then green or red. The log says
`[physics-checks] PASS` or `FAIL` for each. They run by themselves in the first
ten seconds.

| Station            | What it shows                                                                               |
| ------------------ | ------------------------------------------------------------------------------------------- |
| Lift with a crate  | The place that a script writes counts in the next physics step                              |
| Post with a shelf  | A shape that is added in scene mutation is there after the next step                        |
| Circling red cube  | A script can make a body in the first frame of a scene                                      |
| Parcel, two posts  | A node that is moved and gets another parent in the same frame keeps its place in the world |
| Turning green cube | Two scripts on one node: the second goes on when the first is removed                       |
| Teleported lift    | It is on the other side of a crate at once, at rest, and does not push the crate            |

Everything at the stations is solid, except for the yellow parcel. It jumps from
one post to the other, and a body would push away what is in between.

The sun has no lamp. With `G`, light and shadows must swing at once.

## Scene Layout (top-down, Z-up)

```text
              +X
               |
   Ramp ──→   ●  BouncySphere (drops onto ramp, bounces into stack)
   (-4,0)     |
              |
  Character   |        Hinge pair (A↔B)    Stack (4 cubes)
  (-2,-3)     |        (2.5, 2.5)          (3, -2)
              |
  Vehicle     |        Terrain patch
  (-7,-4)     |        (1,-13)
              |
              +──────────────── -Y (forward)
```

## Import Domains

1. `physics-material-descriptor` — `.opmat` (ground, dynamic, bouncy)
2. `collision-shape-descriptor` — `.ocshape` (box, sphere, cylinder, capsule,
   cone, convex hull, triangle mesh, compound, height field)
3. `physics-sidecar` — `.opscene` (bindings across all seven families)

## Files

### Render Materials

- `chassis_green.omat.json` — Dark green metallic for vehicle chassis
- `wheel_dark.omat.json` — Dark rubber for wheels
- `ramp_orange.omat.json` — Orange for ramp
- `softbody_pink.omat.json` — Pink for soft body sphere
- `character_teal.omat.json` — Teal for character capsule
- `stack_yellow.omat.json` — Yellow for stacked cubes
- `terrain_moss.omat.json` — Moss green for the terrain patch

### Render Geometries

- `chassis_box.ogeo.json` — Procedural cube scaled as chassis
- `cylinder_wheel.ogeo.json` — Procedural cylinder for wheels
- `ramp.ogeo.json` — Procedural cube scaled as ramp
- `character_capsule.ogeo.json` — Z-axis capsule matching `actor.shape.json`:
  radius 0.35 m, cylindrical half-height 0.9 m, total height 2.5 m. Physics uses
  cylindrical half-height; the render recipe uses total height including caps.
- `softbody_sphere.ogeo.json` — Procedural sphere for soft body
- `stack_cube.ogeo.json` — Procedural cube for stack elements
- `cone_spire.ogeo.json` — Procedural cone (r=0.4, height 1.2), apex up
- `hull_rock.ogeo.json` — Procedural icosphere, the hull rock's points
- `pedestal.ogeo.json` — Procedural 12-sided cylinder, the pedestal's mesh
- `terrain.ogeo.json` and `terrain.buffers.json` — The terrain's mesh, its
  buffers in `SourceMedia/DCC/PhysicsDomains/`; regenerate all three with
  `python Tools/Generators/TerrainPatch.py` after changing `terrain.shape.json`

### Physics Shapes

- `floor.shape.json` — Box (10×10×0.5), ground material
- `chassis.shape.json` — Box (0.9×1.8×0.3), dynamic material
- `wheel.shape.json` — Cylinder (r=0.3, hh=0.15), dynamic material
- `ramp.shape.json` — Box (2×3×0.15), ground material
- `stack_cube.shape.json` — Box (0.4³), dynamic material
- `trigger_zone.shape.json` — Box (2×2×1.5), sensor
- `sphere_bouncy.shape.json` — Sphere (r=1.0), bouncy material
- `actor.shape.json` — Capsule (r=0.35, hh=0.9), dynamic material
- `cone_spire.shape.json` — Cone (r=0.4, hh=0.6), dynamic material
- `hull_rock.shape.json` — Convex hull of `hull_rock.ogeo`, bouncy material
- `pedestal.shape.json` — Triangle mesh of `pedestal.ogeo`, ground material
- `dumbbell.shape.json` — Compound of a half-scale hull rock and a cone joined
  by a box bar
- `terrain.shape.json` — Sloped height field, 13 × 13 samples 0.6 m apart, one
  hole
- `terrain_ball.shape.json` — Sphere (r=0.5), dynamic material
- `lift.shape.json` — Box (1.5×1.5×0.15), ground material
- `shelf_post.shape.json` — Box (0.2×0.2×1), ground material
- `parcel_post.shape.json` — Cylinder (r=0.6, hh=0.3), ground material
- `twins.shape.json` — Box (0.45³), ground material
- `lamp.shape.json` — Box (0.2³), ground material

### Physics Materials

- `ground.physics-material.json` — High friction, low bounce
- `dynamic.physics-material.json` — Medium friction, low bounce
- `bouncy.physics-material.json` — Low friction, high restitution (0.85)

### Scripts & Input

- `physics_domains_controller.lua` — Drives the vehicle
- `character_walk.lua` — Walks the character, with gravity and a jump
- `player_control.lua` — Switches between walking and driving, and the camera
- `follow_view.lua` — Turns the camera around what it follows
- `physics_checks.lua` — Runs the stations and lights their lamps
- `twin.lua` — Turns or lifts a node; the twins have it twice
- `physics_domains.input.json` — The actions, and the contexts with their keys

### Scene & Sidecar

- `PhysicsDomains.scene.json` — Scene graph
- `PhysicsDomains.physics-sidecar.json` — 7-family sidecar bindings
- `Manifests/PhysicsDomains.import-manifest.json` — the example's import
  manifest (the benchmark variant has its own, `PhysicsDomainsVsmBenchmark`)

## Run

From `projects/Oxygen.Engine`, follow the
[content workflow](../../../README.md):

```powershell
Examples/RenderScene/Tools/cook PhysicsDomains
Examples/RenderScene/Tools/play PhysicsDomains
```

Or open RenderScene, select `PhysicsDomains` in Library, and use **Use Scene**
to inspect authored lighting. Check the load diagnostics for completed physics
sidecar hydration before assessing bodies, joints or vehicle motion. The
[RenderScene guide](../../../../RenderScene/README.md) covers launch and
verification.
