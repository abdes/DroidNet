# Scripts and content

- **Purpose:** How a script gets materials and geometry, from the content of the
  game or made on the spot.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** 2026-12-24

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

A script that paints a crate needs the paint. Mostly the paint came with the
scene, because the scene knows that the script uses it, and the script takes it
in one line. Sometimes a script decides only in the game what it needs. Then it
asks for it, goes on, and is told when it is there. For simple things it needs
no content at all: it makes a sphere, or a red material.

## Why

At the quay, crates are painted in the colour of the ship that takes them. There
are three ships today, and thirty in the game. If the scene brought all thirty
paints, it would load slowly for paints that nobody sees. If the script loaded a
paint in the moment in which the crate is painted, the game would stand still
until the disk has answered.

And while an artist has not made the crates yet, the programmer wants to try the
crane anyway, with grey boxes.

## What happens

| #   | Situation                                       | What the script does and gets                                                             |
| --- | ----------------------------------------------- | ----------------------------------------------------------------------------------------- |
| M1  | The scene has chosen the paint of the crate     | The paint is a parameter. It is in memory when the script starts, and the script takes it |
| M2  | A ship arrives, and the script needs its paint  | It asks for the paint, and goes on. A few frames later its function gets it               |
| M3  | The paint is not in the content of this game    | Its function gets `nil`. The crate stays grey                                             |
| M4  | The crate is gone when the paint arrives        | The function is called, and sees that the [node is gone](script-api.md#handles)           |
| M5  | The script has ended when the paint arrives     | The function is not called                                                                |
| M6  | Forty scripts ask for the same paint            | It is loaded once, and all get it                                                         |
| M7  | A script needs a grey box                       | It makes one, with the size that it wants                                                 |
| M8  | Two scripts make boxes of different size        | Each sees its own                                                                         |
| M9  | A script makes a box with a height of minus one | An error. No other box appears instead                                                    |

## The idea

**A script names content, and never a file. What it holds stays in memory.**

- The name is the reference that a parameter gives. It is right wherever the
  content comes from: a folder at the programmer's desk, or a pak of the player.
- As long as a script holds a material, nobody takes it away. When it lets go,
  the engine cleans up.

```mermaid
flowchart LR
  param["Parameter:<br/>a reference"] --> has{"In memory?"}
  has -->|yes| get["Take it"]
  has -->|no| load["Ask for it"]
  load -->|later| get
  make["Make a sphere"] --> use["Put it on<br/>a node"]
  get --> use
```

## Terms

- **Asset**: a piece of [cooked content](../content/content-model.md) with a
  name of its own, such as a material.
- **Reference**: this name, as text: `01234567-89ab-cdef-0123-456789abcdef`.
- **In memory**: loaded, and ready to be used at once.
- **Made**: created by the script while the game runs, and not cooked.

## Design

### Parts

| Part                                                                                       | It decides                                        | It refuses to                      |
| ------------------------------------------------------------------------------------------ | ------------------------------------------------- | ---------------------------------- |
| [Asset loader](../content/asset-loader.md)                                                 | What is loaded, and how long it stays             | Know who asks                      |
| [Content functions](../../src/Oxygen/Scripting/Bindings/Packs/Content/ContentBindings.cpp) | How a script asks, and in which moment it is told | Load by themselves                 |
| [Simple forms](../../src/Oxygen/Data/ProceduralMeshes.h)                                   | The points and triangles of a sphere or a box     | Correct a size that makes no sense |

### What comes with the scene

A script that knows what it needs says so with a
[parameter for an asset](script-parameters.md). The scene names the paint, so
the paint is part of what the
[scene brings along](../content/scene-asset.md#what-a-load-brings-into-memory).
`get_material(reference)` then never answers `nil` (M1). This is the usual way.
The reference is followed when content is packed, and when an asset is renamed.

`get_…` and `has_…` look only into memory. They never start a load.

### Asking for it later

```lua
local Crate = oxygen.script {
  params = { paint = oxygen.param.asset { kind = "material" } },
}

function Crate:apply(material)
  local surfaces = self.node:renderable_get_surface_ids()
  if surfaces then
    self.node:renderable_set_material_override(surfaces[1], material)
  end
end

function Crate:repaint(reference)
  oxygen.assets.load_material_async(reference, function(material)
    if material then
      self:apply(material)
    end
  end)
end

function Crate:on_start()
  if self.params.paint then
    self:repaint(self.params.paint)
  end
end

return Crate
```

- The call answers `true` when the load has begun, and `false` when this game
  has no content at all.
- The function is called exactly once, in the
  [gameplay phase](script-api.md#functions-that-are-called-later) of a later
  frame, also when the asset was in memory already. So the lines after the call
  always run first.
- It gets the asset, or `nil` if it cannot be loaded (M3). The
  [loader](../content/asset-loader.md) writes the reason to the log.
- It [belongs to the script](script-api.md#functions-that-are-called-later)
  (M5).

This works for materials, geometry, scripts, input actions and input contexts. A
scene is not loaded, but [placed](scene-scripting-api.md#hiding-and-instances).

### How long it stays

A script that holds an asset is one of its users. When the last user lets go, it
may stay for a while in case somebody comes back. `trim_cache()` throws out what
nobody uses, for example after a level.

A script holds an asset until the variable is empty _and_ Lua has cleaned up,
which happens in its own time. A node that shows the material uses it as well,
so a script can forget it as soon as it has put it on.

### A form that is made

`create_procedural_geometry` makes a simple form (M7):

| Form              | What can be set                                                    |
| ----------------- | ------------------------------------------------------------------ |
| `cube`            |                                                                    |
| `subdivided_cube` | `segments`                                                         |
| `sphere`          | `latitude_segments`, `longitude_segments`                          |
| `capsule`         | `hemisphere_segments`, `radial_segments`, `height`, `radius`       |
| `icosphere`       | `subdivision_level`, from 0                                        |
| `plane`           | `x_segments`, `y_segments`, `size`                                 |
| `cylinder`        | `segments`, `height`, `radius`                                     |
| `cone`            | `segments`, `height`, `radius`                                     |
| `torus`           | `major_segments`, `minor_segments`, `major_radius`, `minor_radius` |
| `quad`            | `width`, `height`                                                  |

What is left out has its
[usual value](../../src/Oxygen/Data/ProceduralMeshDefaults.h). A value that
makes no sense, an unknown setting and an unknown form are mistakes (M9).
Nothing is bent into something that works: whoever sees a cube where a torus
should be looks for the fault in the wrong place.

Z is up. Capsule, cylinder and cone stand along Z, a plane lies in XY, and a
quad stands in XZ and looks along -Y. The height of a capsule includes its two
caps. A [physics capsule](physics-scripting-api.md#shapes) of the same size has
a `half_height` of `height / 2 - radius`.

**Two forms are different things**, also when they are made with the same words
(M8). A script that needs the same box a hundred times makes it once, and gives
it to a hundred nodes. The short words of
[`renderable_set_geometry`](scene-scripting-api.md#what-a-node-shows) do this by
themselves: there is one sphere for all.

`create_material_with_base_color` makes a plain material with a colour.
`create_default_material` and `create_debug_material` give the ones that the
engine uses itself. Such things are for trying out, for tools and for simple
games. They are not cooked, and cannot be named by a scene.

### What a script does not decide

**Which content the game has** is decided by the host that starts it. A script
gets no way to add a pak or a folder, or to take all content away. It cannot
[open files](script-instances.md#what-a-script-can-reach) either.

**Textures and buffers** are parts of a material and of a geometry. They have no
reference of their own, so a script does not name them. It changes the material.

### Walk through: the paint of a ship

```mermaid
sequenceDiagram
  participant node as Crate
  participant crate as Crate's script
  participant loader as Asset loader
  crate->>loader: 1. Paint of the ship?
  loader-->>crate: true: it has begun
  Note over crate: 2. on_gameplay,<br/>the crate is grey
  Note over loader: 3. Reads the paint<br/>and its images
  loader->>crate: 4. Here it is
  crate->>node: 5. Paint the surface
```

1. The ship has come. The script asks for its paint.
2. The game goes on for some frames.
3. The loader reads beside the game. If another crate asks for the same paint,
   it waits for the same load (M6).
4. In a later frame, the script's function is called in gameplay, after the
   hooks.
5. The crate is seen with its paint in this frame.

**When it fails (M3).** The pak with the ships of this month is not installed.
In step 4, the function gets `nil`, and the crate stays grey. The log says which
asset is missing.

### What is not so yet

The code departs from this design in these places:

- **Two made forms of the same kind are not drawn** (M8). They get the same name
  in the engine, whatever their size, and the renderer takes them for one thing
  that changes all the time. Neither appears while both are in the picture
  ([#262](https://github.com/abdes/DroidNet/issues/262)).
- **The function is called after the script has ended** (M5), and does not find
  the scene. The [script API](script-api.md#what-is-not-so-yet) has the rest
  ([#261](https://github.com/abdes/DroidNet/issues/261)).
- **Input actions and contexts are not loaded.** The function is called at once,
  inside the call, with what is in memory, and the call answers `false`
  ([#261](https://github.com/abdes/DroidNet/issues/261)).
- **An unknown setting of a form is skipped**, and an unknown form is `nil`
  ([#263](https://github.com/abdes/DroidNet/issues/263)).
- **A script can change which content there is**: `add_pak_file`,
  `add_loose_cooked_root` and `clear_mounts` take any path
  ([#272](https://github.com/abdes/DroidNet/issues/272)).
- **Functions for textures and buffers want a number that no script can have.**
  Nothing gives one, except the functions `mint_synthetic_…_key`, whose number
  belongs to no texture. For the same reason, a script cannot give the sky a
  picture ([#272](https://github.com/abdes/DroidNet/issues/272)).

## Decisions

| #   | Decision                                    | Why                                                       | Rejected                                                                                   |
| --- | ------------------------------------------- | --------------------------------------------------------- | ------------------------------------------------------------------------------------------ |
| D1  | Content is named by a reference             | It holds in a folder and in a pak, and when it is renamed | A path. It is not followed when something is renamed or packed                             |
| D2  | Looking and loading are different functions | A script knows which line can take time                   | `get` that loads if necessary. The game would stand still in the middle of a line          |
| D3  | The function is always called later         | The lines after the call run in the same order each time  | Call it at once when the asset is there. The order would depend on what others have loaded |
| D4  | Holding is using                            | Nobody has to remember to give back                       | A function that gives back. It is forgotten, or called twice                               |
| D5  | Each made form is its own                   | Two sizes are two forms                                   | One for each word. The second script would change the box of the first                     |
| D6  | The host decides on the content             | A script of one crane would change the game for all       | Let scripts add paks, as it was. It is a way to any file of the machine                    |
| D7  | A wrong size is an error                    | It is seen where it is written                            | Take the nearest size that works                                                           |

## Limits

- **A script cannot ask what content there is.** It uses what it was given.
- **A load has no order of importance**, and cannot be taken back.
- **A made form lives in memory only**, and is made again in the next run.

## Reference

Every asset has `is_valid()`, `guid()`, `type_name()` and `to_string()`.
`available()` says whether this game has an asset loader now, and `enabled()`
whether it was started with one. All names are in the
[definitions](checking-scripts.md#the-definitions).
