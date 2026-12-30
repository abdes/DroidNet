# Scene changes

- **Purpose:** What can change in a scene, how each change is noted, and how
  others learn of it.
- **Status:** Built.
- **Reviewed:** 2026-12-26

[Why](#why) · [What happens](#what-happens) ·
[What it replaced](#what-it-replaced) · [The idea](#the-idea) · [Terms](#terms)
· [Design](#design) · [Decisions](#decisions) · [Limits](#limits) ·
[What it does not solve](#what-it-does-not-solve) · [Proof](#proof) ·
[Impact](#impact) · [Reference](#reference)

A script turns a crane, somebody paints a crate in a tool, and the fog gets
thicker. All of these change the scene. The scene is told of each of them in one
way, and works out what follows. Others learn of it in one of two ways: they are
told, or they look whether something is different. What they do then is their
own matter, and the scene knows none of them.

## Why

In the harbour, a crane carries a crate, and on the crate sits a lamp. A script
turns the crane. Its body in the physics has to turn too. The lamp shines from
another place, although nobody touched it. The renderer has to draw three things
in another place, and leave the other 25,000 alone.

Then the evening comes, and a script makes the fog thicker. No object has
changed, and still the light that comes from the sky is another one.

When somebody is forgotten here, nothing fails. A shadow stays where it was, or
a crate keeps its old colour until something else happens to it. So whoever
writes a new way to change the scene must not have to know who depends on it.

What others do with a change is not in this design. It is in theirs.

## What happens

Whoever wants to be told of changes is a _listener_. It is not called in the
middle of a change, but at a few moments in each frame, for all that was changed
until then. Once in each frame, the scene also computes where everything is.

| #   | Situation                                                                                      | What happens                                                                                                                                                      |
| --- | ---------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| S1  | A script turns the crane                                                                       | Listeners hear of the crane. The crane, the crate and the lamp are different                                                                                      |
| S2  | It paints the crate, gives it another mesh or hides a part                                     | The look of the crate is different                                                                                                                                |
| S3  | It makes the lamp brighter                                                                     | Listeners hear of the lamp. The lamp is different                                                                                                                 |
| S4  | It makes the fog thicker                                                                       | The fog is different, and the rest of the sky is not                                                                                                              |
| S5  | It gives the lamp a range below zero                                                           | It is refused, and the script is told why. Nothing else happens                                                                                                   |
| S6  | It sets the same fog again in each frame                                                       | Nothing is different                                                                                                                                              |
| S7  | It hides the crane                                                                             | The crane, the crate and the lamp are different. Listeners hear of the lamp                                                                                       |
| S8  | It hangs the crate on another crane                                                            | Listeners hear that the crate has another parent, and not that somebody moved it                                                                                  |
| S9  | It copies a crate with its lamp, also from another scene                                       | The copy is new. Listeners hear of its lamp                                                                                                                       |
| S10 | It destroys the crate                                                                          | Listeners hear that the crate and the lamp are gone                                                                                                               |
| S11 | The crate has two scripts, and the first is removed                                            | Listeners hear that this one stopped. The other one goes on                                                                                                       |
| S12 | It moves the crane three times before the next frame                                           | Listeners hear of it once, and the places are computed once                                                                                                       |
| S13 | Somebody turns the sun in a tool, and wants to see the exact result at once                    | It is as S1. In addition, everybody can see that a person did this, and not the game                                                                              |
| S14 | Something is changed when the places are computed already                                      | It is seen in the next frame                                                                                                                                      |
| S15 | A listener changes something when it is told of a change                                       | This change is told the next time                                                                                                                                 |
| S16 | Somebody starts to listen when the scene is in use already                                     | It hears what comes from then on. What there is already, it reads from the scene                                                                                  |
| S17 | A scene is loaded in the background, and then shown                                            | Who starts to listen when it is shown also hears what was changed while it was loaded                                                                             |
| S18 | A crate or a lift is teleported                                                                | Listeners hear that it was teleported, and not that it moved. It is drawn at the new place, it pushes nobody on the way, and nothing takes the way for a movement |
| S19 | The crate is moved, and in the same frame hung on another crane, where it is to keep its place | It stays where it was moved to                                                                                                                                    |

## What it replaced

Before, some changes were told to the scene, some to listeners, some to both,
and some to nobody:

| Change                                  | Who was told                                                                                |
| --------------------------------------- | ------------------------------------------------------------------------------------------- |
| Place of a node                         | The scene, by two functions, and listeners                                                  |
| Flags                                   | The scene                                                                                   |
| Lights, cameras, nodes that are gone    | Listeners, by 15 calls in three different files                                             |
| Slots of scripts                        | Listeners, by the component itself                                                          |
| Another parent                          | Listeners, by the scene                                                                     |
| Look of a shape                         | Nobody                                                                                      |
| Sky, fog, sky light and post-processing | Nobody. The scene gave them out for everybody to write into                                 |
| That a person changed something         | The scene, when a command of a tool remembered to call `NotifyEnvironmentAuthoringChange()` |

What followed from it:

- **The renderer looked at everything in each frame**, because it could not
  know. For the sky, it collected all values and computed a hash of them.
- **A parent counted as moved when a child came or went.** The places of all
  below it were computed again, for nothing.

### What was there before

These parts of the design are older than the rest:

- **Another parent has an event of its own**, `OnParentChanged` (S8).
- **A slot has an id** that stays the same, and its events have this id (S11).
- **A node keeps its place at another parent**, also when one of them was
  [moved in the same frame](../../src/Oxygen/Scene/Scene_reparent.cpp) (S19).
- **The update looks only at the nodes that were changed**, and
  [at those below them](../../src/Oxygen/Scene/Scene_update.cpp).

## The idea

**Whoever changes a scene does it through the scene, and the scene notes it in
one way. Others are told what was done, or look at what is different.**

```mermaid
flowchart LR
  who["Scripts, physics,<br/>tools, application"] --> edit["Edit<br/>through the scene"]
  edit --> note["Scene:<br/>NoteChange"]
  note --> waits[("What waits<br/>for the update")]
  note --> events[("Events")]
  waits --> update["Scene:<br/>Update"]
  update --> revisions[("Revisions")]
  update --> events
  events --> sync["Scene:<br/>SyncObservers"]
  sync --> listeners["Listeners"]
  revisions --> readers["Who compares"]
```

There are two ways to learn of a change, because there are two questions:

| Answer       | Question                             | Also what follows, as for the nodes below? | For whom                                     |
| ------------ | ------------------------------------ | ------------------------------------------ | -------------------------------------------- |
| **Event**    | What was done?                       | No                                         | Who has to act at once                       |
| **Revision** | Is this another one than I saw last? | Yes                                        | Who has made something from it, and keeps it |

## Terms

- **Node**: an object of the scene. It has a place, flags, and things on it: a
  shape, a light, a camera, a local fog volume, scripts.
- **Shape**: what is drawn of a node, its `RenderableComponent`.
- **Edit**: something that a script, a tool, physics or the application does to
  a scene. It succeeds or it is refused.
- **Change**: what the scene notes of an edit that succeeded.
- **Event**: the call to a listener that says what was done.
- **Place**: where a node is in the world, how it is turned, and here also its
  scale. What is edited is its place relative to its parent.
- **Look**: the geometry, materials, hidden parts, shadows and LOD policy of a
  shape.
- **Environment system**: one part of the environment of a scene, such as the
  atmosphere, the fog, the sky light or the post-processing.
- **Slot**: a place on a node for one script, with its values.
- **Update**: `Scene::Update()`. The engine loop runs it
  [once in a frame](../engine/frame.md#places-are-computed-once).
- **Listener**: an `ISceneObserver` that is registered with the scene.
- **Revision**: a number on a thing, which is another one when the thing is
  different from before.
- **To start anew**: to be at a place without having moved there, as after a
  teleport. The last place then does not count.
- **Authored revision**: a number of the scene, which is another one when a
  person has changed something, and not the game.

## Design

### The parts

| Part                                      | Decides                                                     | Does not                                                                         |
| ----------------------------------------- | ----------------------------------------------------------- | -------------------------------------------------------------------------------- |
| The interfaces of `SceneNode` and `Scene` | What can be edited, and with which call                     | Write into a component themselves, or know listeners, revisions, or what follows |
| The component                             | Whether a value is valid, and whether it makes a difference | Know the scene                                                                   |
| `Scene::NoteChange`                       | What has to wait for the update, and which event there is   | Compute anything                                                                 |
| `Scene::Update`                           | What follows, and the revisions                             | Call listeners                                                                   |
| `Scene::SyncObservers`                    | Who hears what, and how often                               | Change the scene                                                                 |

All of them are in the module Scene.

### What can change

A scene has nodes with things on them, and an environment. An edit is noted when
somebody has made something from what was there before, and would go on with it.
For each edit, the table has one case from a game:

| What            | Edit                                                                              | Change                                                              | In a game                                                           | Who made what from it                                                                              |
| --------------- | --------------------------------------------------------------------------------- | ------------------------------------------------------------------- | ------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------- |
| A node          | Create or copy it, alone or with all below it                                     | `CreatedChange`                                                     | The player walks on, and the next street comes in                   | The renderer: the draws of all shapes. Those of the street are missing                             |
|                 | Destroy it, alone or with all below it                                            | `DestroyedChange`                                                   | A wall is blown up                                                  | Physics: the body of the wall. The player would run into nothing                                   |
|                 | Give it another parent, or none                                                   | `ParentChange`                                                      | The player picks up a sword that lies on the ground                 | Physics: a body that lies there. From now on it goes with the hand                                 |
| Its place       | Set the position, rotation or scale, move, turn, scale, look at                   | `PlaceChange`                                                       | A door swings open                                                  | The renderer: the shadow of the closed door. Physics: its body, which pushes who stands in the way |
|                 | Teleport it                                                                       | `TeleportChange`                                                    | The player falls into the abyss, and is back at the last checkpoint | The renderer: where all was in the last picture. It would draw a streak across the level           |
| Its flags       | Set a flag, or let it follow the parent                                           | `FlagsChange`                                                       | The player enters a house, and its roof is hidden                   | The renderer: the list of what is drawn, with the roof in it                                       |
| Its shape       | Set the geometry, detach it, set or clear an override                             | `LookChange`                                                        | A car hits a wall, and gets a dented door                           | The renderer: the draws of the door, with the old mesh                                             |
| Its light       | Attach, replace, edit, detach                                                     | `LightChange`                                                       | The sun goes down                                                   | The renderer: the light that comes from the sky, computed with the sun at noon                     |
| Its scripts     | A slot gets its code ready, gets other code, or stops, also because it is removed | `kStarted`, `kChanged`, `kStopped`                                  | A designer changes how a guard behaves, while the game runs         | Scripting: a guard that runs the old code                                                          |
| The environment | Set, edit or remove a system                                                      | `EnvironmentChange`                                                 | A storm comes up, and the fog gets thicker                          | The renderer: the light that comes from the sky, computed for clear air                            |
|                 | Set another environment, or none                                                  | `EnvironmentChange`, for each system that is new, different or gone | The player steps through a portal, from a desert into an ice world  | The renderer: all that it has computed from the sky of the desert                                  |

To empty a scene is no edit. A game that goes on to the next level takes another
scene, so nobody has to follow how the old one becomes empty.

**Some edits note nothing**, because nobody makes something from it that has to
last. It is read when it is needed:

| Edit                                             | In a game                                                                | Why nobody has to be told                                                                                |
| ------------------------------------------------ | ------------------------------------------------------------------------ | -------------------------------------------------------------------------------------------------------- |
| The name of a node                               | A script looks for the node `Exit`                                       | It is looked for once, and then kept as a node. Another name does not make it another node               |
| The lens of a camera, and which camera is active | The player looks through a rifle scope, or a cut scene shows the villain | A picture is made from the camera anew in each frame. That it is another camera, the view sees by itself |
| A local fog volume                               | A smoke grenade goes off, and the cloud grows                            | It is another one in each frame, and looks different for each camera. There is nothing to keep           |
| The values of a slot                             | The player takes a potion, and is faster for ten seconds                 | The script reads its speed each time it takes a step                                                     |

When somebody begins to keep something that is made from one of them, it gets a
change here.

**A camera can jump too.** When the player is back at the checkpoint, so is the
camera, and the last pictures do not fit any more. A view that mixes them into
the new one would show the abyss for a moment. The camera is still the same, and
from two places nobody can tell a jump from a fast movement. So a camera, like a
shape, has a revision that says when it [starts anew](#update).

**The values of a slot are read, and not copied.** With a copy, the potion would
only work after a new start of the script, which forgets all it knew. So
`self.params` reads the slot. When the slot is gone, `on_destroy` still reads
the last values.

**To teleport a node** says that it is at another place without having moved
there. Who calls it depends on who moves the node:

| The node                                   | Who calls it                      |
| ------------------------------------------ | --------------------------------- |
| Has no body, or one that the game moves    | The game                          |
| Is moved by the simulation, or a character | Physics, when the game asks it to |

Listeners hear `OnTeleported`, and not that the node moved, because the two are
not the same. Take a listener that brings a lift to its new place step by step,
and pushes what is in the way. If it were told in the same way of a teleport,
the lift would sweep through the whole harbour in one frame.

### Only through the scene

**All edits go through an interface of `SceneNode` or `Scene`, and C++ refuses
any other way.** Nobody has to remember to tell the scene.

An interface is a small handle: a pointer to its node, and functions.
`SceneNode` has [several](../../src/Oxygen/Scene/SceneNode.h), and the
environment has the same kind, with a pointer to the scene:

```cpp
crane.GetTransform().SetLocalPosition({ 4.0F, 0.0F, 0.0F });
door.GetRenderable().SetVisibilityOverride(handle, false);
scene.GetFog().SetExtinctionSigmaTPerMeter(0.02F);
```

#### Who may write

What is on a node, or in the environment, is a component. Whoever has the
component can read it. To change it takes a key, and only one place makes keys:

```mermaid
flowchart LR
  who["Script, tool,<br/>physics"] --> interface["Interface:<br/>SetLocalPosition"]
  interface --> write["Its base class:<br/>Write"]
  write -->|with a key| component["Component"]
  write --> note["Scene:<br/>NoteChange"]
  reader["Who has the<br/>component"] -->|reads| component
```

1. **A component function that changes something asks for a `WriteKey`.** What
   it returns says which change it causes, or that it is `NotNoted`:

   ```cpp
   class TransformComponent {
     auto SetLocalPosition(WriteKey key, const Vec3& position)
       -> WriteResult<PlaceChange>;
     auto Teleport(WriteKey key, const Vec3& position, const Quat& rotation)
       -> WriteResult<TeleportChange>;
   };
   ```

2. **Only the base class of the interfaces makes a key**, in `Write`. This calls
   the function of the component, and notes the change when there was one.
3. **A function of an interface has no other way than `Write`.** It names the
   function of the component, and is done:

   ```cpp
   auto SceneNode::Transform::SetLocalPosition(const Vec3& position) -> bool
   {
     return Write(
       BasicValidator(), &TransformComponent::SetLocalPosition, position);
   }
   ```

The function says it, and not the component, because one component can change in
several ways. To teleport is another thing than to move. A slot starts, changes
or stops, and the function that sets its code returns which, with the id of the
slot. A component also names one change for when it comes to a node or goes from
it.

`Scene` makes keys too, for what it does itself: to create, copy and destroy
nodes, to give them another parent, and to compute their places.

**The key is empty.** It cannot be copied, moved or kept, and costs nothing when
the game runs. Nothing of the component is copied either.

#### What does not compile

- To change a component without its interface, also for somebody who has kept a
  pointer to it.
- To add, remove or replace a component without its interface, or to assign to
  it or to a whole node. This would change everything at once.
- A function of an interface that changes a component and forgets to note it.
- A component that names no change, or a function in `Write` that does not say
  what came of it. Who makes a new one has to decide.

#### What the component decides

The component knows its own data. The overrides of a shape are a list, with what
is drawn worked out beside it, and only the component can keep the two in step.
So its functions do the work, and say what came of it:

| Answer     | Means                                                   | `Write` then                       |
| ---------- | ------------------------------------------------------- | ---------------------------------- |
| `kRefused` | The value is not valid (S5). The component is as before | Notes nothing, and returns `false` |
| `kSame`    | It had this value already (S6)                          | Notes nothing, and returns `true`  |
| `kChanged` | It is different                                         | Notes the change, returns `true`   |

- **A valid place is always `kChanged`**, also when it is the same again,
  because for physics it is an order.
- **A refused value has a reason.** Who wants it gives an error to fill, and
  gets the field and what is wrong with it. A number that is not finite is
  refused.
- **Values that are only valid together are set in one call**, such as the two
  angles of a spot light. So nobody has to go through a state that is not valid.

#### Lights and the environment

- **A light, and a system of the environment, is made by its interface**, and is
  then set like everything else. Nobody brings one along, so nobody needs a way
  to fill one before.
- **A scene has an environment** when it has at least one system, and none
  otherwise.
- **Another environment** is one system after the other. Nobody sees the state
  in between, because the renderer compares after the update. When one value is
  refused, the others count, and who set it is told.

#### What is not noted

These components note nothing, for the reasons [above](#what-can-change). They
say so, by the change `NotNoted`:

- cameras,
- local fog volumes,
- the name of a node. Its component is not one of the scene, and other parts of
  the engine use it too, so it asks for no key. Nobody can write into it,
  because a node gives out its inside only to read,
- what a node remembers of the scene that it is an instance of.

**They are edited through their interface all the same.** So there is one way to
edit, and nobody has to know which component is noted. On the day on which
somebody has to be told of a camera, it names another change, and all that edit
cameras stay as they are. The interface costs one look whether the node is still
there. A game edits a few cameras and fog volumes in a frame, and not thousands.

#### What C++ does not refuse

A `const_cast`, a component function that changes something and asks for no key
or names the wrong change, and one that answers `kSame` when it is not.
[A test](#proof) goes through all edits of the table.

### NoteChange

**Promise.** After it, nothing about this change can get lost: the update knows
of it, and the listeners will hear of it. It computes nothing and calls nobody.

| Change               | Waits for the update                 | Event for the listeners                                     |
| -------------------- | ------------------------------------ | ----------------------------------------------------------- |
| `CreatedChange`      | Yes                                  | `OnLightChanged`, when it has a light                       |
| `DestroyedChange`    | Only that a shape or a light is gone | `OnNodeDestroyed`, and `OnLightChanged` when it had a light |
| `ParentChange`       | Yes                                  | `OnParentChanged`                                           |
| `PlaceChange`        | Yes                                  | `OnTransformChanged`                                        |
| `TeleportChange`     | Yes                                  | `OnTeleported`                                              |
| `FlagsChange`        | Yes                                  | None yet. Only the update knows what comes of it            |
| `LookChange`         | Yes                                  | None                                                        |
| `LightChange`        | Yes                                  | `OnLightChanged`                                            |
| `kStarted` of a slot | No                                   | `OnScriptSlotActivated`                                     |
| `kChanged` of a slot | No                                   | `OnScriptSlotChanged`                                       |
| `kStopped` of a slot | No                                   | `OnScriptSlotDeactivated`                                   |
| `EnvironmentChange`  | Yes                                  | None                                                        |

- **There is an event where somebody has to act at once.** For a look and for
  the environment there is nobody, so they have only a revision.
- **A node that is created or destroyed with slots** also notes that these
  started or stopped.
- **A slot has an id**, which stays the same as long as the slot exists. Its
  events have this id, and not the position (S11).

### Update

**Promise.** After it, all flags and places are those of this frame. Whatever is
different from the last update has another revision, and all else has the one it
had.

It goes over what waits, nodes near a root first:

1. **Flags.** When a flag of a node comes out differently, its children are
   looked at too.
2. **Places.** A node that was moved, and all below that follow it, get their
   places.
3. **Revisions:**

| Revision of                               | Takes the next number when it is new, or when                                                                             |
| ----------------------------------------- | ------------------------------------------------------------------------------------------------------------------------- |
| The look of a shape                       | `LookChange` was noted, or it came out differently whether it is visible, static, casts or receives shadows               |
| The effects over the materials of a shape | `EffectChange` was noted. They have a number of their own, since they can change in each frame and nothing else with them |
| The place of a shape                      | Its place in the world came out differently, also because a node above it was moved                                       |
| Where a shape or a camera starts anew     | It was teleported, or a node above it that it follows (S18)                                                               |
| A light                                   | `LightChange` was noted, or its place, whether it is visible, or casts shadows came out differently                       |
| An environment system                     | `EnvironmentChange` was noted for it. The scene keeps this number, also when the system is gone                           |

- **It counts what came out, and not what was tried.** A place is compared with
  the one of the last update, bit by bit. A crate that is set to the place where
  it stands keeps its revision. One that keeps its place when it gets another
  parent is computed from other numbers. When the last bits come out
  differently, it counts as different.
- **Only the update writes places in the world.** If somebody else did it
  before, the update would find the new place there already, and nothing
  different. Who cannot wait computes one for themselves, and it is not kept.
- **To keep its place at another parent** (S19), a node needs a new place
  relative to it. The scene works this out at once, from the relative places of
  the node and of all above it, old and new, as they are at this moment. It does
  not use the places in the world, which are those of the last update. A node
  that ignores its parent keeps what it has. Where a parent has the scale zero,
  the scene leaves out the division.
- **A camera has no start revision** until it starts anew for the first time.
  The scene notes nothing of a camera that comes, and whoever keeps pictures of
  a camera knows which one it is.
- **There is one more revision for all looks, for all effects, for all places,
  for all that start anew, and for all lights of each kind** in the scene. It
  takes the next number when one of them did, or when one is gone. Whoever keeps
  something for the whole scene looks at this one first. When it is the same,
  there is nothing to compare.
- **When a shape or light was detached** before the update, there is nothing to
  count on, only the revision for all. One that is attached in its place is new.
- **What only the update finds** also has its event: `OnLightChanged` for a
  light whose flags came out differently (S7), and `OnParentChanged` for a node
  that begins or ceases to ignore its parent.
- **Each scene has its own counters.** One thread at a time changes a scene, the
  main thread or the loader that fills it, so there is no lock. A copy counts as
  created, and gets numbers of the scene in which it is now (S9).

### Places in the world

A place in the world has three parts, which are computed together from those of
the parent:

| Part     | How                                                                           | For                               |
| -------- | ----------------------------------------------------------------------------- | --------------------------------- |
| Matrix   | That of the parent, times that of the node                                    | Drawing, and the position         |
| Rotation | The two rotations multiplied. Behind a mirror, the second turns the other way | Cameras, lights, physics, scripts |
| Scale    | The two scales multiplied                                                     | Fog, tools, scripts               |

**Rotation and scale are never taken out of the matrix.** That takes time at
each read, and it gives no answer for something flat or very small, such as a
model in millimetres.

**One node cannot be said this way.** Below a parent that is wider than high, a
crate that is turned becomes askew. The matrix is right, and the picture too.
Rotation and scale are then what was given to the nodes. Who needs an exact
direction takes it from the matrix.

**To read computes nothing**, for whoever reads after the update. Who needs the
place before it asks a node for `ComputeWorldPlace`. This goes up through all
parents, with the same mathematics, and gives the place with all edits so far.
Physics does this for a body that starts at its node, and the scene when a node
gets another parent.

### SyncObservers

**Promise.** Each listener hears once of each node and kind of event, however
often it happened since the last time. Of slots and nodes that are gone, it
hears everything, in the order in which it happened.

- An event says which node or slot, and what was done. How things are now, the
  listener reads from the scene. When the node is gone, `OnLightChanged` means
  that its light is gone too.
- First come slots and nodes that are gone. Then come new parents, places with
  teleports, and lights, each in the order in which they were changed first.
- A node that was teleported since the last time has `OnTeleported` and no
  `OnTransformChanged`, also when it was moved before or after it. What was
  moved before the teleport does not count any more, and what was moved after it
  belongs to the new start.
- What a listener changes is noted like everything else, and handed out the next
  time (S15). A listener can also start or stop to listen while it is called.
  Who starts hears from the next time on, and who stops is not called any more.
- **Who starts to listen hears what is noted from then on** (S16). While nobody
  listens, events are not kept.
- **A scene that is loaded keeps them** (S17), from `CollectMutationsStart()`,
  which the loader calls before it fills the scene. When the scene is shown, the
  loader calls `CollectMutationsEnd()`. All that begin to listen before the
  events are handed out for the first time after it hear everything from the
  start.

### Who did it

The game changes a scene in each frame. A person who edits it wants to see the
exact result at once, also when this costs a long frame. So some readers have to
know the difference. The light of the sky is one: for a person it is computed at
once, and for the game over several frames.

**Who opens a scene for a person says so, once:**

```cpp
const auto authoring = scene.BeginAuthoring();
```

As long as this object lives, all changes are noted as those of a person. When
there was one, the next update also gives the scene another authored revision.
When all edits were refused or made no difference, it does not. Such objects can
be made inside of each other, and the last one that goes ends it.

A tool does this around all commands that it runs, also around those that had to
wait for a file. A command does not know of it.

### When

```mermaid
sequenceDiagram
  participant A as Script
  participant S as Scene
  participant P as Listener:<br/>physics
  participant R as Who compares:<br/>sun, renderer
  Note over A,P: Gameplay
  A->>S: turn the crane
  Note over S: SyncObservers
  S->>P: OnTransformChanged
  Note over A,P: Scene mutation
  A->>S: hide the crane
  A->>S: thicker fog
  P->>S: places of<br/>the bodies
  Note over S: SyncObservers
  Note over S: TransformPropagation:<br/>Update, SyncObservers
  Note over S,R: From here on,<br/>only read
  R->>S: which revisions?
```

Events are handed out three times in a frame:

| When                                               | What for                                      |
| -------------------------------------------------- | --------------------------------------------- |
| At the end of `kGameplay`                          | What scripts and the application have changed |
| At the end of `kSceneMutation`                     | The same, and the places that physics wrote   |
| In `kTransformPropagation`, right after the update | What the update found, and what is left       |

The modules of a phase
[run at the same time](../engine/execution-model.md#the-turn-of-a-module). What
one of them changes after the events of its phase were handed out goes out the
next time. The third time has everything, because `kTransformPropagation` begins
only when all modules have finished the phase before. So a listener that needs
all changes of a frame does its work in a later phase, or in the next frame, and
not in the phase in which they are made.

What is changed after the third time waits, with its event, for the next frame
(S14). Who needs the listeners to know at once, as a command of a tool, can call
`SyncObservers` itself.

### What each listener gets

These are all that listen. None of them lost anything:

| Listener                                                                                    | Today                                                           | From now on                                                                           |
| ------------------------------------------------------------------------------------------- | --------------------------------------------------------------- | ------------------------------------------------------------------------------------- |
| [Physics](../../src/Oxygen/PhysicsModule/PhysicsModule.cpp)                                 | Moves, new parents, and nodes that are gone                     | The same, and teleports, which push nothing. It takes them right before its next step |
| [The sun](../../src/Oxygen/Scene/Light/DirectionalLightResolver.cpp)                        | Lights, each move of any node, new parents, nodes that are gone | It does not listen any more, [it compares](#the-sun-compares)                         |
| [Scripts](../../src/Oxygen/Scripting/Module/ScriptingModule.cpp)                            | Slots by id. It is called for all else too, and does nothing    | The same, in the same order, and nothing else                                         |
| [The sun of the examples](../../Examples/DemoShell/Services/EnvironmentSettingsService.cpp) | Lights, nodes that are gone                                     | The same                                                                              |

### The sun compares

The scene keeps which directional lights shine, which of them are the sun and
the moon, and in which direction. It is made from the lights and kept, so
whether it is still right is a question for a revision, and not for an event:

- **Who asks for the sun** makes it compare the revision for all directional
  lights with the one of the last time. Only when it is another one, the lights
  are looked at again. 5,000 crates that move cost nothing here, and a lamp on a
  crane neither.
- **A parent that was moved, exchanged, hidden or ignored** needs nothing of its
  own. The update finds that the light came out differently, and that is all.
- **It is right after the update**, like all places in the world. Before it, one
  gets the sun of the
  [last picture](../engine/frame.md#places-are-computed-once).
- **It keeps handles, and no references.** A light that was destroyed since is
  then not found, instead of being read where it was.

Two places ask before the update, and need something else than the last picture:

| Who                                      | What it needs                                    | From now on                                                                                                                                       |
| ---------------------------------------- | ------------------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------- |
| Loading a scene, or an instance into one | Whether two lights claim to be the same sun      | The second light is refused when it is attached, with the name of the first. The loader reports this as an issue, also in a scene that is running |
| The preview sun of the examples          | Which node is the sun, after it has changed this | Asks which light has this role. This is a value of the light, and right at any time                                                               |

### Walk through

**It works.** The script turns the crane, on which the crate hangs with its
lamp, and makes the fog thicker. The [picture above](#when) shows when each step
happens:

1. The crane is turned, and `PlaceChange` is noted. The crane waits for the
   update, and there is an event for it.
2. The fog gets another value. It is different, and `EnvironmentChange` is noted
   for the fog.
3. At the end of the phase, the listeners hear of the crane. They hear nothing
   of the crate, since nobody edited it.
4. The update computes the places of the crane, the crate and the lamp. All came
   out differently: two shapes and one light get another revision, and so does
   the fog.
5. The renderer compares, and finds these four. The sun compares one number, and
   finds that no directional light is different.

**It fails.** The script gives the lamp a range below zero:

1. The light refuses the value, and stays as it was.
2. The script gets the name of the field, and what is wrong with it.
3. Nothing was noted. No listener is called, and no revision is another one.

```mermaid
sequenceDiagram
  participant A as Script
  participant I as Interface<br/>of the light
  participant L as Light
  participant S as Scene
  A->>I: range below zero
  I->>L: set it, with a key
  L-->>I: refused
  Note over S: hears nothing
  I-->>A: refused:<br/>field and reason
```

## Decisions

| #   | Decision                                                                                   | Why                                                                                                                                     | Rejected                                                                                                                                                                                                                                                                                                            |
| --- | ------------------------------------------------------------------------------------------ | --------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | The whole scene is noted in one way: nodes, scripts and environment                        | A sun on a node changes the sky, and fog changes the light on a crate. Who depends on a scene does not care where in it a thing is kept | Only nodes: for the environment, everybody goes on looking at everything in each frame                                                                                                                                                                                                                              |
| D2  | One way in, `NoteChange`, that is told what was changed                                    | Who writes an edit has one thing to do. What follows is in one place                                                                    | The update and the listeners are told separately, as today: some edits forget one of them, and each decides again what follows                                                                                                                                                                                      |
| D3  | Events say what was done, and revisions what is different                                  | Who acts at once needs few and exact calls. Who keeps something needs all that is different, also below                                 | Events for all nodes below: a crane with 1,000 parts makes 1,000 calls. Or no events: physics would go over all nodes twice in a frame                                                                                                                                                                              |
| D4  | The update counts, and it counts what came out                                             | Only there it is known what is inherited                                                                                                | To count with each edit: the nodes below are not known yet                                                                                                                                                                                                                                                          |
| D5  | One revision for each environment system                                                   | Another exposure does not change the sky                                                                                                | One for the environment: each change of the exposure would compute the light of the sky again                                                                                                                                                                                                                       |
| D6  | The environment is edited through interfaces, like what is on a node                       | There is one way to edit for everybody, and one value of the fog is set without touching the others                                     | To write into it and call `NoteChange` after it: this is what tools do today, and have to remember in each command. Or to edit a copy of the whole system: it is copied, checked and compared for one value                                                                                                         |
| D7  | Who opens the scene for a person says so, once                                             | A new command cannot forget it                                                                                                          | Each command says it, as today. Or each edit has a parameter for it: scripts and physics would have to give it too                                                                                                                                                                                                  |
| D8  | Another parent has an event of its own                                                     | It is another thing than a move: physics refuses that somebody moves a crate, and accepts a new parent                                  | The event of a move: physics would refuse the new parent                                                                                                                                                                                                                                                            |
| D9  | Slots are named by their id                                                                | A position means another slot when one before it is removed                                                                             | The position. Or an event for each slot that moved up: a script would stop and start again for nothing                                                                                                                                                                                                              |
| D10 | Cameras have no event                                                                      | Nobody listens to it, and all read the camera when they need it                                                                         | To keep the event that exists, for somebody who may come                                                                                                                                                                                                                                                            |
| D11 | A place is compared bit by bit                                                             | What moves slowly is never missed. When a place is only computed from other numbers, it counts as different for nothing                 | A small difference counts as none: a crane that turns very slowly would stand still for the renderer                                                                                                                                                                                                                |
| D12 | A teleport is noted as such                                                                | From two places, nobody can tell a teleport from a fast movement. This holds for what is drawn and for the camera that looks at it      | To guess it from the distance                                                                                                                                                                                                                                                                                       |
| D13 | The sun compares, and does not listen                                                      | The update knows already whether a light came out differently. When nobody touches a directional light, this costs one comparison       | To listen to each move of any node, as today: 5,000 calls when 5,000 crates move, to look again at a sun that nobody touched. Or an event of the update for each light that came out differently: a call for each lamp on a crane, for somebody who only wants to know whether to look again                        |
| D14 | A parent notes nothing when a child comes or goes                                          | Nothing about it is different                                                                                                           | To mark it as moved, as today: all below it are computed again                                                                                                                                                                                                                                                      |
| D15 | A teleport has an event of its own                                                         | Physics moves a body along the way and pushes what is there. At a teleport there is no way                                              | The event of a move, since both are a new place: a lift would sweep through all that is in between. Or a question to the scene, whether it was a teleport: a listener that forgets to ask does the wrong thing                                                                                                      |
| D16 | A script reads its values from the slot                                                    | One place has the value, so nobody has to be told of a new one                                                                          | An event for each value, by which the scripting module corrects its copy: one more change, for something that can simply be read                                                                                                                                                                                    |
| D17 | What changes a component asks for a key, which only the base class of the interfaces makes | To forget the scene does not compile, also not in the code of the scene module. The component keeps its own logic                       | To give out components only to read: a function of an interface can still forget to note. That the base class writes single values: the overrides of a shape are a list, with more beside it that has to follow. To copy values out and back in: who kept one for a while overwrites what others have changed since |
| D18 | Also what is not noted is edited through an interface                                      | There is one way for everything. When a component has to be noted later, nobody who edits it has to change                              | To write into cameras and fog volumes directly, since nobody has to be told: two ways to learn, and all that use the second one have to change on the day on which somebody has to know                                                                                                                             |
| D19 | Rotation and scale in the world are kept beside the matrix                                 | To read them is free, all who read get the same, and they are right for what is flat, mirrored or very small                            | To take the matrix apart when somebody asks: slow, and without an answer for a small scale. To keep them alone and make the matrix from them: a node that is askew could not be drawn. To compute at each change: a crane that is moved ten times in a frame would move its hook ten times                          |

## Limits

It is made for scenes with 100,000 shapes, of which up to 10,000 move in a
frame. On a Ryzen 9 9950X, in a release build, the update then takes 2.0 ms.
With 1,000 that move it takes 0.2 ms, and with none less than 0.1 µs.

- **The work of the update grows with what waits** and what is below it, and not
  with the scene. When nothing waits, it does nothing.
- **It takes no memory from the heap** once it had its largest frame.
- **A revision has 64 bits**, so it never starts again. For three on each of
  100,000 shapes, this is 2.4 MB.
- **A node cannot always keep its place exactly** at another parent. When that
  parent is scaled differently along its axes and the node is turned against it,
  no position, rotation and scale give the same form. Its position is right, and
  its form is a bit different.
- **An event does not say how it was before.** Who needs this keeps it.

## What it does not solve

**A crate cannot be drawn at another place than where it is.** Physics needs
this, so that a falling crate moves evenly. For it, the scene has to compute two
places for a node and all below it, and everybody who reads a place has to say
which one. No design of the scene has this yet. It comes with
[#179](https://github.com/abdes/DroidNet/issues/179), and has to say then which
of the two the revision of a place follows.

## Proof

| #   | Shows                    | Given, when, then                                                                                                                                                                                                                                                                                                               | How                                   |
| --- | ------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------- |
| P1  | S1 to S4, S7 to S11, S18 | Given a node with a shape, a light, two slots and a child that has the same, and an environment with all systems, when any one of the edits in [the table](#what-can-change) is made, then exactly the events and revisions of the tables come. The revision for all is another one exactly when one of its kind is, or is gone | Unit test, one case for each edit     |
| P2  | S5, S6, S13              | Given an edit that is refused, or one that makes no difference, then there is no event, and no revision is another one, also not the authored one. A place that is set again has its event, and keeps its revision                                                                                                              | Unit test                             |
| P3  | S1, S7                   | Given a crane with a crate and a lamp, when the crane is turned or hidden, then the crate and the lamp have another revision, and other nodes have not                                                                                                                                                                          | Unit test                             |
| P4  | S8                       | Given a sun, when it gets a turned parent, then its direction is right in the same frame. A crate that is set to the place where it stands has the revision it had. One that is teleported to where it stands starts anew                                                                                                       | Unit test                             |
| P5  | S8, D14                  | Given a crane with 1,000 parts, when a crate is hung on it or taken off, then no part has another revision                                                                                                                                                                                                                      | Unit test                             |
| P6  | S19                      | Given a crate and a new parent, turned, and scaled the same along all axes, when one or both are moved and the crate then gets this parent and keeps its place, then after the update it is where it was moved to, up to rounding. The same when it gets no parent, twice in a frame, and when it ignores its parent            | Unit test                             |
| P7  | S9                       | Given two scenes, when a node is copied from one into the other, then its revisions are of the second one                                                                                                                                                                                                                       | Unit test                             |
| P8  | S10, S12                 | Given a node that is edited many times and then destroyed, then each listener hears once of each kind of event, and of the end                                                                                                                                                                                                  | Unit test                             |
| P9  | S11                      | Given a node with three running scripts, when the first is removed, then the other two go on, and do not start again                                                                                                                                                                                                            | Test with the scripting module        |
| P10 | S13                      | Given a sun that the game turns, and one that a command of a tool turns, then only the second gives the scene another authored revision, and the light of the sky is computed in the same frame                                                                                                                                 | Unit test, and one with the sky       |
| P11 | S14 to S17               | Given a change after the update, one by a listener, a listener that comes late, and a scene that was changed while it was loaded, then each is told when the design says                                                                                                                                                        | Unit test                             |
| P12 | All                      | Given a scene, when thousands of random edits are made, then after each update all places and flags are as if the scene had been made anew, and exactly what differs has another revision                                                                                                                                       | Unit test, 16 seeds                   |
| P13 | D17                      | Given any component of the scene on a node or in the environment, then each function that changes it names a change or `NotNoted`, and without a key it cannot be set, added, removed, replaced or assigned, and nobody outside can make, copy or move a key                                                                    | `static_assert` with concepts         |
| P14 | [When](#when)            | Given a module that waits in `kGameplay` and then moves a crane, then listeners hear of it in `kSceneMutation`, and the crane is at its new place in this frame                                                                                                                                                                 | Test with the module manager          |
| P15 | D13                      | Given a sun, when 5,000 crates and a lamp move, then the lights are not looked at again. When the sun, or a node above it, is turned, hidden, ignored, exchanged or destroyed, then the sun is right after the update, and nothing that is gone is read                                                                         | Unit test, by counting                |
| P16 | [Limits](#limits)        | Given 100,000 shapes, when 0, 1,000 and 10,000 of them move in each frame, then no memory is taken from the heap after the first frames. The time of the update is written down. There is no earlier number to hold it against, so this one is the first                                                                        | Benchmark                             |
| P17 | No listener loses        | Given the tests of all that [listen today](#what-each-listener-gets), when they run with this design, then they pass. Those of the sun ask after an update, and those of the camera event go                                                                                                                                    | The tests that exist                  |
| P18 | S18, D15                 | Given a lift that the game moves, with a crate standing halfway to its new place, when the lift is teleported there, also when it is moved in the same frame, then it is there after the next step, has no speed, and the crate has not moved. When it is moved there without a teleport, then it pushes the crate              | Test with the physics module          |
| P19 | D16                      | Given a script that runs, when another script gives its slot another speed, then it reads the new one the next time, and has not started again                                                                                                                                                                                  | Test with the scripting module        |
| P20 | S18, D12                 | Given a camera on a node, when the node, or one above it that it follows, is teleported, then the camera starts anew. When it is moved, or another value of the camera is set, then it does not                                                                                                                                 | Unit test                             |
| P21 | S5, S6, D17              | Given each function of each interface, when it sets another value, the same one, and one that is not valid, then the change is noted, not noted, and refused. The same place again is noted                                                                                                                                     | Unit test, one case for each function |

## Impact

In the scene:

- **Gone:** `Scene::Clear`, since a game takes another scene instead. Also
  `NoteMoved` of `Scene` and `SceneNode`, the 15 calls that tell listeners
  directly, the way by which the scripting component tells them itself,
  `NotifyEnvironmentAuthoringChange()`, `ClearEnvironment()`, `OnCameraChanged`,
  and `Renderable::OnWorldTransformUpdated`, with which anybody could give a
  shape another place than its node has.
- **Only to read, or only for the scene itself:** `GetEnvironment`,
  `GetNodeComponents`, `GetNodes`, `GetNodeImpl`, `GetNodeImplRef`,
  `TryGetNodeImpl` and `Traverse` of `Scene`, and `GetImpl` of `SceneNode`. All
  of them give out something to write into today.
- **New:** an interface for each system of the environment, each kind of light
  and camera, and local fog volumes. The one of an instance gets functions to
  edit it, and `Transform` gets `Teleport`.
- **Cameras and local fog volumes** ask for a key too. So `GetCameraAs` gives
  out a camera only to read, as `GetLightAs` does a light, and `AttachCamera`
  and `ReplaceCamera` with a finished camera go. `VisitCamera` hands over the
  camera of a node, of whatever kind, for what both kinds have.
- **Lights and environment systems** ask for a key like places and shapes. So
  `EditLight`, `AttachLight` and `ReplaceLight` with a finished light, and
  `SetEnvironment` with a finished environment go.
- **`EditError`** takes the place of `LightValidationError`.
- **`SceneMutationMask`** loses the bit for cameras, and gets one for teleports.
- **`DirectionalLightResolver`** is no listener any more. It keeps handles and
  the last revision.

Around it:

| Who                                                    | What changes                                                                                                                                                                                                                                           |
| ------------------------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| Tools                                                  | Say once that a person edits. Their commands do not call for the sky any more, and write the environment, cameras and fog volumes through their interfaces. Two of them compute places in the world themselves, which only the update does from now on |
| [Physics](../../src/Oxygen/PhysicsModule)              | Listens to teleports, and puts the body at its new place without a way                                                                                                                                                                                 |
| [Scripts](../../src/Oxygen/Scripting)                  | The functions for the environment use its interfaces. `self.params` reads the slot                                                                                                                                                                     |
| [Loading a scene](../../src/Oxygen/SceneInstantiation) | Sets lights, cameras, fog volumes, the environment and the record of an instance through their interfaces, and says why one was refused                                                                                                                |
| [Examples](../../Examples)                             | All that write into the environment, cameras and fog volumes, and the panels of the example shell, which say that a person edits. The preview sun asks for the role of a light                                                                         |
| The renderer                                           | The sky can ask for revisions first, and collects its values only when one is another                                                                                                                                                                  |

The design of the [scene graph](scene-graph.md) changes with it.

## Reference

```cpp
// What the scene notes, or `NotNoted`.
struct CreatedChange, DestroyedChange, ParentChange, PlaceChange;
struct TeleportChange, FlagsChange, LookChange;
struct NotNoted;

struct LightChange {
  TypeId light;
};

struct SlotChange {
  enum class Kind : std::uint8_t { kStarted, kChanged, kStopped };
  RuntimeScriptSlotId slot;
  Kind kind;
};

struct EnvironmentChange {
  TypeId system;
};

// Only `Scene` and the base class of the interfaces can make one. It cannot be
// copied or moved.
class WriteKey;

// Why a value was refused.
struct EditError {
  std::string field;
  std::string message;
};

template <typename Change> class WriteResult {
public:
  static auto Refused(EditError why) -> WriteResult;
  static auto Same() -> WriteResult;
  static auto Changed(Change change = {}) -> WriteResult;
};

// Each has 64 bits and a type of its own. Zero is none.
class LookRevision, PlaceRevision, StartRevision, LightRevision;
class EnvironmentRevision, AuthoredRevision;

class Scene {
public:
  // Only to read.
  auto GetEnvironment() const -> observer_ptr<const SceneEnvironment>;

  // One interface for each system. All of them can attach and detach it.
  auto GetFog() & noexcept -> FogInterface;
  auto GetSkyAtmosphere() & noexcept -> SkyAtmosphereInterface;
  // ...
  template <EnvironmentSystemType T>
  auto GetEnvironmentRevision() const -> EnvironmentRevision;

  // For all of a kind. Those of a single shape, light or camera are in its
  // component, so that who goes over them reads them on the way.
  auto GetLookRevision() const -> LookRevision;
  auto GetPlaceRevision() const -> PlaceRevision;
  auto GetStartRevision() const -> StartRevision;
  template <LightType T> auto GetLightRevision() const -> LightRevision;

  auto BeginAuthoring() -> AuthoringScope;
  auto GetAuthoredRevision() const -> AuthoredRevision;

private:
  // The only way in. A kind of change that it does not know does not compile.
  template <typename Change>
  auto NoteChange(const NodeHandle& node, SceneNodeImpl& impl,
    const Change& change) -> void;
  auto NoteChange(const SceneEnvironment& environment,
    const EnvironmentChange& change) -> void;
};

class ISceneObserver {
  virtual auto OnTeleported(const NodeHandle& node) noexcept -> void;
  virtual auto OnParentChanged(const NodeHandle& node) noexcept -> void;
  virtual auto OnScriptSlotActivated(const NodeHandle& node,
    RuntimeScriptSlotId id, const ScriptingComponent::Slot& slot) noexcept
    -> void;
  // The other two of a slot in the same way.
  // ...
};
```
