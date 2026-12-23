# Contact and queries

- **Purpose:** How a game learns which objects touch, and how it asks what is at
  a place.
- **Status:** Partly built. Contacts are found and three kinds of question are
  answered. Much of what the game is told is missing or wrong, listed in
  [what is missing](#what-is-missing).
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits)

A game learns about contact in two ways. It is told when two objects start and
stop touching, and it can ask at any moment what is at a place. Both speak of
whole objects of the scene, never of the pieces inside the physics engine. Both
obey the same layers. The game is told after the simulation has finished its
steps and before gameplay runs, so what it does about a contact shows in the
same picture. What it is told about the force of an impact is an estimate.

## Why

The player walks through the stone arch of the courtyard, and a bell rings. A
crate falls off the stack and lands on the stone with a loud knock. Another one
slides down gently and makes no sound. The player aims at the iron gate, and a
dent appears where the shot lands, facing the player.

Nothing in the picture knows any of this. The simulation does, since it had to
find each of these contacts to keep the objects apart. But it knows them in its
own way. A stone arch is hundreds of triangles, and a crate that slides over it
touches a new one all the time. If the game heard about each of them, the crate
would knock a hundred times on its way down.

In scope: which objects touch, what the game is told about it and when, the
questions a game can ask, and what both have in common. Out of scope, and who
owns it:

- Which layer an author gives to an object:
  [physics authoring](physics-authoring.md#whom-it-touches).
- When the simulation steps, and who moves an object:
  [scene and simulation](scene-and-simulation.md).
- The names a script uses:
  [physics scripting](../scripting/physics-scripting-api.md).

## What happens

| #   | Situation                                      | What the game is told, or gets                                                |
| --- | ---------------------------------------------- | ----------------------------------------------------------------------------- |
| S1  | A crate lands on the stone                     | One begin, with the place, the direction and the strength of the impact.      |
| S2  | It slides over many triangles of the arch      | Nothing more. It still touches the same arch.                                 |
| S3  | The player walks into the zone under the arch  | One begin. The other object is the player.                                    |
| S4  | A crate comes to rest in the zone              | Nothing. It is still there, also when it falls asleep.                        |
| S5  | A crate touches and bounces off in one frame   | A begin and an end, in this order.                                            |
| S6  | The bell and the score both want to know       | Each of them is told.                                                         |
| S7  | A crate in the zone is deleted                 | An end. The crate is named as gone.                                           |
| S8  | A script starts while the player is inside     | No begin, since nothing began. It asks who is in the zone now.                |
| S9  | The player shoots at the gate                  | The nearest solid thing on the way, where it was hit, and which way it faces. |
| S10 | The shot passes through the zone               | It does not stop there. A zone is hit only when the question asks for zones.  |
| S11 | A beam goes through everything                 | All objects on its way, nearest first, each of them once.                     |
| S12 | More objects are found than there is room for  | Those that fit, and that there were more.                                     |
| S13 | The game asks while a step is computed         | It is refused, with a message. Positions are changing at that moment.         |
| S14 | A cart of gravel is emptied: too many contacts | Some are ignored for that step, and the log says so. The game goes on.        |

## The idea

**The simulation deals in pieces and steps. The game deals in objects and
frames. One place translates.**

- However many pieces touch, two objects have one contact. It begins with the
  first piece and ends with the last.
- A contact is a state that lasts, and an event is only its beginning or end. So
  it can be asked for at any time, and falling asleep does not end it.
- What the simulation finds during its steps is collected, and handed over once,
  when nothing moves any more.

```mermaid
flowchart LR
  step["Simulation<br/>finds pieces that touch"] --> pairs["Physics module<br/>keeps pairs of objects"]
  pairs -->|begin, end| told["Listeners<br/>of each object"]
  pairs -->|who touches it now| ask["Game code"]
  world["Simulation<br/>after its last step"] -->|ray, sweep, overlap| ask
```

## Terms

- **Contact**: two objects that touch. It has a beginning and an end.
- **Zone**: an object that notices others and lets them pass. It is made of a
  body that is a _sensor_. A contact with a zone is called a **trigger**.
- **Listener**: game code that wants to be told about the contacts of an object,
  or about all of them.
- **Ray**: a straight line from a point, in a direction, up to a distance.
- **Sweep**: a shape moved along such a line.
- **Overlap**: a shape held at one place.
- **Piece**: what a shape is made of inside: a triangle, or a part of a
  compound.

_Layer_ and _mask_ are explained in
[physics authoring](physics-authoring.md#whom-it-touches), _asleep_ in
[scene and simulation](scene-and-simulation.md#at-rest).

## Design

### Parts

| Part                                                                                         | Where          | It decides                             | It refuses to                     |
| -------------------------------------------------------------------------------------------- | -------------- | -------------------------------------- | --------------------------------- |
| [Backend events](../../src/Oxygen/Physics/System/IEventApi.h)                                | Physics        | Which pieces began or stopped touching | Know the scene, or call game code |
| [Queries](../../src/Oxygen/Physics/System/IQueryApi.h)                                       | Physics        | What a ray, sweep or overlap finds     | Change anything                   |
| [Physics module](../../src/Oxygen/PhysicsModule/PhysicsModule.h)                             | Physics module | Which objects touch, and who is told   | Tell anyone during a step         |
| [Script events](../../src/Oxygen/Scripting/Bindings/Packs/Physics/PhysicsEventsBindings.cpp) | Scripting      | How a script receives an event         | Keep a state of its own           |

The backend promises its events in the order in which they happened, from one
world, with nothing lost. It collects them, because it finds contacts on several
threads at once, while all bodies are locked.

### Who touches whom

An object is in one of 32 layers and has a mask of the layers that it touches.
Two objects touch only when each has the other in its mask. This one rule
decides for solid bodies, zones, characters and soft bodies alike.

Layer and mask belong to the body. The same shape can be a crate in one place
and debris in another. Two static objects never touch, since neither moves.

A question has a mask too. It finds the objects whose layer is in that mask. It
does not look at the masks of the objects, because a question is not an object
and belongs to no layer. A question can also name objects to leave out, such as
the player who shoots.

### Zones

A zone is a body that is a sensor. It takes part in contacts like any other
object, but pushes nothing and is not pushed.

Rays, sweeps and overlaps leave zones out, unless the question asks for them. A
zone is not seen, so nobody would understand why a shot ends in the air.

**This may change.** The support for zones is unfinished: a scene can make a
zone, but there is no complete way to author one, and no zone changes gravity or
damping. The engine also has
[areas](../../src/Oxygen/Physics/System/IAreaApi.h), a second kind of zone that
no scene, script or game can create yet. Which of the two remains, and what a
question finds by default, will be settled when zones are finished. The
[roadmap](../../ROADMAP.md#zones) has the item.

### What a contact says

| Field            | What it says                                                               |
| ---------------- | -------------------------------------------------------------------------- |
| Kind             | Contact or trigger, begin or end                                           |
| The other object | Its node, for a body, a character or a soft body                           |
| Place            | One point where they touch, in the world                                   |
| Direction        | The surface normal, pointing from the other object to the one that is told |
| Depth            | How far they overlap                                                       |
| Strength         | The estimated impulse of the impact, in N·s                                |

Each object is told from its own side: "I touch the other". For the crate that
lands, the direction points up. For the stone below it, the same contact points
down. A listener for all contacts gets both nodes, and the direction from the
first to the second.

An end has no place, direction or strength: nothing touches any more. A trigger
has no strength, since a zone does not stop anything.

**The strength is an estimate.** A contact is found before the simulation knows
how it will resolve it. The backend estimates it from the speed and mass of the
two objects. This is good for one crate on the stone. It is not good when many
objects meet at once, so nothing exact, such as a scale, may be built on it.

### When a contact begins and ends

The physics module keeps the list of the objects that touch. The backend reports
pieces, and the module counts them for each pair:

- The first piece that touches begins the contact. The others change nothing.
- The last piece that lets go ends it.

**Asleep is not gone.** An object that has come to rest is put to sleep, and the
backend then forgets its contacts. The module keeps them. When one of the two
wakes up, the next step shows whether they still touch: if not, the contact ends
then, and if so, nobody is told anything.

**Gone is an end.** When an object is deleted, or its body is removed, its
contacts end. The listener of the other object is told, and the node of the
deleted one is empty. The deleted object itself is not told.

When the scene is replaced, the list is emptied and nobody is told. Its
listeners go with it.

### Who is told, and when

A listener names an object, or all contacts. There can be any number of them,
and each is told. Being told takes nothing away from the others.

- They are told at the beginning of the gameplay phase: after the last step of
  the frame, and before the rest of the game code. A push that the game gives in
  reply works in the next step.
- They are told in the order in which things happened. Two listeners of the same
  object are called in the order in which they started to listen.
- A listener may do what game code may do in gameplay: push, teleport, take a
  body off, stop listening. It is called when no step is running. An object
  whose body an earlier listener has taken off is still named. Deleting the
  crate changes the tree of nodes, and so waits for the
  [scene changes](scene-and-simulation.md#one-frame) of the same frame.
- What nobody listens to is not kept beyond the frame.

Listening costs nothing while nothing begins or ends. There is no event for "is
still touching". Whoever needs that asks the module for the objects that touch
this one now, and gets the same list that the events come from.

### Asking

| Question | It answers                     | Used for                            |
| -------- | ------------------------------ | ----------------------------------- |
| Ray      | What is on this line           | Shots, sight, what the mouse is on  |
| Sweep    | What would this shape run into | Does the cart fit through the arch  |
| Overlap  | What is inside this shape      | An explosion, a free place to stand |

A ray and a sweep can be asked in three ways: is there **any** object, which is
the **closest**, or **all** of them. An overlap has no closest, so it has the
first and the last. _Any_ stops at the first thing it finds, and is the
cheapest.

Every answer promises the same:

- **It names objects.** Each is found once, however many of its pieces are hit.
  It carries the node, for a character as for a crate. When an object has no
  node, it is still reported, without one: a wall that nobody named still stops
  a shot.
- **The place and the direction are those of the surface.** The direction is the
  normal at the point that was hit, on the side from which the line came.
- **All** answers are ordered from near to far. An overlap has no order.
- **The caller gives the room.** If more is found than fits, the answer says so.
  A ray and a sweep keep the nearest ones.
- **Nothing found is an answer, not a failure.** A wrong question, such as a
  direction of zero, is refused.

A direction may have any length. Distances are always in metres. The shape of a
sweep or an overlap can be turned. A line that starts inside a solid form hits
it at a distance of zero, so whoever shoots leaves itself out.

An answer describes the world after the last step. An object that the game has
just moved is found at its new place only after the next step, or after it was
teleported.

### Too many contacts

There is room for a fixed number of [contacts](#limits). When a step needs more,
the backend leaves some out, and two crates may sink into each other for a
moment. The step still counts. The module logs it once until it is over, with
the limit that was reached, and the game goes on.

### Walk through: a crate lands on the stone

```mermaid
sequenceDiagram
  participant B as Backend
  participant M as Physics module
  participant C as Crate's script
  participant S as Score
  Note over B: 1. two triangles<br/>touch the crate
  Note over B: 2. notes two pieces<br/>and the strength
  Note over B: 3. last step is done
  M->>B: 4. takes the notes
  Note over M: 5. one new pair:<br/>crate and arch
  M->>C: 6. begin, strength 90 N·s
  Note over C,S: 7. the score is told too
  Note over C: 8. a loud knock
```

1. A crate of 40 kg falls from a little over a quarter of a metre and lands with
   2.25 m/s. It touches two triangles of the arch.
2. The backend estimates the impulse that stops it: 40 kg times 2.25 m/s, so 90
   N·s. It writes down two pieces. It cannot call the game, since all bodies are
   locked.
3. All steps of the frame are done.
4. The physics module takes what was noted.
5. Crate and arch were not in the list, so a contact begins. The second piece
   only raises its count to two.
6. The script of the crate is told once, before gameplay (S1).
7. The score listens to all contacts, and is told as well (S6).
8. The script plays the sound as loud as the strength says. The crate that slid
   down gently had 2 N·s, and stays silent.

Then the crate slides over ten more triangles. Pieces come and go, but the count
never reaches zero, and nobody is told (S2). It falls asleep, and is still in
the list (S4).

### Walk through: too much gravel

1. A cart drops twelve thousand stones. In one step they need more contacts than
   there is room for.
2. The backend resolves those that fit, and says that some were left out.
3. The physics module logs it, with the limit. It does not repeat the step.
4. Contacts that were found are told as usual. A few stones sink into others.
5. A moment later the stones have spread. The step has room again, and pushes
   them apart (S14).

### What is missing

The promises above hold, except these:

| Promise                                            | Today                                                                                                              | Issue                                                |
| -------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------ | ---------------------------------------------------- |
| The direction of a ray's hit is the surface        | It is the ray itself, turned around                                                                                | [#169](https://github.com/abdes/DroidNet/issues/169) |
| Too many contacts are logged, and the game goes on | [The game stops](../../src/Oxygen/PhysicsModule/PhysicsModule.cpp)                                                 | [#166](https://github.com/abdes/DroidNet/issues/166) |
| One begin and one end for two objects              | One for each pair of pieces                                                                                        | [#172](https://github.com/abdes/DroidNet/issues/172) |
| Asleep is not gone                                 | An end is told when an object falls asleep                                                                         | [#172](https://github.com/abdes/DroidNet/issues/172) |
| Characters are named                               | An event has no node for a character, a scene ray that hits one finds nothing, and an overlap gives a wrong body   | [#170](https://github.com/abdes/DroidNet/issues/170) |
| Every listener is told                             | [The first to read takes all](../../src/Oxygen/PhysicsModule/PhysicsModule.h), and nobody can listen to one object | [#182](https://github.com/abdes/DroidNet/issues/182) |
| Told before gameplay of the same frame             | A script reads them one frame later                                                                                | [#182](https://github.com/abdes/DroidNet/issues/182) |
| What nobody listens to is not kept                 | It is kept until the module ends, and grows                                                                        | [#171](https://github.com/abdes/DroidNet/issues/171) |
| The strength of an impact                          | Always zero                                                                                                        | [#183](https://github.com/abdes/DroidNet/issues/183) |
| Rays leave zones out                               | They hit zones                                                                                                     | [#184](https://github.com/abdes/DroidNet/issues/184) |
| Any, closest, all                                  | A ray has only the closest, a sweep and an overlap only all                                                        | [#184](https://github.com/abdes/DroidNet/issues/184) |
| Each object once, and whether there were more      | An overlap or sweep repeats an object for each piece, and a full answer does not say so                            | [#184](https://github.com/abdes/DroidNet/issues/184) |
| Any length of direction, turned shapes             | C++ code must give a direction of length 1, and zero is not refused. A shape cannot be turned                      | [#184](https://github.com/abdes/DroidNet/issues/184) |
| No question during a step                          | Only scripts are refused                                                                                           | [#184](https://github.com/abdes/DroidNet/issues/184) |
| Which objects touch this one now                   | Cannot be asked                                                                                                    | [#182](https://github.com/abdes/DroidNet/issues/182) |

A character also takes no notice of its layer yet
([#161](https://github.com/abdes/DroidNet/issues/161)).

## Decisions

**D1. A contact is between two objects.** _Rejected:_ report each piece, as the
backend does. Every game would have to count them, and each would count
differently.

**D2. The module tells the listeners of each object, on both sides.** This is
what the backend advises, and what its users do: it finds the two objects of a
contact and passes it on to each. _Rejected:_ one list for the frame, read by
everyone. It is simpler, but every script would go through every contact to find
its own. _Rejected:_ a list that is emptied by whoever reads it. Then only one
part of a game can use contacts at all.

**D3. Listeners are told after the steps, never during one.** _Rejected:_ call
them when the contact is found. The bodies are locked then, and several threads
would run game code at once.

**D4. Falling asleep does not end a contact.** _Rejected:_ pass on what the
backend says. A door that a crate holds open would close as soon as the crate
came to rest.

**D5. There is no event for "still touching".** The state can be asked for.
_Rejected:_ an event in each step. A stack of a hundred crates would send
hundreds of them in every step, and almost nobody listens.

**D6. Questions leave zones out unless asked.** It may change when zones are
finished. _Rejected:_ find them, and let layers keep them out. Each forgotten
layer would be an invisible wall for shots.

**D7. Layer and mask are on the body, 32 of them.** The backend gives one layer
to each body, and 32 with a mask is what engines of this kind usually offer.
_Rejected:_ on the shape, with 64. Every use of a crate in another layer would
need another shape, and a body can have only one layer anyway.

**D8. The strength is estimated when the contact begins.** _Rejected:_ wait for
the exact one. It is known only after the step has resolved all contacts, it is
spread over several steps, and the backend does not hand it out.

**D9. A full buffer costs contacts, not the game.** _Rejected:_ stop, so that
the mistake is seen. The player loses everything for a pile of stones that would
have settled by itself.

## Limits

- **Contacts:** one simulation has room for 65,536 bodies, 65,536 pairs of
  bodies that are close to each other, and 10,240 contacts between pieces. The
  numbers are [fixed in the code](../../src/Oxygen/Physics/Jolt/JoltWorld.cpp).
- **Layers:** 32. A body with a higher number is refused.
- **Soft bodies** touch rigid bodies only. Their contacts have a direction, but
  no place and no strength.
- **Zones** notice bodies that move. They notice neither static bodies nor other
  static zones.
- **Threads:** questions and listeners belong to the main thread, between steps.
- **Scripts:** a script gets at most 1024 answers to one question, and 64 when
  it does not say how many.
