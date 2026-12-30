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

| #   | Situation                                                                      | What the script does and gets                                                                           |
| --- | ------------------------------------------------------------------------------ | ------------------------------------------------------------------------------------------------------- |
| O1  | It wants the lamp that belongs to it                                           | It has a [parameter](script-parameters.md) for a node, and the scene names the lamp                     |
| O2  | It wants all crates of the ship that is at the quay                            | It asks for a name pattern, below this ship, and gets a list                                            |
| O3  | The ship leaves, and the script asks again                                     | An empty list, and not the crates of the whole harbour                                                  |
| O4  | It asks where the hook and the crate are, while others move the ship           | Both places are from the last picture, so they fit together                                             |
| O5  | It takes a crate off the ship                                                  | It gives it another parent. The crate stays where it is                                                 |
| O6  | It lets the crate fall into the water, where it is nobody's                    | It gives it no parent. The crate is a root of the scene                                                 |
| O7  | It makes a new crate                                                           | It is there with its place, its form and its material, or it is not made                                |
| O8  | It removes a ship on which others have put crates                              | The crates go with the ship, unless it has hung them elsewhere before                                   |
| O9  | It removes its own node                                                        | The rest of its hook still runs, with a node that is gone. Then the script is told that it has ended    |
| O10 | It hides the hook                                                              | The hook and all below it are not drawn, and are still there                                            |
| O11 | It switches to the camera in the driver's cabin                                | The next picture is taken from there                                                                    |
| O12 | It wants a whole crane, and not one node                                       | It asks for an instance of the crane's scene, with its scripts                                          |
| O13 | It makes it evening                                                            | It changes the sun, which is a lamp like others, and the sky                                            |
| O14 | It wants one more of the same enemy                                            | A copy with all that hangs below it. Its scripts start, and know nothing of the first one               |
| O15 | It paints a ship that has forty nodes                                          | It says it once, for the ship                                                                           |
| O16 | It shows where a crane will stand, as a ghost                                  | All of the crane gets one material                                                                      |
| O17 | It changes only what was painted red                                           | It names the material, and not the parts                                                                |
| O18 | The player points at the quay with the mouse, to say where a crane shall stand | It asks for the ray under the mouse, and where the ray meets the ground                                 |
| O19 | It freezes a crane for three seconds                                           | It puts the script `frozen` on it. This one stops the crane, and takes itself off when the time is over |
| O20 | It wants to know whether the crane is frozen already                           | It asks for the scripts on the node that run `frozen`, and gets an empty list                           |
| O21 | A cutscene begins, and nobody may move                                         | It switches their scripts off, and on again later. All go on where they were                            |
| O19 | It writes a name over a sailor                                                 | It asks where the head of the sailor is in the picture                                                  |

## The idea

**A script sees the same nodes as everybody else.**

- There is no copy of the scene for scripts. What a script writes, the next
  script reads. Only the places in the world
  [wait for the engine](#where-a-node-is).
- What is on a node is reached through the node. The camera, the lamp and the
  form have no life of their own.
- A script works with **things**, and not with nodes. An imported ship can have
  forty nodes, and its author still says "the ship". So what is said to a node
  about how it looks is for all that hangs below it.
- **What the author of a scene has made is the original.** A script starts from
  it, sees it, and changes it. The file of the model below it does not count any
  more.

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
- **Selection**: surfaces of a thing, to be changed together.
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

| What                           | How                                                                                                                   |
| ------------------------------ | --------------------------------------------------------------------------------------------------------------------- |
| `scene:create("Crate", { … })` | Makes a node, [complete from the beginning](#changing-the-tree)                                                       |
| `scene:copy(enemy, { … })`     | [One more of the same](#changing-the-tree), with all below it                                                         |
| `scene:destroy(crate)`         | Removes a node with [all below it](#changing-the-tree)                                                                |
| `scene:query("**/Crate")`      | [Finds nodes](#finding-nodes)                                                                                         |
| `scene.active_camera`          | The [camera](#cameras) of the picture. `scene:set_active_camera` changes it, since a node without a camera is refused |
| `scene.environment`            | [The sky and the air](#environment)                                                                                   |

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

`query:hearing("hit")` looks only for nodes with a script that
[hears this](script-declarations.md#finding-things), and
`query:with_state("health")` for those that have this state.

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
[`frame_end`](script-events.md#events-of-the-engine). It comes after the update,
and is for reading only.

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

- **Make**: `scene:create` gives a node with all that the script names (O7):

  ```lua
  local crate = oxygen.scene:create("Crate", {
    parent = quay,
    local_position = spot,
    geometry = "cube",
    material = self.params.wood,
  })
  ```

  The names are those of the [fields of a node](#where-a-node-is), and all can
  be left out. The assets are found before the node is made. So a mistake in one
  of them leaves nothing half made in the scene.

- **Copy**: `scene:copy` gives one more of a node, with all below it: what it
  shows, its lights and cameras, and its scripts, which start anew (O14). A
  script parameter that names a node inside the thing names the one in the copy.
  The copy hangs beside the original and at the same place, and takes the same
  settings as `create`, and a `name`:

  ```lua
  local enemy = oxygen.scene:copy(self.params.enemy, { local_position = spot })
  ```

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

`ship.visible = false` hides a node and all below it that does not say otherwise
(O10). What is hidden still moves, collides and runs its scripts.
`casts_shadows` and `receives_shadows` work in the same way. Reading one of them
gives what was set last, also in the same frame.

`nil` is a value here: it says that nothing is set on the node itself, so it
follows its parent.

| `node.visible` | The node is                           |
| -------------- | ------------------------------------- |
| `true`         | Shown, also when its parent is hidden |
| `false`        | Hidden                                |
| `nil`          | Shown or hidden, as its parent is     |

A surface has no parent to follow. So its `visible` is `true` or `false`, and
`nil` is a mistake.

An instance is
[another scene, placed below a node](../runtime/live-instances.md) (O12). A
script gives a scene, as it gets it from a parameter, and a node. The scene may
have to be loaded, so the script gives a function that is called when the crane
stands there.

### What a node shows

A node shows one [geometry](content-scripting-api.md#a-form-that-is-made). It is
a field:

```lua
node.geometry = "sphere"              -- a simple form
node.geometry = self.params.hull      -- a geometry that is loaded
node.geometry = nil                   -- nothing any more
```

A word that is no form is a mistake, and never becomes a cube.

**How a thing looks is set through a selection.** `ship:surfaces()` is all
surfaces of the ship, however many nodes it has (O15). What is set on it holds
for each of them:

```lua
local Shipyard = oxygen.script {
  params = {
    ship = oxygen.param.node { description = "Ship in the dock" },
    old_paint = oxygen.param.asset { kind = "material" },
    new_paint = oxygen.param.asset { kind = "material" },
    ghost = oxygen.param.asset { kind = "material" },
  },
}

function Shipyard:on_start()
  self.wears = {}
  for _, surface in self.params.ship:surfaces():all() do
    self.wears[surface] = surface.material
  end
end

function Shipyard:show_as_ghost(is_ghost)
  for surface, material in self.wears do
    surface.material = if is_ghost then self.params.ghost else material
  end
end

function Shipyard:repaint()
  self.params.ship:surfaces(self.params.old_paint).material = self.params.new_paint
end

return Shipyard
```

| Field of a selection | It says                                                                  |
| -------------------- | ------------------------------------------------------------------------ |
| `material`           | What the surfaces wear                                                   |
| `visible`            | Whether they are drawn                                                   |
| `casts_shadows`      | Whether they throw shadows                                               |
| `tint`               | What their colour is multiplied with, from 0 to 1. White changes nothing |
| `glow`               | Light that they give off in addition. Black changes nothing              |
| `opacity`            | How much of them is there, from 0 to 1                                   |

**What is set is what it is.** The first value is that of the author: the
material that the scene has put on the surface, or that of the model where the
scene has said nothing. A script that paints something for a while reads what it
wears before, and sets that again. It does this once, when it starts, and not
each time: an enemy that is hit twice is white at the second hit. `nil` is a
mistake for `material`, since a surface always wears something. So the look of
an imported model never comes back by accident, when an author has replaced it.

**A flash, a tint or a ghost that fades needs no other material.** `tint`,
`glow` and `opacity` lie on what the thing wears, whatever that is. Each has a
value that changes nothing, so nobody has to remember what was there before:

```lua
function Bot:on_gameplay(dt)
  self.flash = math.max(0, self.flash - dt / 0.15)
  self.node:surfaces().glow = vector.one * 5 * self.flash
end
```

**A line around a thing, and its shape behind a wall,** are of the whole thing
and not of a surface. They are fields of the node: `tower.outline = green`, and
`giant.silhouette = red`. Both are `nil` for none, and go for all below the node
that has none of its own.
[Effects of one object](../vortex/object-effects/README.md) has all five.

**A script selects by the material** that the surfaces wear now (O17). Who wants
to find them again after painting them keeps them: `:all()` gives a list. A
material is an [asset](content-scripting-api.md#what-comes-with-the-scene),
which holds when something is renamed. The name of a surface does not serve for
this: it comes from the file of the model, where it can be missing, or stand
there twice.

**A selection is a question, and not a list.** It looks at the thing each time
it is used, so it can be kept, and still holds after the ship has got a new
mast. It can only be set: ten surfaces can wear ten materials, and there would
be no true answer to read. `ship:surfaces():all()` gives the surfaces one by
one, to look at them or to treat one differently. Each has the same fields, to
read too, and `node`, `name` and `id`.

**What hangs on a thing is a part of it.** An enemy is painted with the weapon
in its hand. Crates on a ship become ghosts with the ship. Who does not want
this selects by a material.

`world_bounds` is the room that the whole thing takes in the world, as of the
last update: `min`, `max` and `center`. A bar over the head of an enemy stands
at its `max.z`. It is `nil` as long as nothing of it shows anything.

The level of detail is [chosen by the geometry](../content/geometry-asset.md). A
script can set `lod_policy` instead: a fixed level, by distance, or by the size
in the picture. It is a value like the others, and `nil` is a mistake.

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

### Between the picture and the scene

A player points at the picture, and the script has to know what is meant in the
scene (O18). It takes three lines, as in other engines:

```lua
local mouse = oxygen.input.mouse.position
local ray = mouse and eye.camera:screen_point_to_ray(mouse)
local place = ray and ray:hit_plane(vector.zero, vector.create(0, 0, 1))
```

| A script writes                     | It gets                                                                                      |
| ----------------------------------- | -------------------------------------------------------------------------------------------- |
| `oxygen.input.mouse.position`       | Where the mouse is in the picture, also over a panel. `nil` when it is outside               |
| `oxygen.input.mouse.is_over_ui`     | Whether a user interface has the mouse                                                       |
| `camera:screen_point_to_ray(point)` | A ray with an `origin` and a `direction`, whose length is 1. Physics takes the same two      |
| `ray:hit_plane(point, normal)`      | Where the ray meets a plane, such as the ground. `nil` when it does not                      |
| `camera:world_to_screen(position)`  | The way back (O19): `x` and `y` in the picture, and in `z` how far ahead of the camera it is |

**A place in the picture is counted in pixels from its top left corner.** They
are the pixels of the window. When the renderer draws fewer of them, nothing
changes for a script. Bars beside the picture do not belong to it.

**All of this is about the picture that the player sees**, which is the last
one. So a script that moves the camera and then asks gets what was under the
mouse when the player clicked.

**A panel over the scene takes clicks, and hides nothing.** A click on a button
is for the button, and no action of the game happens. The position goes on, so a
crane in the hand follows the mouse behind the panel. A script that reacts to
what is under the mouse, or to a key that means it, asks `mouse.is_over_ui`
first. Which panel takes what is decided by the user interface, for each event.

**What is behind the camera has no place in the picture**, and `world_to_screen`
answers `nil`. What is beside the picture has one: an arrow at the edge can
point to a ship that is out of view.

What a ray hits of the things in the scene is a question to
[physics](physics-scripting-api.md).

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

A thing can learn something while the game runs. A crane that is hit by frost
stands still and is blue, and after three seconds it is as before. Nobody writes
this into the script of the crane. It is a script of its own, which is put on
the crane, and takes itself off:

```lua
-- frozen.lua
local Frozen = oxygen.script {
  params = { seconds = oxygen.param.float { default = 3, unit = "s" } },
}

function Frozen:on_start()
  self.left = self.params.seconds
  self.node:surfaces().tint = vector.create(0.5, 0.8, 1.0)
end

function Frozen:on_gameplay(dt)
  self.left -= dt
  if self.left <= 0 then
    self.script:remove()
  end
end

function Frozen:on_destroy()
  self.node:surfaces().tint = vector.one
end

return Frozen
```

Whoever freezes the crane has this script as a
[parameter](script-parameters.md#the-declaration). So it is loaded with the
scene, and a tool can show it:

```lua
if #crane:scripts(self.params.frozen) == 0 then
  crane:add_script(self.params.frozen, { params = { seconds = 5 } })
end
```

- **`node:scripts()` lists the scripts on this node**, and not those below it: a
  script belongs to one node. With an asset, only those that run this one.
- **`node:add_script(asset, settings)`** gives what it has added, or `nil` and
  why not. Its code is there when the call returns, and it starts with the next
  tick, on every machine. The first time, the engine may have to compile it, and
  the tick waits for that.
- **`script:remove()`** lets a hook that runs come to its end. Then the script
  is told with `on_destroy`.

What a script holds of another one is a [handle](script-api.md#handles) like all
others:

```lua
local walk = crane:scripts(self.params.walk)[1]
if walk then
  walk.params.speed = 4      -- it reads the new value the next time
  walk.params.speed = nil    -- the usual value counts again
  walk.enabled = false       -- it stands still
end
```

**The values are checked** as those of
[a scene](script-parameters.md#which-value-counts) are. Here a script gives
them, so a name that is not declared and a value of the wrong kind are mistakes,
and then nothing is added.

**Who is switched off keeps all that it knows.** None of its hooks is called,
and it hears no event. When it is switched on, it goes on where it was. What
happened in between it has missed. That is what a cutscene needs, or a bot that
is stunned: with `remove` and `add_script`, everybody would begin anew.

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

- **A script cannot place an instance** (O12)
  ([#271](https://github.com/abdes/DroidNet/issues/271)).
- **Clouds are offered and not drawn.** `ensure_clouds` works, and nothing is
  seen. Drawing them is [put off](../../ROADMAP.md).

Errors and settings that are taken in part are listed in the
[script API](script-api.md#what-is-not-so-yet).

## Decisions

| #   | Decision                                                                                             | Why                                                                                                                                                                                                                | Rejected                                                                                                                                                                                                  |
| --- | ---------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | A place in the world is that of the last update, and there is one update in a frame                  | The engine loop decides when places are computed. All of them are of one moment, and reading costs nothing                                                                                                         | An update when a script asks, or the one node computed on its own. Each script would decide what a frame costs, and two scripts would see two different scenes in one phase                               |
| D2  | `destroy` removes all below the node too                                                             | What hangs on a ship belongs to it, and authors know it from other engines. There is one function, and one name to learn                                                                                           | Refuse while something hangs on it, with a second function for the whole. It protects a forgotten crate, but each script that removes a ship has to know both                                             |
| D3  | A query with a place that is gone finds nothing                                                      | The question was about this ship                                                                                                                                                                                   | Search everywhere. The answer is larger than the question                                                                                                                                                 |
| D4  | A camera and a light are objects of their own, reached through the node: `node.camera`, `node.light` | A script writes `node.camera.fov_y = 0.8`, and each setting is a field with the name that the engine gives it. The object holds the node and nothing else, so it leads nowhere when the node or the camera is gone | Functions of the node for each setting, such as `camera_set_fov_y_radians`: 24 of them for a camera, and none that a script finds by its name                                                             |
| D5  | Fields only for what is cheap and simple                                                             | `=` should not hide work, or an answer that matters                                                                                                                                                                | Fields for everything. A refused `node.parent = x` cannot answer                                                                                                                                          |
| D6  | Surfaces are named by identifiers                                                                    | They stay right when the model changes                                                                                                                                                                             | Numbers of submeshes                                                                                                                                                                                      |
| D7  | The sun is a light on a node                                                                         | It is turned, found and changed like any lamp                                                                                                                                                                      | A sun in the environment, as it was once. There were two places that said where the sun is                                                                                                                |
| D8  | Reading and making are two functions                                                                 | Looking at the fog must not make fog                                                                                                                                                                               | One function that makes what is missing                                                                                                                                                                   |
| D9  | The scene is an object, and creates and destroys nodes                                               | It owns them; a node is only a handle. Like each thing, it has functions and fields                                                                                                                                | A table of functions, as for `oxygen.math`. `destroy` on the node: what makes a node and what ends it would stand in two places                                                                           |
| D10 | A query is the only way to find nodes                                                                | One thing to learn. `first` stops as early as a function of its own would                                                                                                                                          | `find_one`, `find_many`, `count` and `exists` beside it, which all took a pattern and a place                                                                                                             |
| D11 | What is said about the look of a node is for all below it                                            | An imported model has as many nodes as its artist liked. The author of a script means the whole thing                                                                                                              | For one node. Every script would walk over the tree itself, and miss a part                                                                                                                               |
| D12 | Surfaces are selected by the material that they wear                                                 | It is an asset, so it is safe when files change, and a surface is the part of a mesh that wears one material                                                                                                       | By their names, which files repeat or leave out; by identifiers, which no author can read; by numbers, which change with the model                                                                        |
| D13 | A selection can only be set                                                                          | There is no one answer for many surfaces                                                                                                                                                                           | To give the value when all have the same, and `nil` if not. A script would have to ask for `nil` each time                                                                                                |
| D14 | `nil` as a material to select by is a mistake                                                        | A parameter that nobody has set would paint the whole ship                                                                                                                                                         | To take it as if it was left out                                                                                                                                                                          |
| D15 | A node is made complete, in one call                                                                 | Nothing half made is ever in the scene, and nobody has to clean up after a mistake                                                                                                                                 | An empty node, that is filled line by line                                                                                                                                                                |
| D16 | A place in the picture is in pixels of the window, from the top left                                 | Authors know it from other engines, and it is what an interface over the scene is laid out in                                                                                                                      | A part of the picture, from 0 to 1. Every author would multiply by a size first; pixels of what the renderer draws, which change with a setting of the player                                             |
| D17 | What has no place in the picture is `nil`                                                            | A name of somebody behind the player cannot appear by mistake, and the checker reports who forgets it                                                                                                              | A number that means nothing, with a second answer that says so                                                                                                                                            |
| D18 | Where the mouse is and who has it are two questions                                                  | A chair in the hand goes on following the mouse when a panel is in the way                                                                                                                                         | No position over a panel. The chair would vanish each time, and a game has many panels                                                                                                                    |
| D19 | No way back to the look of the model                                                                 | An author replaces a look on purpose, and a script paints on that. `material = nil` reads as "no material"                                                                                                         | `nil` gives back what the model has. It showed what the author had replaced, and said it with the word for nothing; a second layer for the game, of which each script would have to know whose turn it is |
| D20 | A script is put on a node as an asset                                                                | It is known before the game runs: it is loaded, checked, and a tool can show it                                                                                                                                    | A path, or a text. Nobody would know of it before it fails                                                                                                                                                |
| D21 | Switching off is for each script, and it forgets nothing                                             | A cutscene stops the feet and not the lantern, and all go on in mid-step                                                                                                                                           | A flag in each script, which each author would have to remember. Or to switch off the node, with what is drawn                                                                                            |
| D22 | A script finds itself as `self.script`                                                               | It is the same handle that others have, and one more name in `self` is enough                                                                                                                                      | `self:remove()`. It would take a name in the table that belongs to the author                                                                                                                             |

## Limits

- **The order of a script is set when it is added**, and stays.
- **No script is made from a text** while the game runs. It is always an asset,
  so it is checked and cooked like all others.
- **What a script has asked to be loaded still comes while it is switched off**,
  since it would be lost otherwise.
- **A scene cannot switch a script off** from the beginning. Another script
  does.
- **A copy has no body.** Physics is not a part of the node. A script gives the
  copy [a body of its own](physics-scripting-api.md#bodies).
- **A copy is ready when its original is.** While a script is still compiled
  from its text, a copy of its node does not get it. This does not happen with
  cooked scripts.
- **A search walks over nodes.** `**/Crate` looks at each node of the scene, and
  a path without `**` only at the branches that fit. A script that searches in
  every frame keeps the nodes instead.
- **A script learns where the mouse points, and not at which node.** Without a
  body there is nothing for a ray of physics to hit. What is seen under the
  mouse is the rest of [RT-08](../../ROADMAP.md#rt-08).
- **There is one picture.** The mouse and the cameras answer for the main view.
- **There is no event for a change of the scene.** Nobody tells a script that a
  node was made or removed. The names `scene.…` are
  [kept](script-events.md#events-of-the-engine) for it.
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
