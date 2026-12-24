# Composition

- **Purpose:** How things are made of components in Oxygen.
- **Status:** Partly built. [What the code does today](_today.md)
- **Reviewed:** Not yet

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [The documents](#the-documents) · [Decisions](#decisions)

In Oxygen, a thing is what it is made of. What it is made of are its components,
and any C++ class can take the ones it needs, when it needs them: a crane takes
an operator, a key press takes a key and a time, a program takes something that
looks after its windows. A component can be data, or do work. The class stays an
ordinary class, and anybody can ask a thing which components it has. This is not
an ECS. It is composition as a way of thinking in C++.

## Why

### A game

A programmer builds a harbour. There is a crane, and the crane needs a place, a
shape, a lamp for the night, and an operator in its cabin. So the programmer
gives it these four. In the evening the operator goes home, and the crane is
operated from the control room. For that it needs remote operation, and gets it,
while the game runs.

Nobody has written a class for a crane with an operator, nor one for a crane
with remote operation. With ten things that a crane may have or not, there would
be a thousand classes. And nobody had to know in the morning which cranes would
work through the night.

In Oxygen, the harbour is a _scene_, and the crane is a _node_ in it. What the
crane was given are its _components_: a transform, which is its place, a shape,
a light, which is its lamp, an operator, and in the evening remote operation.

### The engine itself

Another programmer writes no game. They build the graphics of the engine, and
there everything is known beforehand. It needs queues for the graphics card,
lists of commands to hand out, and somebody who gives back memory when the card
has finished with it. For Direct3D 12 it also needs a device, compiled shaders,
and a cache.

C++ has two usual answers, and each asks for something in return:

- **Members.** One class holds everything. The order of its lines decides what
  is made first and destroyed last, and nothing says why. One day somebody
  tidies up the lines, and memory is given back to something that has gone.
- **Inheritance.** The common things go into a base class, the others below it.
  That works for as long as each thing belongs to one line of ancestors.
  Whatever two of them need, and a third does not, ends up in the base of all
  three.

With composition, **inheritance says what a thing is, and its components say
what it has.** The graphics for Direct3D 12 _is_ a graphics system, and one can
use it as such. The common class has taken the queues and the lists of commands
as components. The one for Direct3D 12 adds its device and its shaders, and the
common class never hears of them. Each component says which others it needs. If
they are not there, the program says so at its first start, with their names. At
the end, whoever needs another one goes before it.

### What the two have in common

The crane uses composition because nobody knows what it will become. The
graphics uses it because everybody knows, and wants to be able to read it in two
years. Both began with the same question. It is not "which class do I write?",
but **"what is this made of, and what needs what?"**

This is the way of thinking, and it goes from the large to the small. An engine
is put together from [modules](../engine/modules.md), which it knows only by
what they say about themselves. The module for input is a module, and takes
components like any other thing. A single key press is a time, a window, a key,
and whether it went down.

It is not a rule for everything. What a class always has, and nobody else asks
for, stays an ordinary member.

### The same one, or one like it

Several services work with one set of settings. When somebody changes them, all
have to follow. Several loaders count together how much memory they may use, and
a counter for each would mean nothing. Two windows show one document, and what
is typed into one appears in the other. Everything that is made with a device
needs this device, until the last of it has gone.

None of them needs one that is alike. They need the same one, and they are not
alike themselves. So it must be possible to give a thing what another one
already has.

### What it takes

One can only build like this if a component can be trusted once it is there.
Back in the harbour, that means:

- Whoever has found the lamp of the crane can keep a pointer to it,
  [whatever else comes and goes](resource-table.md#why) in the harbour.
- Eight threads can [look for crates at once](resource-table.md#why), and are
  faster than one.
- When it gets dark, [all lamps are found at once](component-store.md#why).
  Nobody walks past a hundred thousand things to ask each whether it is a lamp.

And it has to cost little, since everything is made like this: a texture, a list
of commands, and each of a thousand movements of the mouse in a second.

This design is not about these:

- How places in the world follow from the places of the parents, and how the
  scene finds what has moved. That belongs to the design of the scene.
- Who may change the world, and when. That is decided by the
  [execution model](../engine/execution-model.md): one thread changes it, and
  others may look. What is promised here holds even where several change it.

## What happens

| #   | Situation                                                                                               | What the programmer does and gets                                                                                                                                                                                    |
| --- | ------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| S1  | The operator of a crane goes home, and it has to be operated from the control room, while the game runs | They give the crane a remote operation component, and take the operator away. The control room finds it from then on. No class is written for it                                                                     |
| S2  | The engine has to pass on a key press                                                                   | They write an ordinary class, with its own members and functions. Its constructor takes components for the time, the key, and whether it went down. No scene is involved                                             |
| S3  | The platform has to look after its windows, and hears of them from the events of the system             | The window manager is a component that does work. It says that it needs the component that fetches the events. That one is there before it, and goes after it                                                        |
| S4  | Somebody writes the graphics for Direct3D 12                                                            | They begin with the common graphics class, which has its components already, and add some for the device and the shaders. Whoever knows only the common class can use it, and that class knows nothing of the others |
| S5  | In the control room, somebody clicks on a crane that a human operates                                   | The control room asks whether there is a remote operation component, or asks for it and gets nothing. Only who asks for a component that must be there gets an error, with its name                                  |
| S6  | At dusk, all lamps of the harbour go on                                                                 | One loop over the light components of this harbour, each with the thing that has it. The lamps of the town are not touched                                                                                           |
| S7  | Somebody takes away the place of the crane, while its lamp hangs there                                  | To remove the transform is refused, and the error says that the light needs it                                                                                                                                       |
| S8  | Somebody takes away the place of a berth, which is a node with nothing but a place                      | It is refused, although nothing needs the transform: a node always has one. They can replace it                                                                                                                      |
| S9  | A listener wants to add something of its own to a key press                                             | It does not compile. Key presses do not open their components to others                                                                                                                                              |
| S10 | Several services work with the same settings, and somebody changes them                                 | One service has a settings component, and the others are given the same one. All see the change. The settings go with the last service that has them                                                                 |
| S11 | A key press goes to several listeners, and one of them keeps it for later                               | Each gets a copy, and all copies have the same components. These go when the last copy goes                                                                                                                          |
| S12 | The harbour needs ten more cranes like the first one                                                    | They clone it. Each clone has components of its own, so one crane can be moved without the others                                                                                                                    |
| S13 | The crane gets a whole new place, while a camera hangs on it                                            | They replace the transform, and the camera uses the new one from then on                                                                                                                                             |

The [other documents](#the-documents) go on with situations of their own.

## The idea

**A thing is made of components, and it alone decides what they mean to it.**

Inheritance says what a thing is, and its components say what it has. The
components know their own work, and what they need for it. What it means to have
them, and what may be done with them, only the thing can say (COMP_8):

- **What it always has.** A node without a place means nothing. So a node always
  has a transform. One can replace it, but not take it away, even when no other
  component needs it. And nobody has to ask whether it is there (S8).
- **What it may have.** A crane may have an operator, or remote operation, or
  neither. These come and go, and it is still the same crane. For them one asks
  when one needs to know, since the answer is good for now (S1, S5).
- **What does not go together.** A camera sees with perspective or without, so a
  node that has one of the two refuses the other.
- **Who may change it.** Anybody may ask a thing what it has. A key press lets
  nobody change it, and keeps for life what it began with (S9).

**Of each type, a thing has one component at most (COMP_3).** This keeps things
simple for whoever builds with them. The harbour needs a camera. One takes a
node and adds a camera to it, and from then on it is the camera, for everybody.
Nobody can give it a second place, since it has one.

Then it needs a projector that moves with it. The same node gets a light. Then
it needs two, one that shines forward and one backward. Now each becomes a node
of its own, below the camera, and moves with it as before. A node costs little,
and does not have to stand for an object that one sees. So the hierarchy takes
care of the many, and no node becomes a riddle with two cameras and four lights.

What only belongs together, and needs no place of its own, can also be held by
one component. A hundred scripts can be in the one component for scripts of a
node, or on a hundred nodes below it.

How a type is the same everywhere, although Oxygen has no RTTI, is a design of
its own: [the type system](../type-system/README.md).

A crane that the game has made can be given its remote operation by a plugin,
and a third module may take it away. All of them have to work with the crane in
the same way. So Composition is only there once in a program, as **one DLL that
all modules use** (COMP_4).

Every class can be made of components, and none has to. It keeps its own
members, functions and bases (S2, S3).

Three things are always true, for every component of every thing:

- **A component never moves.** It keeps its address until it is destroyed, and
  its memory is not used again while somebody could still look at it (COMP_5).
- **A component is never without what it needs.** What it needs is there before
  it, stays as long as it does, and goes after it (COMP_6).
- **A component lives as long as something has it.** It can belong to more than
  one thing. It goes with the last of them, and never knows whose it is
  (COMP_7).

The second and the third together say what can be shared: **a component is
shared together with what it needs.** Settings need nothing, so any thing can be
given them. A lamp needs a place. Who wants to share the lamp has to share the
place too.

**The same one, or one like it.** There are three ways to give a thing what
another one has, and they do not mean the same:

- **To share**: one component of the other, the same one. The two things can be
  of different classes (S10).
- **To copy**: another thing with all the _same_ components. Whoever changes one
  of them changes it for all copies (S11).
- **To clone**: another thing with components of _its own_, which begin alike
  (S12).

Whether a thing can be copied or cloned, only its class can say. A key press can
be copied. A window can be neither copied nor cloned.

**A pattern: many things that belong together.** A crane can always say what it
has. Often one needs the other direction: who has a lamp? The crane cannot know
this of others, and the lamp does not know whose it is. So things that belong
together, as the nodes of a scene, share a **ComponentStore**, and one asks the
ComponentStore. It finds all lamps without looking at a single crate (COMP_11).

There are thousands of transforms in a scene, and often one goes over all of
them. So the ComponentStore keeps components of the same type next to each
other, in a **ComponentTable**. A component of which there are only a few has
memory of its own. Since a component never moves, one that is removed leaves a
hole in its table. This is the price: a loop over a table with many holes takes
up to twice as long.

And while one thread looks at the operator of a crane, another may take them
away. Whoever looks is a **reader** of the ComponentStore. What is removed is
destroyed when no reader can be looking at it any more.

A texture or a key press belongs to no such group, and needs none of this.

This is the scene, with two types of components:

```mermaid
flowchart TB
  systems["Scene, renderer,<br/>physics, scripts"] --> composition["Composition:<br/>which components"]
  composition --> store["ComponentStore<br/>of the scene"]
  store --> lights["ComponentTable<br/>of lights"]
  store --> places["ComponentTable<br/>of transforms"]
  store --> lists["Who has<br/>what?"]
  store --> readers["Readers:<br/>who still looks?"]
```

## Terms

All of them have been met above. This is to look them up.

- **Component**: something that a thing has or can do. It has a
  [type](../type-system/README.md), and is asked for by it.
- **Composition**: a thing that is made of components, at most one of each type.
  Where a sentence says "thing", it means one of these.
- **To need**: a component can say that it only makes sense together with
  another one, as a lamp with a place.
- **To share**: to have the same component as another thing.
- **Copy**: another thing with the same components.
- **Clone**: another thing with components of its own, which begin alike.
- **ComponentStore**: what a group of things has in common: a ComponentTable for
  each type, and the answer to who has what.
  [What it promises](component-store.md#the-componentstore)
- **ComponentTable**: the components of one type in one ComponentStore, next to
  each other. [What it promises](component-store.md#the-componenttable)
- **Reader**: whoever looks at something in a ComponentStore, without a lock. It
  does not matter at what: a component in a ComponentTable, one with memory of
  its own, or who has what.
  [What readers can rely on](resource-table.md#readers)

## The documents

| Document                                    | Module      | What is designed there                                                                                                                              |
| ------------------------------------------- | ----------- | --------------------------------------------------------------------------------------------------------------------------------------------------- |
| [The Composition](composition.md)           | Composition | **Composition**: how a thing takes, finds, exchanges, shares and clones its components, how it decides about them, and how long a reference is good |
| [The ComponentStore](component-store.md)    | Composition | **ComponentStore**: who has what. **ComponentTable**: where the components of one type lie together                                                 |
| [The ResourceTable](resource-table.md)      | Base        | **ResourceTable**: how anything gets an address that never changes. A ComponentTable is one. **Readers**: how threads look while others remove      |
| [The type system](../type-system/README.md) | Composition | **Types**: how a component is asked for by what it is, in every DLL                                                                                 |
| [What the code does today](_today.md)       |             | What is in the way, what the work changes, and what it gains. It is deleted when the design is built                                                |
| [Prototypes](_prototypes.md)                |             | Code that was tried, to begin the implementation with. It is deleted at the same time                                                               |

## Decisions

COMP_1, COMP_2, COMP_3 and COMP_4 are given: only the maintainer can change
them. COMP_5 to COMP_8 are what the design stands on: whoever changes one makes
another design. The others are chosen, like all decisions in the other
documents: a better idea or a new measurement can change them, and what is above
still holds.

Only these decisions can be referred to from other documents. A number never
changes, and a new decision takes the next that is free. The weight is in the
order of the table.

| #       | Decision                                                                                          | Why                                                                                                                                                                                                                                                                                                                                                                 | Rejected                                                                                                                                                                                                                                                                                                                     |
| ------- | ------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| COMP_1  | Composition is a way of thinking in C++, and not an ECS                                           | A thing is an ordinary class that owns its components and keeps its own functions. Windows, textures, key presses and nodes are all made this way                                                                                                                                                                                                                   | An ECS, where a thing is only a number, and what it does lives in systems                                                                                                                                                                                                                                                    |
| COMP_2  | Oxygen has no RTTI                                                                                | A baseline of the whole engine, and settled. The reasons are [with the type system](../type-system/README.md#why-not-rtti). Composition asks for a component by its type in [the type system](../type-system/README.md), like everybody else in the engine, and the answer is the same in every DLL                                                                 | RTTI, for the same reasons                                                                                                                                                                                                                                                                                                   |
| COMP_3  | A thing has at most one component of a type                                                       | A thing stays easy to understand: it has a camera, so it is a camera. Whoever asks by type gets one answer. And many of a kind are no problem, since nodes are light and can have others below them: the hierarchy is there for that                                                                                                                                | Several components of one type in one thing. That suits an engine whose nodes are heavy, so that one wants few of them. Here it would only make each node harder to understand: which of its two cameras, which of its four lights?                                                                                          |
| COMP_4  | Composition is only there as one DLL                                                              | It has what all modules of a program must have in common: how things are made of components, what is where, and [what an object is](../type-system/README.md). If all use it from the one DLL, there is one of everything, and all run the same code. The build makes it so, and [a second copy stops the program](../truly-global-objects/README.md#one-copy-only) | A static copy in a program or a plugin. It works for as long as it is built exactly like the engine. After that, two modules work on the same components and understand them differently                                                                                                                                     |
| COMP_5  | A component keeps its address for as long as it exists                                            | Others point at it: the lamp at the place of the crane, and whoever has asked for it once. If it moved, they would all look at something else, and nothing would tell them                                                                                                                                                                                          | Move components together when one is removed, so that no holes stay. A loop is then up to twice as fast when many have gone, but nobody can keep a pointer                                                                                                                                                                   |
| COMP_6  | A component says what it needs, and it is held to it                                              | A mistake shows where it is made: when a component is added too early, or taken away too soon. For what is put together once, as the graphics, that is at the first start                                                                                                                                                                                           | Each component looks for the others when it uses them. The error then comes later, and far from its cause. Or what depends on a removed component goes with it. Then things disappear that nobody has removed                                                                                                                |
| COMP_7  | A component lives as long as something has it, and does not know whose it is                      | One can give a component to a second thing without asking who will destroy it, and when. Whoever writes a component does not have to think of its owners                                                                                                                                                                                                            | One owner for each component. It is simpler, but two things that need the same settings cannot have them. Or no owner: somebody has to say when it goes, and will be too early or too late                                                                                                                                   |
| COMP_8  | Only the thing decides what its components mean to it, and what may be done with them             | A component cannot know what it is good for in each thing, and whoever uses a thing should not have to. So there is one place where one can read it, and whoever breaks it is told so at once                                                                                                                                                                       | To let everybody change every thing. Then each who uses a node has to check for what is always there, or forgets to. Or to let the component decide. It would have to know all things that it can ever be in                                                                                                                 |
| COMP_9  | Copies share their components, clones have their own, and a class says which of the two it allows | A key press is made once and never changes, so its listeners can share it for next to nothing. Ten cranes will all be changed, so they have to be apart. Only who writes the class knows which it is                                                                                                                                                                | One kind of copy for all. If it always shares, one moves a crane and ten cranes move. If it never shares, each listener pays for components that nobody will change. And if the word "copy" can mean both, nobody knows what they get                                                                                        |
| COMP_10 | A thing can be given one component that another one has                                           | Things that are not alike can need the same one. Then its life is clear without anybody taking care of it, and one can ask each of them for it                                                                                                                                                                                                                      | To share only by copying a whole thing. It helps only things that are alike. Or a component of its own for each, which points to something common. That is right for large data that somebody else looks after, such as the shape of a crate. For everything else, there would be a second kind of ownership beside this one |
| COMP_11 | To find all things that have a component, nobody looks at those that do not                       | All lamps at dusk, all shapes for the picture: this is how a system works on many things at once, and most things are not lamps. To look at each takes 28 ms for 2,400 lights among 100,000 nodes, against 0.01 ms                                                                                                                                                  | To look at each thing, and ask. Or each system keeps a list of its own, and each forgets something else                                                                                                                                                                                                                      |
