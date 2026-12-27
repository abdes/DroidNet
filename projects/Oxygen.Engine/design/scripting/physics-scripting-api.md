# Scripts and physics

- **Purpose:** What a script can do with bodies, characters, joints and shapes,
  and how it asks what is at a place.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** 2026-12-24

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

Most objects get their physics from the scene, and a script only influences
them: it pushes a crate, walks a guard along the quay, or asks what is below the
hook. A script can also give a node a body while the game runs, and tie bodies
together. It speaks of nodes, and not of the pieces inside the physics engine.
Who moves what, and when, is the same as for the rest of the game, and is
designed in [physics](../physics/scene-and-simulation.md).

## Why

The crane has a crate on its hook, and lets go. From this moment on, the
simulation decides: the crate falls, hits the edge of the quay and tips over.
Before, the crane decided. The script has to hand the crate over, with the speed
that it had on the hook.

A guard stands where the crate will land. Before the crane lets go, it asks
whether somebody is below. The answer must be "the guard", so that the crane can
call them, and not a number that only the physics engine understands.

And the author will try nonsense: a mass of minus five, a push of infinity,
because something was divided by a distance of zero. This must cost them an
error message, and not the running game.

## What happens

| #   | Situation                                          | What the script does and gets                                                                     |
| --- | -------------------------------------------------- | ------------------------------------------------------------------------------------------------- |
| P1  | It pushes a crate that has its body from the scene | It asks the node for its body, and gives a push. The crate moves from the next step on            |
| P2  | It makes a crate, and wants it to fall             | It puts a body on the node. The body starts where the node is                                     |
| P3  | It takes the crate on the hook                     | It takes the body off the node. The crate hangs still                                             |
| P4  | It walks a guard along the quay                    | It asks for a movement, and is told how far the guard came                                        |
| P5  | It asks who is below the hook                      | A list of nodes                                                                                   |
| P6  | It hangs two crates together                       | A joint, that it can switch off and remove                                                        |
| P7  | One of the two is destroyed                        | The joint is gone too. What the script still holds of it is [harmless](script-api.md#handles)     |
| P8  | It pushes with a number that is not finite         | An error, and the crate is not pushed                                                             |
| P9  | It pushes a wall                                   | `false`, and a line in the log: a static body does not move                                       |
| P10 | It asks for a body in its first frame              | It gets it                                                                                        |
| P11 | The wind pushes the hanging crate all the time     | It gives a force in each fixed step. The crate swings the same at any number of pictures a second |
| P12 | This game has no physics                           | `nil` or `false`, everywhere                                                                      |

## The idea

**A script gives orders and asks questions. The simulation moves.**

- An order counts from the next step.
- Every question is answered with nodes, since they are what a script knows.

```mermaid
flowchart LR
  script(["Script"]) -->|push, joint,<br/>walk| module["Physics<br/>module"]
  script -->|who is here| module
  module -->|orders| sim["Simulation"]
  sim -->|places| nodes["Nodes"]
  module -->|nodes| script
```

## Terms

_Static_, _kinematic_ and _dynamic_ bodies, _step_ and _teleport_ are explained
in [scene and simulation](../physics/scene-and-simulation.md#terms), _layer_ and
_mask_ in [physics authoring](../physics/physics-authoring.md#terms), _zone_,
_ray_, _sweep_ and _overlap_ in
[contact and queries](../physics/contact-and-queries.md#terms). This page adds:

- **Body handle**: what a script holds of the body of a node.
- **Group**, **articulation**, **vehicle**, **soft body**:
  [things made of several bodies](../physics/physics-backends.md#several-bodies-as-one).

## Design

### Parts

| Part                                                                                          | It decides                                           | It refuses to                  |
| --------------------------------------------------------------------------------------------- | ---------------------------------------------------- | ------------------------------ |
| [Physics functions](../../src/Oxygen/Scripting/Bindings/Packs/Physics/PhysicsBindingPack.cpp) | Whether the values make sense, and which phase it is | Remember bodies                |
| [Physics calls](../../src/Oxygen/PhysicsModule/ScenePhysics.h)                                | What may be asked of a node                          | Move a crate without saying so |
| [Physics module](../../src/Oxygen/PhysicsModule/PhysicsModule.h)                              | Which body belongs to which node                     | Let two movers share an object |
| [Backend](../physics/physics-backends.md)                                                     | Whether a body, a joint or a shape is still there    | Trust what it is given         |

The checks are made before the simulation sees a value. Some are made a second
time by the backend, because C++ code can also be wrong.

### When what is allowed

| What                                                            | Phases                               |
| --------------------------------------------------------------- | ------------------------------------ |
| Questions, and reading a body                                   | All                                  |
| Put a body or a character on a node, take it off, make a shape  | Gameplay, scene mutation             |
| Push, and set a speed                                           | Fixed step, gameplay, scene mutation |
| Walk, drive, teleport, joints, groups, vehicles and soft bodies | Gameplay, scene mutation             |

**In gameplay and in scene mutation**, a script can give all orders. The steps
of this frame are over, and physics takes what waits
[right before the next one](../physics/scene-and-simulation.md#one-frame). So
this step finds everything complete. **In the fixed step**, a script can only
push and ask (P11). Its hook runs before the physics module computes the step,
so nothing moves while it asks. It sees the bodies as the last step has left
them, and its push works in the step that follows at once. When a frame has
three steps, this happens three times.

### Bodies

```lua
local Crane = oxygen.script {
  params = { crate = oxygen.param.node { description = "Crate on the hook" } },
}

function Crane:let_go(speed)
  local crate = self.params.crate
  if crate and crate:is_alive() then
    local body = oxygen.physics.body.attach(crate, {
      body_type = "dynamic",
      mass_kg = 40,
      shape = { type = "box", extents = vector.create(0.4, 0.4, 0.4) },
    })
    if body then
      body:set_linear_velocity(speed)
    end
  end
end

return Crane
```

- `attach` puts a body on a node (P2). It starts where the node is, also when
  the node was moved or made in this frame: the physics module
  [puts the local places together](../physics/scene-and-simulation.md#beginning-and-end).
  A node with a body already is refused.
- `get` gives the body that a node has, wherever it came from (P1).
- `detach` takes it off (P3). The node stays where it is.
- `is_valid` says whether the body is still there.

**A push** is a force for one step, an impulse at once, or a torque. **A steady
force**, such as wind, is given in `on_fixed_simulation`, once for each step.
Frames and steps do not go together: at 144 pictures a second, a force that is
given in each frame is added up two or three times before a step, and at 30 only
every second step has one. A push that happens once is given in gameplay or in
scene mutation. Pushes and speeds are refused for static bodies (P9). A
kinematic body is moved by
[writing its node](../physics/scene-and-simulation.md#the-game-moves-the-lift).

**Teleport** puts a body somewhere else at once. The script says what happens to
its speed, as for
[the rest of the game](../physics/scene-and-simulation.md#teleport).

### Characters

`character.attach` makes a node a character. `move` asks to walk with a speed,
for the time of the frame, and moves the node in the same call (P4). The speed
is the whole speed: the script adds gravity, and the speed upwards of a jump.
With `jump`, the character is neither held down nor put on a step. The answer
says where the character is, whether it stands on the ground, what is left of
its speed, and the node that it ran into. Writing the place of its node is not
the way, except by teleport.

**This may change.** With `move`, each game writes gravity, jumps and landing
again. A [proposal](../proposals/player-character/README.md) replaces it with
wishes such as `walk` and `jump`, and moves characters in the fixed steps. So
build nothing new on `move`.

### Asking

The three questions, and what they promise, are designed in
[contact and queries](../physics/contact-and-queries.md#asking). In a script:

```lua
local Hook = oxygen.script {}

function Hook:is_free_below()
  local hit = oxygen.physics.query.raycast({
    origin = self.node.world_position,
    direction = vector.create(0, 0, -1),
    max_distance = 20,
  })
  return hit == nil
end

return Hook
```

Each hit has the node (P5), the place, the direction of the surface and the
distance. `raycast` gives one hit or `nil`. `sweep` and `overlap` give a list,
with 64 entries at most, or as many as the script says, up to 1024.

### Being told about contact

A script listens to a node, and is told what it touches. This is designed in
[contact and queries](../physics/contact-and-queries.md#who-is-told-and-when).
Until it exists, one script of the scene fetches all contacts with
`events.drain()`, in `on_scene_mutation`. What it fetches is also
[sent](script-events.md) as `physics.contact_begin`, `physics.contact_end`,
`physics.trigger_begin` and `physics.trigger_end`, and heard at the end of this
phase. The first call takes them all, and a second script gets nothing.

### Shapes

A shape is given in a table with its `type`:

| Type                                           | Settings, with usual values                                                      |
| ---------------------------------------------- | -------------------------------------------------------------------------------- |
| `sphere`                                       | `radius` 0.5                                                                     |
| `box`                                          | `extents`: half of each side, 0.5 each                                           |
| `capsule`, `cylinder`, `cone`                  | `radius` 0.5, `half_height` 1                                                    |
| `plane`                                        | `normal` up, `distance` 0                                                        |
| `world_boundary`                               | `boundary_mode`: `aabb_clamp` or `plane_set`; `limits_min`, `limits_max`         |
| `compound`                                     | `children`: each with `shape`, `local_position`, `local_rotation`, `local_scale` |
| `convex_hull`, `triangle_mesh`, `height_field` | Data that the [cook has prepared](../cooking/physics.md)                         |

The half height of a capsule is that of its straight part. A script cannot
prepare the data of the last row. It gives a cooked
[collision shape](../physics/physics-scene.md) instead, by its reference, as it
does with a material.

A script that puts the same shape on many bodies makes it once with
`shape.create`, and gives its `shape_id`. Such a shape is
[shared, and never changes](../physics/physics-backends.md#shapes-in-the-running-game).
It is used as it was described, with its place, its scale and whether it only
notices. `add_shape` puts one more on a body, at a place of its own.

### Joints, and things of several bodies

- **A joint** ties two bodies (P6): `fixed`, `distance`, `hinge`, `slider` or
  `spherical`. It has an anchor on each body, and can be switched off and on.
- **A group** has members, and does nothing by itself.
- **An articulation** has a root, and links from a parent to a child.
- **Vehicles and soft bodies** come from the scene. They need data that only the
  cook can make. A script finds them on their node with `get_exact`, or on the
  node or one of its parents with `find_in_ancestors`. It then steers the
  vehicle with `set_control_input`, or changes how stiff the soft body is.

Looking at the parents is a function of its own, because it can find the vehicle
of somebody else: the crate on a truck would steer the truck.

What goes with a body goes with it (P7). Changes to groups, articulations,
vehicles and soft bodies
[wait for the next step](../physics/physics-backends.md#changes-that-wait), and
`flush_structural_changes` makes them at once.

### Walk through: letting go

```mermaid
sequenceDiagram
  participant crane as Crane's script
  participant phys as Physics module
  participant sim as Simulation
  Note over crane: 1. on_gameplay
  crane->>phys: 2. Who is below?
  phys-->>crane: Nobody
  crane->>phys: 3. A body for the crate
  phys->>sim: Body at the<br/>place of the node
  crane->>phys: 4. The speed of the hook
  Note over sim: 5. Next step:<br/>it falls
  sim-->>phys: 6. New place
  Note over phys: Writes the node
```

1. The steps of this frame are over.
2. The crane asks with the shape of the crate, down to the quay.
3. The crate has moved with the hook until now, and its body starts there.
4. It leaves the hook with the speed that it had.
5. The next step moves it. It comes in the next frame at the earliest.
6. The node follows, and the crate is seen falling.

**When it fails (P8).** The author computes the speed from the time since the
last frame, and in the first frame this is zero. The speed is infinite. Step 4
is an error that names the function and the line. The crate falls straight down,
because step 3 has been done, and the crane stands still until the script is
corrected.

### What is not so yet

The code departs from this design in these places:

- **A script can end the game.** Removing a joint after one of its bodies is
  gone crashes (P7), and so does a hull whose data is not what the cook has made
  ([#258](https://github.com/abdes/DroidNet/issues/258),
  [#259](https://github.com/abdes/DroidNet/issues/259)).
- **`shape_id` takes only the form.** Its place, its scale and that it only
  notices are lost without a word. `add_shape` does not help: it uses the place
  that it is given ([#267](https://github.com/abdes/DroidNet/issues/267)).
- **A mask with the highest layer is refused**, also the usual value
  `0xFFFFFFFF` itself. A shape that is read with `shape.get` cannot be made
  again from what was read
  ([#267](https://github.com/abdes/DroidNet/issues/267)).
- **`sweep` and `overlap` name no nodes** (P5), and `move` does not name what
  the guard ran into. They give identifiers of bodies, and nothing turns one
  into a node ([#268](https://github.com/abdes/DroidNet/issues/268)).
- **`set_material_params` changes everything.** What is left out of the table
  goes back to its usual value, against the
  [rule for settings](script-api.md#three-kinds-of-answers)
  ([#263](https://github.com/abdes/DroidNet/issues/263)).
- **`is_valid` says yes for a body that is gone**, for joints and all other
  handles too ([#268](https://github.com/abdes/DroidNet/issues/268)).
- **A body cannot be taken off** (P3), nor a character
  ([#268](https://github.com/abdes/DroidNet/issues/268)).
- **`soft_body.create` never works.** It takes no data for the form, and the
  backend refuses a soft body without. `vehicle.create` wants bytes of the
  physics engine that no script can have
  ([#269](https://github.com/abdes/DroidNet/issues/269)).
- **A cooked shape cannot be named.** The data has to be in the script
  ([#269](https://github.com/abdes/DroidNet/issues/269)).
- **Nothing is allowed in the fixed step** (P11). Pushes and questions are
  refused there, so a script cannot give a steady force
  ([#274](https://github.com/abdes/DroidNet/issues/274)).
- **In scene mutation, a script can only put a body or a character on a node and
  make shapes.** All other orders are refused there. Walking needs more than
  leaving out this check: physics forgets in its own turn of this phase that it
  has moved the node of the character itself. It then takes this for a wrong
  write, and a debug build stops. It has to
  [compare the place](../physics/scene-and-simulation.md#the-game-writes-the-place-of-a-crate)
  instead ([#180](https://github.com/abdes/DroidNet/issues/180)).
- **A wrong phase is an answer, and not an error.**
  ([#263](https://github.com/abdes/DroidNet/issues/263)).
- **A body starts at the origin of the world** (P2)
  ([#185](https://github.com/abdes/DroidNet/issues/185)), a second body is
  accepted ([#173](https://github.com/abdes/DroidNet/issues/173)), and there is
  no teleport ([#180](https://github.com/abdes/DroidNet/issues/180)).
- **Contacts are fetched, and one frame late**
  ([#182](https://github.com/abdes/DroidNet/issues/182)). What else is missing
  in contacts and answers is listed in
  [contact and queries](../physics/contact-and-queries.md#what-is-missing).
- **The functions have no definitions**, so nothing checks a script that uses
  them before it runs. The tables [below](#reference) stand in for them
  ([#270](https://github.com/abdes/DroidNet/issues/270)).

## Decisions

| #   | Decision                                                 | Why                                                                                                                    | Rejected                                                                                                                                      |
| --- | -------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | A script speaks of nodes                                 | It knows them, and they say what the thing is                                                                          | Identifiers of bodies. They are what the first version gave, and the crane could not call the guard                                           |
| D2  | All orders are allowed in scene mutation too             | Physics takes them right before the next step, which comes after both                                                  | Only in gameplay, as it was. The script would have to keep an order for the next frame, with no gain                                          |
| D3  | Pushes and questions are allowed in the fixed step       | Scripts have their turn before physics, so nothing is being computed, and a steady force is the same at any frame rate | Refuse them, as it was. A steady force would depend on the number of pictures a second                                                        |
| D4  | Handles have a kind                                      | A joint cannot be given where a body belongs                                                                           | Plain numbers. They are mixed up, and the mistake is seen as an odd movement                                                                  |
| D5  | Looking at the parents is asked for by name              | A guess would steer the vehicle of somebody else                                                                       | `get` that climbs up when it finds nothing                                                                                                    |
| D6  | Vehicles and soft bodies come from cooked content        | They need data that is prepared                                                                                        | Bytes of the physics engine in a script. They are different for each engine and each version of it                                            |
| D7  | The settings of the world are not for scripts            | Gravity and steps are the same for all, and belong to the scene                                                        | Let each script change them                                                                                                                   |
| D8  | There is a largest number for a push, a speed and a size | The simulation squares them, also after dividing by a small mass, and then they are no numbers any more                | To take every finite number: a push of 1e38 crashes the next step. Or to cut off what is too large: the script would not learn of its mistake |

## Limits

- **The largest push and speed** is 1e9 along each axis, in its unit: thirty
  times the thrust of the largest rockets. No part of a shape is further than
  1,000 km from the middle of its body. More is an error, like a number that is
  not finite (P8). A mass, a damping and a friction are not negative.
- **An order needs a step.** At 144 pictures a second, most frames have none, so
  several orders can come together. Pushes add up, and of two speeds the last
  one counts.
- **A script reads a body**, which has the newest place. Its node follows later
  in the frame.
- **There is one world**, the one of the scene that runs.
- **A shape that is made stays** until it is destroyed, or the session ends.

## Reference

Lengths are in metres, angles in radians. What each setting does is explained in
[physics authoring](../physics/physics-authoring.md). A body can be given as its
handle or as its identifier, except in `ignore_bodies`, which takes identifiers.

### `body`

| Function                                                       | Answer              |
| -------------------------------------------------------------- | ------------------- |
| `attach(node, settings)`, `get(node)`                          | Handle or `nil`     |
| `:is_valid()`, `:get_id()`, `:get_body_type()`, `:to_string()` |                     |
| `:get_position()`, `:get_rotation()`                           | Value or `nil`      |
| `:get_linear_velocity()`, `:get_angular_velocity()`            | Value or `nil`      |
| `:set_linear_velocity(v)`, `:set_angular_velocity(v)`          | `true`, `false`     |
| `:add_force(v)`, `:add_impulse(v)`, `:add_torque(v)`           | `true`, `false`     |
| `:add_shape(shape_id, position?, rotation?)`                   | Identifier or `nil` |
| `:remove_shape(identifier)`                                    | `true`, `false`     |

| Setting                             | Usual value                                                     |
| ----------------------------------- | --------------------------------------------------------------- |
| `body_type`                         | `static`. Or `dynamic`, `kinematic`                             |
| `flags`                             | `{ "enable_gravity" }`. Also `is_trigger`, `enable_ccd`, `none` |
| `shape`, or `shape_id`              | A sphere of 0.5                                                 |
| `mass_kg`                           | 1                                                               |
| `linear_damping`, `angular_damping` | 0.05                                                            |
| `gravity_factor`                    | 1                                                               |
| `friction`, `restitution`           | 0.5 and 0                                                       |
| `collision_layer`, `collision_mask` | 0 and all                                                       |

### `character`

| Function                              | Answer                                                                  |
| ------------------------------------- | ----------------------------------------------------------------------- |
| `attach(node, settings)`, `get(node)` | Handle or `nil`                                                         |
| `:is_valid()`, `:get_id()`            |                                                                         |
| `:move(velocity, jump?, dt)`          | `is_grounded`, `position`, `rotation`, `velocity`, `hit_body`; or `nil` |

| Setting                             | Usual value                |
| ----------------------------------- | -------------------------- |
| `shape`, or `shape_id`              | A capsule of 0.5 and 1     |
| `mass_kg`                           | 80                         |
| `max_slope_angle`                   | 0.785, which is 45 degrees |
| `step_height`                       | 0.3                        |
| `step_down_distance`                | 0                          |
| `max_strength`                      | 100                        |
| `character_padding`                 | 0.02                       |
| `penetration_recovery_speed`        | 1                          |
| `predictive_contact_distance`       | 0.1                        |
| `collision_layer`, `collision_mask` | 0 and all                  |

### `query`

| Function                   | Answer                                                        |
| -------------------------- | ------------------------------------------------------------- |
| `raycast(settings)`        | `body_id`, `node`, `position`, `normal`, `distance`; or `nil` |
| `sweep(settings, most?)`   | List of `body_id`, `position`, `normal`, `distance`           |
| `overlap(settings, most?)` | How many, and a list of identifiers of bodies                 |

| Setting                | For            | Usual value                  |
| ---------------------- | -------------- | ---------------------------- |
| `origin`               | Ray, sweep     | The origin of the world      |
| `direction`            | Ray, sweep     | Forward. Any length but zero |
| `max_distance`         | Ray, sweep     | 1000                         |
| `shape`, or `shape_id` | Sweep, overlap | A sphere of 0.5              |
| `center`               | Overlap        | The origin of the world      |
| `collision_mask`       | All            | All layers                   |
| `ignore_bodies`        | All            | None                         |

### `events`

`drain()` gives a list. Each entry has `type`, `node_a`, `node_b`, `body_a`,
`body_b`, `contact_normal` from the first to the second, `contact_position`,
`penetration_depth` and `applied_impulse`. An entry for an end has no place,
direction or depth: they are zero. The impulse is always zero
([#183](https://github.com/abdes/DroidNet/issues/183)).

### `shape` and `joint`

| Function                       | Answer                     |
| ------------------------------ | -------------------------- |
| `shape.create(settings)`       | Identifier or `nil`        |
| `shape.get(identifier)`        | Its settings, or `nil`     |
| `shape.destroy(identifier)`    | `false` while it is in use |
| `joint.create(settings)`       | Handle or `nil`            |
| `joint.destroy(joint)`         | `true`, `false`            |
| `joint.set_enabled(joint, on)` | `true`, `false`            |

Besides the form, a shape has `local_position`, `local_rotation`, `local_scale`,
`is_sensor`, `collision_own_layer` and `collision_target_layers`. The last two
are [not used by Jolt](../physics/physics-authoring.md#which-setting-wins).

| Setting of a joint       | Usual value                                                           |
| ------------------------ | --------------------------------------------------------------------- |
| `type`                   | None: it must be given                                                |
| `body_a_id`, `body_b_id` | None: two different bodies                                            |
| `anchor_a`, `anchor_b`   | The origin of each body                                               |
| `collide_connected`      | `false`. [Not used yet](https://github.com/abdes/DroidNet/issues/135) |
| `stiffness`, `damping`   | 0                                                                     |

### Things of several bodies

| Table          | Functions                                                                                                                                                               |
| -------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `aggregate`    | `create()`, `destroy`, `add_member_body`, `remove_member_body`, `get_member_bodies`                                                                                     |
| `articulation` | `create({ root_body_id })`, `destroy`, `add_link(it, { parent_body_id, child_body_id })`, `remove_link(it, child)`, `get_root_body`, `get_link_bodies`, `get_authority` |
| `vehicle`      | `get_exact(node)`, `find_in_ancestors(node)`, `set_control_input`, `get_state`, `get_authority`, `create`, `destroy`                                                    |
| `soft_body`    | `get_exact(node)`, `find_in_ancestors(node)`, `set_material_params`, `get_state`, `get_authority`, `create`, `destroy`                                                  |

Each of them also has `flush_structural_changes()`, which gives how many changes
were made. `get_authority` says who moves it: `simulation` or `command`.

| Table of settings   | Fields                                                                                                                                                                                             |
| ------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Vehicle, control    | `forward` and `steering` from -1 to 1, `brake` and `hand_brake` from 0 to 1. A larger value is cut. What is left out is 0                                                                          |
| Vehicle, state      | `forward_speed_mps`, `grounded`                                                                                                                                                                    |
| Soft body, material | `stiffness` 0, `damping` 0, `edge_compliance` 0, `shear_compliance` 0, `bend_compliance` as large as possible, `tether_mode` `none`, `euclidean` or `geodesic`, `tether_max_distance_multiplier` 1 |
| Soft body, state    | `center_of_mass`, `sleeping`                                                                                                                                                                       |

`constants` has all words that are used here, such as
`constants.body_type.dynamic`, so that a code editor can offer them.
