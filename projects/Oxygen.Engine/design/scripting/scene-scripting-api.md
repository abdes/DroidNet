# Scripts and the scene

- **Purpose:** What a script can do with nodes, with what is on them, and with
  the sky.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** 2026-12-29

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

A script sits on one node, and works with the whole scene. It finds other nodes
by their names, turns and moves them, makes new ones, and changes what is on
them: what they show, their camera, their light. It can also change the sky and
the fog. What applies to all functions, such as errors and phases, is in the
[script API](script-api.md).

## Why

The crane lifts a crate from the ship to the quay. For this it has to find the
crate, whose name it does not know, because the ship came with another cargo
today. It has to know where the crate is in the harbour, not where it is on the
ship. It has to take it off the ship without a jump. And when the crane driver
switches on the lamp at the hook, it must get dark enough around it to be seen,
because it is evening.

Each of these is one line for the author, or an hour. "Where is it" is the
hardest one. The crane turns, the ship rolls, and each is moved by another
script. If the crane compared where its hook is now with where the crate was
before the ship moved, it would grip beside it.

## What happens

| #   | Situation                                                            | What the script does and gets                                                                        |
| --- | -------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------- |
| O1  | It wants the lamp that belongs to it                                 | It has a [parameter](script-parameters.md) for a node, and the scene names the lamp                  |
| O2  | It wants all crates of the ship that is at the quay                  | It asks for a name pattern, below this ship, and gets a list                                         |
| O3  | The ship leaves, and the script asks again                           | An empty list, and not the crates of the whole harbour                                               |
| O4  | It asks where the hook and the crate are, while others move the ship | Both places are from the last picture, so they fit together                                          |
| O5  | It takes a crate off the ship                                        | It gives it another parent. The crate stays where it is                                              |
| O6  | It lets the crate fall into the water, where it is nobody's          | It gives it no parent. The crate is a root of the scene                                              |
| O7  | It makes a new crate                                                 | An empty node, that it places and gives a form and a material                                        |
| O8  | It removes a ship on which others have put crates                    | The crates go with the ship, unless it has hung them elsewhere before                                |
| O9  | It removes its own node                                              | The rest of its hook still runs, with a node that is gone. Then the script is told that it has ended |
| O10 | It hides the hook                                                    | The hook and all below it are not drawn, and are still there                                         |
| O11 | It switches to the camera in the driver's cabin                      | The next picture is taken from there                                                                 |
| O12 | It wants a whole crane, and not one node                             | It asks for an instance of the crane's scene, with its scripts                                       |
| O13 | It makes it evening                                                  | It changes the sun, which is a lamp like others, and the sky                                         |

## The idea

**A script sees the same nodes as everybody else.**

- There is no copy of the scene for scripts. What a script writes, the next
  script reads. Only the places in the world
  [wait for the engine](#where-a-node-is).
- What is on a node is reached through the node. The camera, the lamp and the
  form have no life of their own.

```mermaid
flowchart TB
  script(["Script"]) --> env["Environment:<br/>sky, fog, exposure"]
  script --> node["Node:<br/>name, place, parent"]
  node --> form["What it<br/>shows"]
  node --> light["Light"]
  node --> camera["Camera"]
  node --> slots["Scripts"]
```

## Terms

- **Node**: an object of the [scene](../runtime/scene-graph.md), with a name, a
  place and a parent. A node without a parent is a **root**.
- **Local** and **world**: where a node is from the point of view of its parent,
  and in the harbour.
- **Path**: names from a root down to a node: `Ship/Deck/Crate`.
- **Query**: a path pattern that can be asked again and again.
- **Surface**: a part of a form that has
  [one material](../content/geometry-asset.md).
- **Environment**: sky, fog, light of the sky and exposure of the scene.

## Design

### Parts

| Part                                                                 | It decides                                    | It refuses to             |
| -------------------------------------------------------------------- | --------------------------------------------- | ------------------------- |
| [Scene](../../src/Oxygen/Scene/Scene.h)                              | Which nodes there are, and what is on them    | Know that scripts exist   |
| [Queries](../../src/Oxygen/Scene/SceneQuery.h)                       | Which nodes fit a path                        | Remember an answer        |
| [Scene functions](../../src/Oxygen/Scripting/Api/Scene/Scene.h)      | How a script names things and what it is told | Hold a state of their own |
| [Environment](../../src/Oxygen/Scene/Environment/SceneEnvironment.h) | Which systems make the sky and the air        | Draw them                 |

They always speak of the scene that is running in this frame.

### The scene

`oxygen.scene` is the scene that runs. It is an object like a node, with
functions and fields:

| What                          | How                                                                                                                   |
| ----------------------------- | --------------------------------------------------------------------------------------------------------------------- |
| `scene:create("Crate", ship)` | A new, empty node, below a parent or as a root                                                                        |
| `scene:destroy(crate)`        | Removes a node with [all below it](#changing-the-tree)                                                                |
| `scene:query("**/Crate")`     | [Finds nodes](#finding-nodes)                                                                                         |
| `scene.active_camera`         | The [camera](#cameras) of the picture. `scene:set_active_camera` changes it, since a node without a camera is refused |
| `scene.environment`           | [The sky and the air](#environment)                                                                                   |

A script can keep it, at the top of its file for example. It always means the
scene that runs, also after the game has gone to another one.

### Finding nodes

The best way to a node is a [parameter](script-parameters.md) (O1). It holds
when somebody renames the lamp, and it is seen in the scene that the script
needs one.

For what is not known before, a script asks for a path:

| Pattern       | It finds                                   |
| ------------- | ------------------------------------------ |
| `Quay/Lamp`   | The nodes `Lamp` right below a root `Quay` |
| `Quay/*/Lamp` | One name of any kind in between            |
| `**/Crate`    | All nodes `Crate`, at any depth            |

Names count as they are written, with capital and small letters. Several nodes
can have one name. Text that is no pattern is a mistake.

**A query** keeps the pattern and the places where to look. It is the only way
to find nodes:

```lua
local Tower = oxygen.script {
  params = { ship = oxygen.param.node { description = "Ship at the quay" } },
}

function Tower:on_start()
  self.cargo = oxygen.scene:query("**/Crate"):scope(self.params.ship)
end

function Tower:on_gameplay()
  if not self.cargo:any() then
    oxygen.log.info("the ship is empty")
  end
end

return Tower
```

| Question  | Answer                    | It looks at                |
| --------- | ------------------------- | -------------------------- |
| `first()` | The first match, or `nil` | The scene, up to the match |
| `any()`   | Whether there is one      | The same                   |
| `count()` | How many                  | All of it                  |
| `all()`   | A list                    | All of it                  |

Nothing is searched when a query is made. Each question walks over the scene as
it is then, so a query can be kept. `scope` gives another query that looks only
below a node (O2), and one more call adds one more place.

**A place that is gone has nothing below it** (O3). If the ship is gone, or a
script gives `nil` because it has none, the answer is empty. Only a query that
was never given a place searches the whole scene. A search that grows from one
ship to the whole harbour, because the ship has left, would remove the wrong
crates.

### Where a node is

A node has a local place, which a script sets, and a place in the world, which
follows from it and from all parents.

| What                                                             | How                                       |
| ---------------------------------------------------------------- | ----------------------------------------- |
| `node.local_position`, `node.local_rotation`, `node.local_scale` | Read and write                            |
| `node.world_position`, `node.world_rotation`, `node.world_scale` | Read                                      |
| `set_local_transform`                                            | Writes all three together                 |
| `translate`, `rotate`, `scale_by`                                | Go on from where the node is              |
| `look_at`                                                        | Turns to a point in the world             |
| `teleport`                                                       | To a position, and a rotation if you like |

**A place in the world is the one of the last update.** The scene computes all
of them together, once in each frame, when the engine loop
[reaches this phase](../engine/frame.md#places-are-computed-once). Nothing that
a script does brings this forward or repeats it. The update comes after the last
hook of the scripts, so what a script reads in a hook is where things were in
the last picture.

- **All places are of one moment.** The hook and the crate are compared as they
  stood together, whichever script has moved something since (O4).
- **What a script writes counts from the next update.** It can read back the
  local place at once, and the place in the world in the next frame.
- **A node that was just made has no place in the world yet.** The answer is
  `nil`, until the first update has seen it. In the first frame of a scene this
  is every node, so `on_start` can get `nil`.
- `look_at` turns the node as seen from its place in the last update, and
  answers `false` when it has none.

Who needs the places of this frame listens to `frame.end` in the phase
[`frame_end`](script-events.md#names). It comes after the update, and is for
reading only.

**`teleport` puts a node somewhere without a way there.** A lift that is written
to another place
[moves there](../physics/scene-and-simulation.md#the-game-moves-the-lift) and
pushes what is in between. One that is teleported is there at once, at rest, and
pushes nobody. The place is relative to the parent, like the other local ones.
It is for nodes that the game moves, and not for what the simulation moves.

`translate` and `rotate` go along the axes of the node itself, unless the script
says otherwise.

What can be read from a node is a field: also its `name` and its `parent`. What
the scene never refuses is written the same way, and an assignment to a node
that is gone does nothing. The rest are functions, which
[answer](script-api.md#what-a-script-is-told). `set_parent` is the one that can
be refused, and says why. `is_alive` is a function too: `node:is_alive()`.

There is no list of the nodes below another one. A scene is mostly flat, and a
harbour has thousands of them. A [query](#finding-nodes) finds those that a
script wants.

A node with a
[body that the simulation moves](../physics/scene-and-simulation.md#who-moves-what)
is not moved this way.

### Changing the tree

This is allowed in [scene mutation](script-api.md#when-what-is-allowed) only.

- **Make**: `scene:create` gives an empty node, below a parent or as a root
  (O7).
- **Hang elsewhere**: `node:set_parent`, which takes `nil` for a root. The node
  stays where it is in the world (O5), or keeps its local place if the script
  asks for that. It stays where all edits so far have put it, also those of this
  frame. Without a parent it becomes a root (O6). A node cannot hang below
  itself.
- **Remove**: `scene:destroy(node)` removes the node with all that is below it
  (O8). To keep something, a script hangs it elsewhere first. The answer is
  `false` when the node was gone already.

What is removed is gone at once. A script that removes its own node ends its
hook normally, and gets [`on_destroy`](script-instances.md#hooks) afterwards
(O9).

### Hiding, and instances

`set_visible(false)` hides a node and all below it that does not say otherwise
(O10). It still moves, collides and runs its scripts.

An instance is
[another scene, placed below a node](../runtime/live-instances.md) (O12). A
script gives a scene, as it gets it from a parameter, and a node. The scene may
have to be loaded, so the script gives a function that is called when the crane
stands there.

### What a node shows

A node shows one [geometry](content-scripting-api.md#a-form-that-is-made). A
script sets it with `renderable_set_geometry`, and gives an asset, or one of the
words for simple forms, such as `"sphere"`. A word that is not one of them is a
mistake, and never becomes a cube.

A geometry has surfaces, and each has a material, a visibility and a shadow of
its own. A node can put its own values in place of those of the geometry, and
take them back:

```lua
local Crate = oxygen.script {
  params = { paint = oxygen.param.asset { kind = "material" } },
}

function Crate:on_start()
  local paint = self.params.paint and oxygen.assets.get_material(self.params.paint)
  local surfaces = self.node:renderable_get_surface_ids()
  if paint and surfaces then
    self.node:renderable_set_material_override(surfaces[1], paint)
  end
end

return Crate
```

A surface is named by its identifier, as text, and not by a number. A number
would mean another surface after the model was changed. What counts is for all
LODs and submeshes that use the surface.

The LOD can be [chosen by the geometry](../content/geometry-asset.md), or by a
rule that the script sets: a fixed one, by distance, or by the error on the
screen.

### Cameras

A node has at most one camera. It is `node.camera`, and each setting is a field
of it, such as `node.camera.fov_y = 0.8`. `camera:set` takes several settings
together, or none of them. So the near and the far plane can both be moved, and
the far one is never before the near one.

| Kind           | What it is for                          | Its own settings                                        |
| -------------- | --------------------------------------- | ------------------------------------------------------- |
| `perspective`  | Sees like an eye                        | `fov_y`, the vertical field of view, and `aspect_ratio` |
| `orthographic` | All keeps its size, for a map or a plan | `left`, `right`, `bottom`, `top`                        |

Both have `near_plane` and `far_plane`, `exposure`, `aspect_mode` and
`viewport`. The aspect follows the picture (`"auto"`), or stays as set
(`"fixed"`). To set a ratio does not change this choice, and the ratio is kept
while the camera follows the picture. A `viewport` is the part of the picture
that the camera fills, and `nil` is the whole.

`scene:set_active_camera` chooses the camera of the picture (O11). It answers
`false`, and changes nothing, if the node has none.

### Lights

A node has at most one light: directional, point or spot. It is `node.light`,
and each setting is a property of it, such as `node.light.range = 12`. Several
settings can be given in one table, when the light is attached and later with
`light:set`. They are taken together, or not at all. So a spot whose cones
change never has, in between, an inner cone that is wider than the outer one.
What each setting means is in [light](../vortex/lighting-properties.md).

**The sun is a directional light** (O13) whose `atmosphere_light_slot` is
`"primary"`. The sky follows it. There is no other sun in the environment.

### Environment

`scene.environment` is always there. It is made of systems, such as fog, and a
scene can have none of them. `fog()` answers `nil` when there is no fog, and
`ensure_fog()` makes one with the usual values. Each system has such a pair. A
script that only wants to look uses the first, and leaves no fog behind.

| System           | What it is                                     | Design                                          |
| ---------------- | ---------------------------------------------- | ----------------------------------------------- |
| `sky_atmosphere` | Air that turns the light of the sun into a sky | [Environment](../vortex/environment-service.md) |
| `sky_light`      | Light that comes from the sky                  | [The same](../vortex/environment-service.md)    |
| `sky_sphere`     | A picture or a colour behind everything        | [The same](../vortex/environment-service.md)    |
| `fog`            | Haze that gets thicker towards the ground      | [The same](../vortex/environment-service.md)    |
| `post_process`   | Exposure, tone, bloom and vignette             | [Exposure](../vortex/exposure.md)               |

Except for the fog, each has `get`, which gives all settings as a table, and
`set`, which takes a table with those that change.

### Scripts on nodes

A script can look at the slots of a node, and add and remove them. A slot is
given a script asset, in the way in which [a scene](starting-scripts.md) gives
it, with values that are [checked](script-parameters.md#which-value-counts) in
the same way. A slot is named by a reference that is good as long as the slot is
there.

### Walk through: from the ship to the quay

```mermaid
sequenceDiagram
  participant crane as Crane's script
  participant scene as Scene
  Note over crane: 1. on_gameplay
  crane->>scene: 2. Where is the hook?
  scene-->>crane: As last seen
  crane->>scene: 3. Crates of the ship?
  scene-->>crane: Seven
  Note over crane: 4. One is close<br/>enough
  Note over crane: 5. on_scene_mutation
  crane->>scene: 6. New parent: the hook
  Note over scene: 7. Same place<br/>in the world
```

1. The crane has its turn. It reads first, and moves afterwards.
2. It asks for the place of its hook in the harbour, and gets the one of the
   last update.
3. The query looks below the ship.
4. The crane compares places in the world, all from the same update. One crate
   is near the hook. Then the crane turns a little further.
5. The tree of nodes can be changed now.
6. The crate gets another parent.
7. Its local place is computed anew, from where the hook and the crate are now,
   with the turn of step 4. So the crate stays where it is, and nothing jumps.

**When it fails (O3).** In between, the ship has left, and was removed with all
its crates. The query has nothing to look at, and finds nothing. The crane waits
for the next ship.

### What is not so yet

The code departs from this design in these places:

- **A text is taken for any material.** `renderable_set_material_override` with
  the reference of an asset, or with any word, answers `true`, and the surface
  gets a white material that was made for this word
  ([#264](https://github.com/abdes/DroidNet/issues/264)).
- **A node cannot be hidden** (O10)
  ([#271](https://github.com/abdes/DroidNet/issues/271)).
- **A script cannot place an instance** (O12)
  ([#271](https://github.com/abdes/DroidNet/issues/271)).
- **A form is set on a node that is gone**, and the answer is `true`
  ([#263](https://github.com/abdes/DroidNet/issues/263)).
- **A script that is added never runs**
  ([#240](https://github.com/abdes/DroidNet/issues/240)). It is given as a path
  of a file, and not as an asset. A value that is set is not checked.
- **Clouds are offered and not drawn.** `ensure_clouds` works, and nothing is
  seen. Drawing them is [put off](../../ROADMAP.md).

Errors and settings that are taken in part are listed in the
[script API](script-api.md#what-is-not-so-yet).

## Decisions

| #   | Decision                                                                                             | Why                                                                                                                                                                                                                | Rejected                                                                                                                                                                    |
| --- | ---------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | A place in the world is that of the last update, and there is one update in a frame                  | The engine loop decides when places are computed. All of them are of one moment, and reading costs nothing                                                                                                         | An update when a script asks, or the one node computed on its own. Each script would decide what a frame costs, and two scripts would see two different scenes in one phase |
| D2  | `destroy` removes all below the node too                                                             | What hangs on a ship belongs to it, and authors know it from other engines. There is one function, and one name to learn                                                                                           | Refuse while something hangs on it, with a second function for the whole. It protects a forgotten crate, but each script that removes a ship has to know both               |
| D3  | A query with a place that is gone finds nothing                                                      | The question was about this ship                                                                                                                                                                                   | Search everywhere. The answer is larger than the question                                                                                                                   |
| D4  | A camera and a light are objects of their own, reached through the node: `node.camera`, `node.light` | A script writes `node.camera.fov_y = 0.8`, and each setting is a field with the name that the engine gives it. The object holds the node and nothing else, so it leads nowhere when the node or the camera is gone | Functions of the node for each setting, such as `camera_set_fov_y_radians`: 24 of them for a camera, and none that a script finds by its name                               |
| D5  | Fields only for what is cheap and simple                                                             | `=` should not hide work, or an answer that matters                                                                                                                                                                | Fields for everything. A refused `node.parent = x` cannot answer                                                                                                            |
| D6  | Surfaces are named by identifiers                                                                    | They stay right when the model changes                                                                                                                                                                             | Numbers of submeshes                                                                                                                                                        |
| D7  | The sun is a light on a node                                                                         | It is turned, found and changed like any lamp                                                                                                                                                                      | A sun in the environment, as it was once. There were two places that said where the sun is                                                                                  |
| D8  | Reading and making are two functions                                                                 | Looking at the fog must not make fog                                                                                                                                                                               | One function that makes what is missing                                                                                                                                     |
| D9  | The scene is an object, and creates and destroys nodes                                               | It owns them; a node is only a handle. Like each thing, it has functions and fields                                                                                                                                | A table of functions, as for `oxygen.math`. `destroy` on the node: what makes a node and what ends it would stand in two places                                             |
| D10 | A query is the only way to find nodes                                                                | One thing to learn. `first` stops as early as a function of its own would                                                                                                                                          | `find_one`, `find_many`, `count` and `exists` beside it, which all took a pattern and a place                                                                               |

## Limits

- **A search walks over nodes.** `**/Crate` looks at each node of the scene, and
  a path without `**` only at the branches that fit. A script that searches in
  every frame keeps the nodes instead.
- **There is no event for a change of the scene.** Nobody tells a script that a
  node was made or removed. The names `scene.…` are
  [kept](script-events.md#names) for it.
- **Making many nodes at once** takes its time in one frame. A script that makes
  a thousand crates makes some in each frame.

## Reference

All names and types are in the
[definitions](checking-scripts.md#the-definitions). These are the shapes and
values that the types do not explain.

| Setting                       | What to know                                                                                                                                                                                                                                                     |
| ----------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| LOD rule                      | `{ kind = "fixed", index }`, `{ kind = "distance", hysteresis_ratio, thresholds }`, `{ kind = "screen_space_error", enter_finer_sse, exit_coarser_sse }`. `get_lod_policy` gives the rule in effect: that of the node, else of the geometry, else the finest LOD |
| `submesh_casts_shadows`       | Says what the surface does, without the shadow flag of the node                                                                                                                                                                                                  |
| `get_world_bounding_sphere`   | `x`, `y`, `z` and the radius `w`                                                                                                                                                                                                                                 |
| Shadow of a light             | `bias`, `normal_bias`, `contact_shadows`, `resolution_hint`: `low`, `medium`, `high`, `ultra`                                                                                                                                                                    |
| Fog                           | One function for each setting. The model is `exponential_height` or `volumetric`                                                                                                                                                                                 |
| `post_process:set`            | With `false` comes a second value: a text that says why                                                                                                                                                                                                          |
| `auto_exposure_metering_mask` | The key of a texture in this run, as text, since it can have 64 bits. `"0"` takes it away                                                                                                                                                                        |
| `runtime_id`                  | Two numbers for a log. Another scene, or another run, can use them for another node                                                                                                                                                                              |
