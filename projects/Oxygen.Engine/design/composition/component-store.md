# The ComponentStore

- **Purpose:** Where the components of things that belong together are kept, and
  how one finds out who has what.
- **Status:** Built
- **Reviewed:** 2026-12-24

[Why](#why) · [What happens](#what-happens) · [Terms](#terms) ·
[Design](#design) · [Decisions](#decisions) · [Limits](#limits) ·
[Proof](#proof) · [Reference](#reference)

A crane knows its lamp. That is a matter of [the Composition](composition.md).
This page is about the other direction, and about where the lamp lies. It stands
on [the ResourceTable](resource-table.md), and is in the module Composition.

## Why

A programmer wants to switch on all lamps, because it is getting dark. There are
two hundred. The only way is to walk past all hundred thousand things and to ask
each whether it is a lamp.

The harbour should know. And when the harbour is over, everything that was in it
should go, and nothing of the town.

## What happens

These add to [the lamps at dusk](README.md#what-happens):

| #   | Situation                                                                                   | What the programmer does and gets                                                                                            |
| --- | ------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------- |
| S1  | The harbour ends, and the town goes on                                                      | They end the scene. Its ComponentStore goes with all components in it, and gives back their memory. The town notices nothing |
| S2  | A loader on a worker takes the operator off a crane, while the game runs on the main thread | A debug build stops at the removal of the component, and names both threads                                                  |

## Terms

- **Thing number**: says which thing it is. For a node it is its handle.
- **List of a type**: which things of a scene have a component of this type,
  each with a pointer to it.

ComponentTable and ComponentStore are
[explained for the whole](README.md#terms), and the words for places and handles
[with the ResourceTable](resource-table.md#terms).

## Design

| What                                  | It decides                                                               | It refuses to                             |
| ------------------------------------- | ------------------------------------------------------------------------ | ----------------------------------------- |
| [ComponentStore](#the-componentstore) | Which ComponentTable a type has, and which things have a component of it | Mix the components of two scenes          |
| [ComponentTable](#the-componenttable) | Where the components of one type lie                                     | Let anybody but composition add or remove |

### The ComponentStore

The type of a component says whether many of its kind are expected. If so, it
lives in the ComponentTable of its type, next to its kind. If not, as for those
of a window, a texture or an input event, it has a piece of memory of its own.
The composition treats both alike: the same entries, the same speed to find one,
the same safety for threads.

A ComponentStore has one ComponentTable for each such type. A scene has a
ComponentStore and gives it to its nodes. Compositions that belong to nobody use
the one of the process, which is found once and then remembered.

- **It has only the things of this ComponentStore**
  ([S6](README.md#what-happens)). The lamps of the town are in another one.
- **It has one group of [readers](resource-table.md#readers) for all that is in
  it**: its ComponentTables, its lists, and the components with memory of their
  own. So whoever opens one reading scope can go from a list to a lamp, and from
  there to its place, and nothing on this way disappears. The price is that a
  scope which stays open holds up the memory of the whole ComponentStore, and
  not of one ComponentTable ([S9](resource-table.md#what-happens)). Other
  ComponentStores are not held up.
- A scene gives the same readers to the table of its nodes.
- When a ComponentStore ends, all its components have gone before. A debug build
  checks it.

### Who has what

What has to be ensured is [COMP_11](README.md#decisions) in
[the decisions of the whole](README.md#decisions). This is how it is done (D5).

From a crane to its lamp, the way goes through the entries of the crane. The
other way needs a list. For each type that says it is listed, the ComponentStore
keeps one, with a row for each thing that has such a component:

| Thing   | Its light |
| ------- | --------- |
| Crane 1 | Lamp A    |
| Crane 2 | Lamp B    |
| Quay    | Lamp C    |

"Switch on all lamps" goes down this list, and has the thing and the lamp in
each row. It never looks at the crates. A component that several things share
has a row for each of them.

What it promises:

- **The list is always right.** The composition writes the row when it adds the
  component, and takes it away when it removes it. The same goes for an
  exchange, a copy, and the end of a thing. No other code has to do anything,
  and the component does not know that it is listed.
- **A thing that is removed leaves the lists at once**, also when somebody still
  looks at it or holds it. It keeps its components until it is destroyed.
- **To ask takes as long as there are lamps**, however many things there are.
- **The answer has every lamp that is there from the beginning of the question
  to its end.** One that comes or goes meanwhile may be in it or not.
- A thing is listed when it has a [thing number](#terms). A key press has none,
  and is in no list.
- The thing is given by its [thing number](#terms). The table of nodes tells a
  node its handle [before it is made](resource-table.md#the-table), so its first
  components are listed under the right number.
- The list does not care where the components lie, in a ComponentTable or in
  memory of their own. It is a [ResourceTable](resource-table.md) itself, so
  threads can go over it while others add and remove.

### Who may change it

A ComponentStore can be given the thread to which it belongs, as a scene gives
it the main thread. In a debug build, a component that another thread adds,
removes or replaces stops the program, and both threads are named (S2). To find
components is not checked, and costs nothing more. A loader that fills a new
scene on its own thread hands it over when it is done.

### The ComponentTable

A ComponentTable is a [ResourceTable](resource-table.md) that keeps the
components of one type for one ComponentStore. How items get their place, are
found and are removed is all designed there. A ComponentTable adds this:

- **The ComponentStore makes it** when the first component of the type is added,
  gives it its readers, and ends it. Nobody else does.
- **Only composition adds to it and removes from it.** The entries of things
  point into it, so nobody may take a component away behind their back.
  Everybody can look.
- **It has each component once**, however many things share it. The list of who
  has what has a row for each thing. So whoever wants to do something to each
  lamp goes over the ComponentTable, and whoever needs to know where the lamps
  hang goes over the list.

## Decisions

These add to [those of the whole](README.md#decisions):

| #   | Decision                                                                                       | Why                                                                                                                                                                                                        | Rejected                                                                                                                                                                                                                                                   |
| --- | ---------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | Components of a type lie together, whatever else the thing has                                 | Components come and go while a thing lives. That should cost only the component itself                                                                                                                     | Archetypes: things with the same components lie together, as in Unity DOTS. Loops over two components at once took 15 % less, but adding or removing one took 9 times as long, following parents 1.6 times, and all components of the thing move each time |
| D2  | A ComponentStore for each scene                                                                | "All lights of this scene" is one loop, a scene that ends takes its memory with it, and two scenes never wait for each other                                                                               | One ComponentStore for the process                                                                                                                                                                                                                         |
| D3  | The type of a component says whether it is kept with its kind                                  | Whoever writes it knows whether there will be thousands                                                                                                                                                    | All of them in ComponentTables. For the one device of the graphics system, a table is only overhead. Or none of them, with the list alone: as fast up to 10,000 components, but 2 to 3 times slower for 100,000 when all of each is read and written       |
| D4  | A component is shared only within one ComponentStore, and a copy stays in that of the original | The place of a component belongs to one ComponentStore, and so do the readers for whom it waits before it goes. Whoever needs the thing elsewhere clones it                                                | To share between two of them. When the first one ends, the component is gone for the other. Or the first one has to stay, and a scene that is over is still in memory                                                                                      |
| D5  | Who has what is a list in the ComponentStore, and composition writes it                        | It ensures [COMP_11](README.md#decisions). Only composition sees every component come, go, be shared and be exchanged, so nobody else can forget it. The ComponentStore is what all of them have in common | That each component remembers its thing. It can belong to two at once, a thing can move, and each component would have to be written with care for it. Or to go over the ComponentTable alone: it has the lamps, and not the things                        |

## Limits

| What                                            | How much                                                                                                                           | What it forces                                                                                                  |
| ----------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------- |
| To go over 100,000 components with their things | 0.8 ns for each, if one number is read. If all of it is read and written: 7 ns in a ComponentTable, 18 ns with memory of their own | Transforms are in a ComponentTable                                                                              |
| A row in the list of a type                     | 28 bytes                                                                                                                           | Only types that somebody goes over are listed                                                                   |
| Component types in a process                    | Any number                                                                                                                         | The list of pooled types, which ends at 255, is only needed for ResourceTables whose handles leave their module |

Measured with a prototype on 16 cores of x64.

## Proof

| #   | Shows                        | Given, when, then                                                                                                                                                                                                                                                                                         | How                       |
| --- | ---------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------- |
| P1  | [S6](README.md#what-happens) | Given two scenes with lights, when one goes over its lights, then each is seen once, with the handle of its node, and none of the other scene. Given two things share a component, then it is seen with each. Given things come, go and are cloned, then the list has the same as a walk over all of them | Unit test in Scene        |
| P2  | S1                           | Given two scenes with components of the same types, when one ends, then all its components are destroyed and its memory is given back, and those of the other are as before                                                                                                                               | Unit test in Scene        |
| P3  | S2                           | Given a ComponentStore that belongs to one thread, when another one removes a component, then a debug build stops. When workers only find components, it does not                                                                                                                                         | Death test, and unit test |

## Reference

```cpp
class ComponentStore {
  template <typename T> auto TableOf() -> ComponentTable<T>&;
  auto Readers() -> ReadingDomain&;
  template <typename T>
  auto ForEach(const ReadingScope& scope, auto&& visit) const -> void;
  auto BelongsTo(std::thread::id thread) -> void;   // who may change it
};
```

`ForEach` calls its function with the thing number and the component.
