# Composition today

- **Purpose:** What the code does now, against the [design](README.md), and what
  the work changes. It is deleted when the design is built.
- **Reviewed:** Not yet

[What is there](#what-is-there) · [What it costs](#what-it-costs) ·
[What changes](#what-changes)

## What is there

What makes things out of components exists: any class can
[take components](../../src/Oxygen/Composition/Composition.h), and
[a node](../../src/Oxygen/Scene/SceneNodeImpl.h),
[a key press](../../src/Oxygen/Platform/InputEvent.h) and
[the platform](../../src/Oxygen/Platform/Platform.h) do. The components say what
they need, and are checked.

In the way:

- [`ResourceTable`](../../src/Oxygen/Base/ResourceTable.h) keeps its items
  packed. It moves them when it grows, and moves the last one into the gap of a
  removed one. So a pointer is good only until the next change
  ([S1](resource-table.md#what-happens), [S2](resource-table.md#what-happens)).
- A handle has 12 bits for how often its place was used
  ([`ResourceHandle`](../../src/Oxygen/Base/ResourceHandle.h)). After 4,096 uses
  they start again, and an old handle finds what is there now
  ([S6](resource-table.md#what-happens)).
- The number of the scene in a handle is not compared, so
  [`Scene::GetNode`](../../src/Oxygen/Scene/Scene.cpp) accepts the handle of
  another scene ([S7](resource-table.md#what-happens)).
- One [pool](../../src/Oxygen/Composition/ComponentPool.h) holds the transforms
  of all scenes. A transform does not know its node, and the loop that should
  change components accepts only functions that do not
  ([S6](README.md#what-happens)).
- [`Composition`](../../src/Oxygen/Composition/Composition.h) and the pool lock
  while they search, and then give out a reference. The lock is over when the
  reference is used ([S3](resource-table.md#what-happens),
  [S5](resource-table.md#what-happens)). To find one pooled component takes four
  locks, so more threads find fewer in total.
- Cameras and lights keep a
  [plain pointer](../../src/Oxygen/Scene/Camera/Perspective.h) to the transform
  of their node. After another node was removed, a camera answers with the place
  of somebody else ([S1](resource-table.md#what-happens)).
- A component is made while the composition is locked. If its constructor asks
  the composition for something, it waits for ever
  ([S5](composition.md#what-happens)).
- To change a composition is for its class, which is right. But
  [a node](../../src/Oxygen/Scene/SceneNodeImpl.h) opens all of it, and cannot
  say what it always has. A node on which nothing hangs can lose its transform
  ([S8](README.md#what-happens)).
- No code reads a scene from a second thread yet. The
  [execution model](../engine/execution-model.md#work-for-this-frame) plans it.

Reused as it is: handles with a use count, components that say what they need
and hear when it is exchanged ([S13](README.md#what-happens)), shared copies and
deep clones, and the [type numbers](../../src/Oxygen/Composition/TypeSystem.h)
that replace RTTI and hold across DLLs.

Missing: a way to know who still reads, a ComponentStore for each scene, and an
answer to "who has a light?".

Three tests of the design fail on this code: a bare node loses its transform
([S8](README.md#what-happens)), the camera of
[S1](resource-table.md#what-happens) answers with a wrong place, and the
constructor of [S5](composition.md#what-happens) never returns.

## What it costs

Measured with a prototype of the design on 16 cores of x64.

| What                                                    | Today                           | The design                                          |
| ------------------------------------------------------- | ------------------------------- | --------------------------------------------------- |
| Finds in a ResourceTable, one thread                    | 90 million a second             | 500 million in one scope, 120 with a scope for each |
| The same, 16 threads                                    | 17 million a second             | 4,600 million                                       |
| The slowest single addition                             | 3.7 ms                          | 27 µs                                               |
| A loop over a ResourceTable, for each item              | 0.5 ns                          | 0.6 ns, 1.0 with many holes                         |
| One item leaves, one arrives                            | 40 ns                           | 105 ns                                              |
| To find a component in a ComponentTable, one thread     | 22 million a second             | 430 million in one scope                            |
| The same, 16 threads                                    | 2 million a second              | 3,800 million                                       |
| A node with 4 components                                | 980 bytes                       | About 600                                           |
| An input event with 3 components: made, read, destroyed | 1,000 ns                        | 260 ns                                              |
| The same event copied                                   | 860 ns                          | 85 ns                                               |
| An object that has only a name                          | 384 bytes in 5 pieces of memory | 280 in 2                                            |
| To find that name                                       | 60 to 90 ns                     | 2 ns                                                |
| An object with 2 components with memory of their own    | 528 bytes in 6 pieces           | 400 in 3                                            |
| To find one of these                                    | 130 to 200 ns                   | 5 to 10 ns                                          |
| The object itself                                       | 120 bytes                       | 208                                                 |

The design replaces these ways of today:

- The empty place that is used next is the one that is empty for the longest
  time. The design takes the lowest.
- Items are packed ([COMP_5](README.md#decisions)), one lock is shared by all
  who find, use counts begin again, and one registry of pools serves the
  process.
- A thing has a map of its components.

## What changes

Changes:

- [`ResourceTable`](resource-table.md) keeps its name and gets the new contract.
  `ComponentPool` becomes `ComponentTable`, and `ComponentPoolRegistry` becomes
  the [ComponentStore](component-store.md#the-componentstore) of the process.
- `Scene` gets a ComponentStore and hands it to its nodes. A node has the number
  of its scene in its handle, so a handle of another scene is no longer
  accepted.
- The [physics module](../../src/Oxygen/PhysicsModule/PhysicsModule.h) uses
  three tables. It asks them by handle only, and does not change.
- [Scene preparation](../../src/Oxygen/Vortex/ScenePrep/ScenePrepPipeline.cpp)
  asks for all items to know how many there are. It asks for the number instead.
- Input events, surfaces, windows, textures, buffers and lists of commands are
  compositions too. Their code stays as it is, and each object gets cheaper.

Disappears:

- `ResourceTable::Items`, which promises one piece of memory, and `Reset`, which
  lets old handles be right again. `Clear` stays.
- `Defragment`, in the table and the pool, and `Scene::DefragmentStorage`. They
  sort by moving. What they were for is in
  [An order, and its price](resource-table.md#an-order-and-its-price).
- The reserve of 10,000 transforms that each program makes at its start.

The [README of Composition](../../src/Oxygen/Composition/README.md) is
rewritten: it promises a function that does not exist, and calls components
resources that are not. File formats and scripts do not change.
