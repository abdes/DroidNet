# Cooking

- **Purpose:** What the Cooker does with the files of a project until a game can
  ship, and which design says how.
- **Status:** Partly built. Each design says what it lacks.
- **Reviewed:** 2026-12-23

[Why](#why) · [The idea](#the-idea) · [What belongs here](#what-belongs-here) ·
[The designs](#the-designs)

People make content in many programs and files: images, models, scripts, and
descriptions written by hand. A game cannot use them as they are. Cooking turns
them into content that loads fast and is known to be correct, and packs it for
the players. All of it happens in one module, the
[Cooker](../../src/Oxygen/Cooker), before the game runs.

## Why

A ship comes from a modelling program: a mesh with points in any order, images
as PNG, a mast whose texture is missing. If the game read these files itself,
each player would wait for the same work at every start, and the missing texture
would be found by a player.

So the work is done once, by the person who can still correct the ship. What
comes out needs no more thinking: the game reads it and uses it.

## The idea

**Whatever takes time or can fail, is done before the game runs.**

```mermaid
flowchart LR
  source[("Sources")] -->|import| root[("Cooked<br/>folder")]
  root -->|package| pak[("Pak")]
  root -->|while<br/>working| game(["Game"])
  pak -->|shipped| game
```

- Sources are only read, never changed.
- A cooked folder can change while a game reads it. It always shows one complete
  state.
- A pak never changes. It is made from cooked folders, or from other paks.
- What is wrong is reported where it can be corrected, with a code and a place.
  The last good result stays.

## What belongs here

This folder says **how something becomes cooked**. What it is, and what the game
does with it, is said elsewhere:

| Question                                                        | Where                                                      |
| --------------------------------------------------------------- | ---------------------------------------------------------- |
| How are the triangles of an arch prepared as a collision shape? | Here                                                       |
| What does a collision shape mean, and when does an object fall? | [Physics](../physics)                                      |
| What does a cooked material hold, and how is an asset named?    | [Content](../content)                                      |
| How is cooked content loaded, and which mounted copy wins?      | [Content](../content)                                      |
| How does a scene run, or a script?                              | [Runtime](../runtime), [scripting](../scripting/README.md) |
| How is a material drawn?                                        | [Vortex](../vortex/README.md)                              |

A design here links to these and does not repeat them, and they do the same.

## The designs

| Subject                                    | It says                                                                |
| ------------------------------------------ | ---------------------------------------------------------------------- |
| [Importing content](importing/README.md)   | How a source becomes a published result, whatever its kind             |
| [Cooked sources](cooked-sources/README.md) | How the Cooker reads what is cooked already, and publishes files       |
| [Packaging content](packaging/README.md)   | How cooked content becomes a release or a patch                        |
| [Materials](materials.md)                  | How a material is understood, completed and stored                     |
| [Textures](textures.md)                    | How an image becomes a texture                                         |
| [Geometry](geometry.md)                    | How a geometry that somebody describes is cooked                       |
| [Meshes of models](model-meshes.md)        | How the meshes of a glTF or FBX file become geometry                   |
| [Buffers](buffers.md)                      | How bytes that a program wrote become buffers                          |
| [Scenes](scenes.md)                        | How a text that describes a place becomes a scene                      |
| [Scenes of models](model-scenes.md)        | How the nodes, cameras and lights of a glTF or FBX file become a scene |
| [Scripts](scripts.md)                      | How a Lua file becomes a script                                        |
| [Scripts of a scene](scene-scripts.md)     | How nodes get their scripts, and keep them                             |
| [Physics](physics.md)                      | How physics files are cooked, and kept in step with their scenes       |
| [Input](input.md)                          | How a text about keys and actions becomes input assets                 |

The commands are explained by the tools themselves and by the guides of
[ImportTool](../../src/Oxygen/Cooker/Tools/ImportTool/README.md) and
[PakTool](../../src/Oxygen/Cooker/Tools/PakTool/README.md).
