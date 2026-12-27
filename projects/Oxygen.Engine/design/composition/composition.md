# The Composition

- **Purpose:** How a thing takes, finds, exchanges, shares and clones its
  components, from any thread.
- **Status:** Built
- **Reviewed:** 2026-12-24

[Why](#why) · [What happens](#what-happens) · [Design](#design) ·
[Decisions](#decisions) · [Limits](#limits) · [Proof](#proof) ·
[Reference](#reference)

A Composition is one thing that is made of components. This is what
[composition](README.md) means for it. Where components are kept, and who has
which, is with [the ComponentStore](component-store.md). A component is asked
for by [its type](../type-system/README.md). All of this is in the module
Composition.

Nodes are compositions, and so are textures, buffers, lists of commands,
surfaces, windows and input events. There are hundreds of thousands of some, and
others live for a microsecond.

## Why

A crane is never finished. At the change of shifts, the night operator takes
over from the day operator, while the control room looks who is on the crane.
Its place is exchanged, while a camera hangs on it. And somebody wants ten more
cranes like it.

Each time, two things must not happen. Nobody may be left with half an operator,
or with a pointer to one who has gone. And when something cannot be done, the
crane has to be as it was, and the programmer has to know why.

## What happens

These add to [the situations of the whole](README.md#what-happens):

| #   | Situation                                                                                      | What the programmer does and gets                                                                                        |
| --- | ---------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------ |
| S1  | The night operator takes over a crane from the day operator, while a worker looks who is on it | The worker gets the old operator component, none, or the new one. Never half of each                                     |
| S2  | A node has a camera with perspective, and somebody adds one without                            | The node refuses it, although it is a component of another type. They can replace the first one                          |
| S3  | A lamp cannot be made, because its settings are wrong                                          | The constructor of the component throws, and the exception comes out. The crane is as it was                             |
| S4  | The mouse moves a thousand times in a second, and several listeners hear of it                 | Each movement has three components. It is made, copied for the listeners and thrown away in less than a microsecond      |
| S5  | A lamp wants to know the shape of the crane as soon as it is made                              | The constructor of the light component can ask the crane for its other components. It may even add one                   |
| S6  | A crane with its operator is to be cloned, and there is only one of this operator              | They get an error with the name of the component, and no half crane                                                      |
| S7  | The town wants a crane like the one in the harbour                                             | They clone it into the town. It stays there when the harbour ends                                                        |
| S8  | Two services share their settings, and one of them gets others                                 | They replace the settings component of this service. The other one keeps the old settings                                |
| S9  | Somebody wants to give the lamp of the crane to a second thing                                 | It is refused, because the lamp needs the place of the crane, and the second thing has another one. The error names both |
| S10 | A crane does not do what it should, and somebody wants to know what it is made of              | They print it, or write it into the log: all components, and what each needs                                             |

## Design

| What                                                    | It decides                                                                                                                                                  | It refuses to                                                                   |
| ------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------- |
| [Composition](#to-find-a-component)                     | Which components a thing has and shares, what they need, and that they hear of an exchange. It asks [the thing](#what-the-thing-decides) before each change | Remove what another component needs, or share a component without what it needs |
| [Type description](#what-composition-needs-from-a-type) | How a component of a type is destroyed and cloned                                                                                                           | Know the C++ class                                                              |

### What the thing decides

That a thing decides about its components is [COMP_8](README.md#decisions). In
C++, its class does it in two ways:

- **`protected`.** To ask is open to all. To add, remove, replace and share is
  `protected`, so it is for the class, until it opens it. A key press opens
  nothing ([S9](README.md#what-happens)). A node opens all of it. The
  environment of a scene opens functions of its own, which take only systems of
  the environment.
- **A virtual question.** Before a component comes, goes or is exchanged, the
  composition asks its thing: `Allows(change)`. The thing gets what is to happen
  and to which type, and says yes or no. Unless a class says otherwise, the
  answer is yes.

A node says no when its transform is to be removed
([S8](README.md#what-happens)), and when a second camera is to come, whatever
its type (S2). So it can open everything to others, and is still sure of what it
promises.

What the composition promises:

- It asks before anything is changed. If the thing says no, all is as it was,
  and the error names the class and the component.
- It asks once more when a component that was made goes into the thing. Two
  threads that each bring a camera are both asked for, and the second one is
  refused.
- It does not ask when it finds a component, and not when the thing ends.
- `Allows` may look at what the thing has. It must not change it.

A class below another one asks the one above too, and can only add to what that
one refuses. While a thing is being made, C++ asks the class whose constructor
runs, and not those below it.

### To find a component

Each composition has a short list of entries. An entry has a type number and a
pointer to the component. To find a component is to go through the list, which
has four to eight entries for a node.

**An entry keeps its type for as long as the composition lives.** When a
component is removed, its pointer is taken away and the entry stays. When one of
the same type comes later, it gets this entry. So a thread that has found the
entry for "operator" gets an operator or nothing, whatever others do meanwhile
(S1). It needs no lock for this.

```mermaid
flowchart LR
  node["Node: crane"] --> place["Entry:<br/>transform"]
  node --> light["Entry:<br/>light"]
  node --> script["Entry: script,<br/>empty"]
  place --> transforms["ComponentTable<br/>of transforms"]
  light --> lights["ComponentTable<br/>of lights"]
```

- **To find** a component, or to ask whether there is one, takes no lock and can
  be done from any thread. `HasComponent` answers yes or no, and `FindComponent`
  gives nothing when there is none. `GetComponent` is for a component that must
  be there. If it is not, it throws an error that names the type
  ([S5](README.md#what-happens)).
- **A thing can show what it is made of**: its components with their names, and
  what each of them needs (S10).

### To add, remove and replace

- **To add** a component makes it, lets it know what it needs, and only then
  lets others find it. A second one of the same type is refused, and one whose
  needs are not there too. If anything fails, the composition is as it was (S3).
  The constructor runs without a lock, so it may ask the composition, or add to
  it (S5). What it needs is checked before it runs, and once more after.
- **To remove** a component is refused while another one needs it
  ([S7](README.md#what-happens)), and when the thing does not allow it
  ([S8](README.md#what-happens)).
- **To replace** a component is the same as to remove one and to add another,
  with everything that is checked then. Others see the old one, none or the new
  one. There is one exception: a component that is needed can be replaced by one
  of the same type ([S13](README.md#what-happens)). Those that need it are told,
  and this is a write into them, like any other. So the exchange waits until
  nobody has locked access to them. Meanwhile it has no lock, so whoever it
  waits for may still ask the thing, and even change it. If one of them is
  shared with another composition, the exchange is refused, since it would look
  into the wrong thing there.
- **The end** destroys those that need others first.

Two threads that add or remove in the same composition do so one after the
other.

A component may keep a plain pointer to another one that it needs. The other one
does not move, cannot be removed before, and is never exchanged without a word.

### To share one component

`service.ShareComponent<Settings>(other)` gives the service the settings of the
other one. It makes nothing, moves nothing, and calls no constructor. From then
on both have the same component, and neither has more right to it.

What it promises:

- **It is refused** when the other thing has no such component, or this one has
  one already.
- **It is refused when what the component needs is not shared too** (S9). The
  component keeps pointers to what it needs. In the second thing they would lead
  to something that this thing does not have, and that can go without a word. So
  whoever shares begins with what is needed: first the place, then the lamp.
- **It is refused between two ComponentStores**, as a copy is.
- If it is refused, both things are as they were.
- **Each thing goes on for itself.** To remove or replace the component in one
  of them changes nothing for the others (S8). What a component needs cannot be
  replaced in one thing while the component is shared.
- The component is destroyed when the last thing lets go of it, and nobody looks
  at it any more.

To share does not make it safe to write from two threads. For that,
[the same holds](resource-table.md#three-ways-to-an-item) as for a component
that one thing has. Nobody can ask a component who has it, since it does not
know. For a type that is listed, the ComponentStore can say it.

### To copy and to clone

- **A copy has the same components**, and is always in the ComponentStore of the
  original. The components go when the last thing that has them goes
  ([S11](README.md#what-happens)).
- **A clone has its own components**, and each of them uses those of the clone,
  not those of the original ([S12](README.md#what-happens)). It can be made in
  another ComponentStore (S7).
- A class says whether its things can be copied or cloned. For a clone, each
  component type has to allow it too. If one does not, the clone is refused, the
  error names it, and nothing is left behind (S6).
- Nobody may change a composition while it is copied or cloned, and nobody may
  use it at all while it is moved, assigned to or destroyed.

### How long a reference is good

`GetComponent` gives a plain reference. **It is good until this component is
removed or replaced.** So the only question is who can do that meanwhile:

| Who asks                           | Can the component go away meanwhile?                                                                                 | What they use                                                                                                           |
| ---------------------------------- | -------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------- |
| The thread that changes the thing  | Only if it does so itself                                                                                            | `GetComponent`                                                                                                          |
| A worker, for this frame           | No: [the frame waits](../engine/execution-model.md#work-for-this-frame) for the worker, and nobody changes the world | `GetComponent`                                                                                                          |
| Work that goes on over many frames | Yes                                                                                                                  | [Hold the thing](resource-table.md#three-ways-to-an-item), or keep its handle. Ask it for the component again each time |
| Any other thread                   | Yes                                                                                                                  | A reading scope, or locked access                                                                                       |

The first two are nearly all uses, and they rest on one rule: only one thread
changes the world. A debug build checks it
[where a component comes or goes](component-store.md#who-may-change-it). To find
components costs nothing more.

### To write a component

A component is a class below `Component`, with one line for what it is and one
for what it needs:

```cpp
class Lamp final : public Component {
  OXYGEN_COMPONENT(Lamp)
  OXYGEN_COMPONENT_REQUIRES(Transform)
public:
  explicit Lamp(float strength);

protected:
  // Told when it comes into a thing, and when its transform is replaced.
  auto UpdateDependencies(
    const std::function<Component&(TypeId)>& get_component) noexcept
    -> void override;
};
```

- **`OXYGEN_COMPONENT`** gives it
  [a type](../type-system/oxygen-typed.md#what-it-puts-into-a-class), by which
  things are asked for it, and lets a composition make it. Nobody else has to be
  able to.
- **`OXYGEN_COMPONENT_REQUIRES`** names all components that it needs. A
  component that needs nothing leaves the line out. This is all that has to be
  done for [COMP_6](README.md#decisions): the composition checks the rest.
- **`UpdateDependencies`** is where it gets a pointer to what it needs, and can
  keep it. It is not asked for anything else there.

### What composition needs from a type

Composition finds a component by its [type number](../type-system/README.md).
The number also leads to the ComponentTable, and to the **type description**:
how large a component is, how one is destroyed, how one is cloned, and what it
needs. The module that defines the component type gives it once.

So a composition can destroy and clone components of a DLL that it has never
seen. The module of a type has to stay loaded while there are components of it.

### Walk through: the shift changes while others look

It works (S1). The main thread puts the night operator on the crane. A worker
looks who is on it, for the control room.

```mermaid
sequenceDiagram
  participant W as Worker
  participant C as Crane
  participant M as Main thread
  W->>C: 1. open a scope
  W->>C: 2. which operator?
  C-->>W: the day operator
  M->>C: 3. make the night one
  M->>C: 4. exchange them
  W->>C: 5. close the scope
  M->>C: 6. collect
```

| Step | What happens                                                                                                                                        |
| ---- | --------------------------------------------------------------------------------------------------------------------------------------------------- |
| 1    | The worker opens a scope in the readers of the scene                                                                                                |
| 2    | It goes through the entries of the crane, finds the one for operators, and gets a pointer to the day operator                                       |
| 3    | The main thread makes the night operator. Nobody finds them yet                                                                                     |
| 4    | It takes the pointer to the day operator out of the entry, puts in the night operator, and lets go of the day operator. The worker still reads them |
| 5    | The worker has finished with the day operator                                                                                                       |
| 6    | The day operator is destroyed on the main thread. Whoever asks next gets the night operator                                                         |

**When it fails ([S7](README.md#what-happens)).** The main thread wants to take
the transform away from the crane. The lamp needs it. Nothing is changed, and
the error names both types.

## Decisions

These add to [those of the whole](README.md#decisions):

| #   | Decision                                                                               | Why                                                                                                                                                                                                                                          | Rejected                                                                                                                                                                                                                                     |
| --- | -------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | Entries in a short list, and no map                                                    | A thing has few components. The list is inside the thing, and to go through it is all there is to finding                                                                                                                                    | A map for each thing. It takes several pieces of memory for each node                                                                                                                                                                        |
| D2  | An entry keeps its type                                                                | A thread can never take one type for another, and no lock is needed for it. Few things change their types often                                                                                                                              | Use entries again for other types, with a count of changes that each reader has to compare                                                                                                                                                   |
| D3  | `GetComponent` gives a reference, and a debug build checks who changes the store       | One thread changes the world, by the design of the engine. So the reference is good on this thread, and on all workers of the frame                                                                                                          | Only functions with a lock: 19 ns instead of 2 for each use, against something that the engine does not do. Or a check in `GetComponent`: it would stop workers that do nothing wrong                                                        |
| D4  | Whoever needs a component is told when it is exchanged                                 | To exchange a transform and keep the camera is what replacing is for. Without it, one removes and adds everything that hangs on it                                                                                                           | Refuse it. Safe, but then only what nobody needs can be replaced. Or say nothing: they keep a pointer to what is gone                                                                                                                        |
| D5  | To share a component does not share what it needs along with it                        | Whoever wants the lamp may not know that they would get the place too, and that both things would then be in one place. The error tells them                                                                                                 | To share all that is needed without a word. Things change that nobody has touched. Or to give the component what the second thing has instead: it is the same component, and can point only to one place                                     |
| D6  | The composition asks its thing with one virtual function before each change            | It is C++ as everybody knows it. It costs one or two calls when something changes, which is rare, and nothing when a component is found. One function can say all that a thing may want: what is always there, and what does not go together | `protected` alone. Whoever opens one function opens it for all types. Or virtual functions to add and to remove: they are templates, and C++ has no virtual ones. Or a list of what is always there: it cannot say what does not go together |
| D7  | A thing can be held, and a component alone cannot                                      | A thing keeps its components and all that they need together. Memory that others may still look at is given back later, as everywhere in Oxygen, and that needs no hold                                                                      | To hold one component. The lamp would stay, and the place that it points to would go. Or to hold with it all that it needs: more to keep in order, for something that nobody has asked for                                                   |
| D8  | An exchange takes the locks of all whom it will tell first, and then that of the thing | Whoever has locked access to a lamp may go on to the crane. If the exchange goes the same way, nobody can wait for each other in a circle. It never waits for one lock while it has another                                                  | To take the lock of the thing first. Then both can wait for ever. Or to write without a lock: whoever reads the lamp sees its place change. Or to make only the pointer safe: a shape also works out its bounds when it is told              |

## Limits

| What                                   | How much                                                      | What it forces                                                                                                                                           |
| -------------------------------------- | ------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Components of a thing                  | Any number. Built for up to 20                                | Entries in blocks of six that are linked, never moved                                                                                                    |
| To find a component, one thread        | 270 million a second on a node                                | The pointer is in the entry                                                                                                                              |
| The same, with 16 threads              | 2,400 million a second                                        | No lock on this way                                                                                                                                      |
| Memory of a node with 4 components     | 616 bytes                                                     | Entries are inside the thing                                                                                                                             |
| An input event with 3 components       | 355 ns to make, read and destroy. A copy 104 ns               | Components with their own memory use the same entries                                                                                                    |
| An object that has only a name         | 280 bytes in 2 pieces of memory. To find the name takes 2 ns  | The same                                                                                                                                                 |
| An object with 2 components of its own | 400 bytes in 3 pieces of memory. To find one takes 5 to 10 ns | The same                                                                                                                                                 |
| The object itself                      | 304 bytes                                                     | Accepted: the pieces of memory around it go away. An entry has 40 bytes: the type, the pointer, the type description, the place, and the row in the list |

Measured on 16 cores of x64, in a release build, with other programs running:
100,000 nodes in any order, and events with three small components. The two rows
about an object like a texture are from a prototype.

## Proof

| #   | Shows                                | Given, when, then                                                                                                                                                                                                                                          | How                                                     |
| --- | ------------------------------------ | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------- |
| P1  | [S1](README.md#what-happens)         | Given a thing that lacks a component, when it gets one, then to ask for all things that have it gives this thing too. When the component is removed, then it does not                                                                                      | Unit test in Scene                                      |
| P2  | [S2](README.md#what-happens)         | Given a class of its own, with members and a virtual function, when it takes a component, then the component is found, and the class works as before                                                                                                       | Unit test                                               |
| P3  | [S3](README.md#what-happens)         | Given a component that does work and needs another one, when both are added, then it can use the other. When the thing ends, then it is destroyed first                                                                                                    | Unit test                                               |
| P4  | [S4](README.md#what-happens)         | Given a class that takes a component, and one below it that adds another which needs the first, when it is used as its base, then the first is found. When it ends, then the one that was added goes first                                                 | Unit test                                               |
| P5  | [S5](README.md#what-happens)         | Given a thing that lacks a component, when it is asked, then `HasComponent` says no, `FindComponent` gives nothing, and `GetComponent` throws an error with the name of the type                                                                           | Unit test                                               |
| P6  | [S7](README.md#what-happens)         | Given a light that needs the transform, when the transform is removed, then an error names both, and both are still there                                                                                                                                  | Unit test                                               |
| P7  | [S8](README.md#what-happens)         | Given a class that refuses to lose a component which no other one needs, when this is removed, then an error names the class and the component, and it is still there. When it is replaced, then the new one is found. The same holds for a class below it | Unit test                                               |
| P8  | [S9](README.md#what-happens)         | Given a class that opens nothing, when others ask it for a component, then they get it. To add one does not compile                                                                                                                                        | A check when compiling, and a unit test                 |
| P9  | [S10](README.md#what-happens)        | Given two things of different classes, when one is given the component of the other, then both find the same one. When one of them ends, then the other still has it, and it is destroyed once, after the second                                           | Unit test, for components in tables and with own memory |
| P10 | [S11](README.md#what-happens)        | Given a copy that shares its components, when the original ends, then the copy still has them, and they are destroyed once, after the copy                                                                                                                 | Unit test, for components in tables and with own memory |
| P11 | [S12](README.md#what-happens)        | Given a thing with two components, one needing the other, when it is cloned, then the clone's use each other and not those of the first. When a component of the clone is changed, then the original is as before                                          | Unit test, for each component type that can be cloned   |
| P12 | [S13](README.md#what-happens)        | Given a camera that needs the transform, when the transform is replaced, then the camera uses the new one. Given a thing whose component needs the replaced one, and shares it with a copy, then it is refused, and nothing has changed                    | Unit test.                                              |
| P13 | S1                                   | Given threads that find a component on shared things, when others add, remove and replace it, then each finds a whole one or none                                                                                                                          | Stress test, also under detectors for races and memory  |
| P14 | S2                                   | Given a class that refuses a second component of a kind, when two threads each add one of another type, then one of them gets an error, and the thing has one                                                                                              | Unit test, and a stress test                            |
| P15 | S3                                   | Given a component whose constructor throws, when it is added, then the composition has the same components as before                                                                                                                                       | Unit test                                               |
| P16 | S4                                   | Given an input event with three components, when it is made, copied twice, read and destroyed, then this takes less than a microsecond, and each component is destroyed once                                                                               | Unit test, and a benchmark for the time                 |
| P17 | S5                                   | Given a component whose constructor asks for another one and adds a third, when it is added, then the call returns, and all three are there                                                                                                                | Unit test, with a time limit                            |
| P18 | S6                                   | Given a thing with a component that cannot be cloned, when it is cloned, then an error names the component, and there are as many components as before                                                                                                     | Unit test                                               |
| P19 | S7                                   | Given a clone in another ComponentStore, when the first one ends, then the clone still has all its components, and is in the lists of its own store only                                                                                                   | Unit test                                               |
| P20 | S8                                   | Given a shared component, when one thing replaces it, then the other still finds the old one                                                                                                                                                               | Unit test                                               |
| P21 | S9                                   | Given a component that needs another one, when it is shared with a thing that lacks this one or has a different one, then an error names both, and nothing has changed. When what it needs is shared first, then it works                                  | Unit test                                               |
| P22 | S10                                  | Given a thing with three components, when it is printed, then each is there with its name and what it needs                                                                                                                                                | Unit test                                               |
| P23 | [S1](resource-table.md#what-happens) | Given a camera on a node, when other nodes are removed and added and the node is moved, then the camera works out points on the screen from its own place                                                                                                  | Unit test in Scene                                      |

Components from two DLLs in one composition are cloned and destroyed in an
integration test, since that is where types are most easily confused.

## Reference

```cpp
class Composition {
public:                                      // for everybody
  template <typename T> auto HasComponent() const -> bool;
  template <typename T> auto GetComponent() const -> T&;
  template <typename T>
  auto FindComponent(const ReadingScope& scope) const -> T*;
  template <typename T> auto ReadComponent(auto&& use) const -> bool;
  template <typename T> auto WriteComponent(auto&& use) -> bool;

protected:                                   // for the class, which can open it
  explicit Composition(ComponentStore& store = ComponentStore::OfProcess(),
    ThingNumber thing = {});
  Composition(const Composition& other);     // a copy: the same components

  template <typename T> auto AddComponent(auto&&... args) -> T&;
  template <typename Old, typename New = Old>
  auto ReplaceComponent(auto&&... args) -> New&;
  template <typename T> auto RemoveComponent() -> void;
  template <typename T> auto ShareComponent(const Composition& from) -> T&;

  virtual auto Allows(const ComponentChange& change) const -> bool;  // yes
};

struct ComponentChange {
  std::optional<TypeId> comes;               // what is added, or put in
  std::optional<TypeId> goes;                // what is removed, or replaced
};

class SceneNodeImpl : public Composition {
  OXYGEN_TYPED(SceneNodeImpl)
public:
  using Composition::AddComponent;
  using Composition::RemoveComponent;
  using Composition::ReplaceComponent;

protected:
  auto Allows(const ComponentChange& change) const -> bool override;
};

// For a class that allows it: a clone, with components of its own.
auto CloneInto(ComponentStore& store, ThingNumber thing) const
  -> std::unique_ptr<Derived>;
```
