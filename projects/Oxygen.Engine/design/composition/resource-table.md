# The ResourceTable

- **Purpose:** How items get a place that never changes, and how threads find,
  read and remove them at the same time.
- **Status:** Built
- **Reviewed:** 2026-12-24

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Proof](#proof) · [Reference](#reference)

A ResourceTable keeps many things of one kind: the nodes of a scene, what
connects them with the physics, or the components of one type.
[Composition](README.md) stands on it. The ResourceTable and its readers are in
the module Base, and know nothing of components. On this page, "table" means a
ResourceTable.

## Why

A crane has a lamp, and the lamp has to follow the hook. So the programmer
remembers where the place of the hook is kept, and reads it in each frame. It
works for a week. Then a ship leaves the harbour, and the lamp follows a crate
on the quay.

Nothing was wrong with the crane. When the ship left, its things were taken out,
and others were moved into the gaps. What the programmer had remembered now
belonged to somebody else. There is no message, since the crate has a place too.

The next one wants to know which of ten thousand crates are in view, and lets
eight threads look. The threads ask for one crate after the other, and each
question waits for the others. Eight threads are slower than one. And while they
look, the main thread wants to take a ship out. May it? Who still looks at its
crates?

Both need the same: a table that can be trusted while others change it.

## What happens

| #   | Situation                                                                                    | What the programmer does and gets                                                                                   |
| --- | -------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------- |
| S1  | The lamp remembers the place of the hook, and a ship leaves                                  | The pointer stays good for as long as the hook exists                                                               |
| S2  | Five hundred cars arrive in one frame                                                        | They are added. What was there does not move, and no single car takes much longer than another                      |
| S3  | Eight threads look at all crates, and the main thread removes a ship                         | Each thread sees whole crates. It may or may not see those of the ship. None disappears while somebody looks at it  |
| S4  | A task finds a crate, waits for the disk, and goes on with the crate                         | It holds the crate while it waits. If the crate is removed meanwhile, nobody finds it any more, but the task has it |
| S5  | Two threads change the colour of the same crate                                              | With locked access, one after the other                                                                             |
| S6  | A script has kept the handle of a crate that was removed long ago                            | It finds nothing, however often the place was used since                                                            |
| S7  | A handle from the harbour is used in the town by mistake                                     | It finds nothing                                                                                                    |
| S8  | A list shows all crates by their names                                                       | They get a sorted list, or a sorted table. Each has its [price](#an-order-and-its-price)                            |
| S9  | A tool looks at all crates, and forgets to say that it has finished                          | Memory of what is removed is not given back. The log says so, and who began                                         |
| S10 | Somebody is changing a crate, and in the middle of it asks for another one of the same table | With locked access, a debug build stops and says where. A release build could wait for ever                         |

## The idea

**An item never moves once it has its place, and its place is not used again
while somebody could still look at it.**

- A pointer is good for as long as the item exists. Nobody has to know when a
  table grows (S1, S2).
- To find something, nothing has to be locked: what a handle leads to can
  disappear, but never turn into something else (S3, S6).
- A removed item leaves a hole. The next new one fills it.

## Terms

- **Item**: one thing in a table: a node, a transform, a light.
- **Place**: where an item lies. It has a number, and keeps its address for
  ever.
- **Table**: all items of one kind, in chunks.
- **Chunk**: 512 places next to each other in memory.
- **Use count**: how often a place was used.
- **Handle**: the number of a place, its use count and the number of the table.
  It can be copied, stored and compared. It never keeps an item alive.
- **Live**: an item is live from the end of its constructor until it is removed.
  Only live items are found.
- **Reading scope**: the time in which somebody reads without a lock. What was
  live at its beginning is not destroyed before its end.
- **To hold**: to keep one item from being destroyed, for any time.
- **Owner**: whoever has a share in an item. Most items have one owner. The item
  is removed when the last one lets go.

The life of a place:

```mermaid
stateDiagram-v2
  [*] --> Empty
  Empty --> Live: item is made
  Live --> Removed: last owner lets go
  Removed --> Empty: nobody reads,<br/>item destroyed
  Removed --> Retired: same, and use<br/>count is full
  Retired --> [*]
```

## Design

| What                | It decides                                              | It refuses to                                             |
| ------------------- | ------------------------------------------------------- | --------------------------------------------------------- |
| [Readers](#readers) | When nobody can look at a removed item any more         | Know what the item is                                     |
| [Table](#the-table) | Where an item lies, and whether a handle is still right | Move an item, or give out a place whose use count is full |

**Everything can be called from any thread**, except what has "exclusive" in its
name, and the end of a table.

### Readers

They answer one question: can anybody still look at what was removed?

It keeps a clock and a list of open reading scopes, each with the time at which
it was opened. A removed item gets the time of its removal. It can be destroyed
when no scope is open that is as old as that.

What it promises:

- To open a scope and to close it never waits for anybody.
- What was live when a scope was opened is not destroyed before the scope is
  closed.
- A scope belongs to whoever has it, and not to a thread. It can be opened on
  one thread and closed on another, as when work is begun on the main thread and
  finished by a worker.
- **Destructors run only on a thread that removes, or that calls `Collect`.**
  Never on one that only reads. Such a thread can destroy whatever waits in the
  same group of readers. So items that must end on a certain thread, as some of
  a window do, have a group of readers of their own, and are removed and
  collected on that thread. For components, that is a ComponentStore of their
  own.
- If nobody reads and nobody holds it, the item is destroyed before the call
  that removed it returns. If the last hold ends later, the item goes with the
  next removal or `Collect`.
- When 10,000 removed items wait, it is logged once, with the name that the
  oldest open scope was given (S9).

A table is given its group of readers when it is made. Several tables can have
the same group. Then one scope is good for all of them, and holds up the memory
of all of them. Tables that are looked at together belong in one group, and
others do not. A [ComponentStore](component-store.md#the-componentstore) has one
for everything in it. Whoever uses a table alone, as the physics does, gives it
one of its own.

### The table

A table has chunks of 512 places. A hundred thousand items are in 196 chunks.
The number of a place says in which chunk it is, and where in it, by a shift and
a mask.

```mermaid
flowchart LR
  handle["Handle"] -->|number of the place| directory["Directory<br/>of chunks"]
  directory --> chunk["Chunk"]
  handle -->|compared with| state["Use count<br/>of the place"]
  chunk --> state
  chunk --> item["Item"]
```

The directory never moves either, so a thread can use it while another adds a
chunk. Beside the items, a chunk has one bit for each place that says whether it
is live. A loop looks at 64 bits at once, and so passes over holes without
looking at them.

What it promises:

- **Adding** gives a handle. The place is taken first, the item is made, and
  only then can it be found. If its constructor throws, the place is given back,
  and nothing has changed ([S3](composition.md#what-happens)). Whoever makes the
  item can be told its handle before.
- **Constructors and destructors run without a lock of the table**, so they may
  use it ([S5](composition.md#what-happens)).
- **Finding** compares the whole handle: the kind of item, the number of the
  table, the use count. If one is wrong, it finds nothing (S6, S7).
- **An item keeps its address** until it is destroyed (S1, S2).
- **Removing** takes away one owner. With the last one, the handle finds nothing
  from this moment. If two threads remove the last share, one of them is told
  that there was nothing to remove. An item that wants to know of it is told at
  this moment, and not only when it is destroyed.
- **A loop** passes over every item that was live from its beginning to its end,
  once. An item that was added or removed meanwhile may be passed over or not
  (S3). The order is that of the places, which says nothing about age.
- **A chunk** without items gives back the memory of its items.
- **The end of a table** destroys all items. By then nobody may use it, hold an
  item of it or have a loop over it. A debug build checks this. If another
  thread is just destroying one of its items, the end waits until it has
  finished.

### Three ways to an item

They go from safe to fast. Two of them need care, and say so:

| Way           | What is safe                                         | What the caller sees to                       |
| ------------- | ---------------------------------------------------- | --------------------------------------------- |
| **Locked**    | Finding, the life of the item, and what is inside it | Not to ask the same table for a lock again    |
| **Reading**   | Finding, and the life of the item                    | Who writes into it                            |
| **Exclusive** | Nothing                                              | That no other thread uses the table meanwhile |

**Locked** is for whoever changes something that others use too. `Read` and
`Write` take a function and call it with the item. While somebody writes, nobody
else is inside the same chunk with locked access; several can read (S5). They
answer `false` when the item has gone. The function must not ask the same table
for a lock again, since two threads could wait for each other. A debug build
stops there and names both (S10).

**Reading** is for whoever finds a lot. It opens one scope, finds as many items
as it likes, and closes it. Nothing is locked. Who may write into an item has to
be agreed between those who use it, for example by the
[phases of a frame](../engine/execution-model.md).

A scope is for work, and not for waiting. As long as it is open, nothing that is
removed gives back its memory, in all tables of the same readers. Whoever waits
for a file, or for the next frame, **holds** the one item that they need (S4).
Holding costs a little more, and holds up nothing else.

**Exclusive** is for whoever knows that they are alone: a loader that fills a
scene which nobody has seen, or a test. It checks the handle and nothing else. A
debug build notices when somebody else is in the table at the same time.

### An order, and its price

Places have no order. If somebody needs one, there are two ways (S8):

| Way                | What happens                                                                                 | What it costs, for 100,000 transforms                                    | When                                                             |
| ------------------ | -------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------ | ---------------------------------------------------------------- |
| **A sorted list**  | One gets the handles in the order. Nothing moves                                             | 8 ms to make, 0.8 MB. A loop takes 0.4 ms instead of 0.06                | For most: a list that is shown, a file that is written           |
| **A sorted table** | All items move into a new table. One must be alone. **Every old handle and pointer is dead** | 40 ms. A loop is then as fast as before. One gets a list from old to new | When it is made once and gone over very often: after a map loads |

A list is as old as the moment it was made. What was removed since then is not
found, and what was added is not in it.

### Walk through: threads look, and a ship leaves

It works (S3). The renderer asks which crates are in view.

```mermaid
sequenceDiagram
  participant W as Worker
  participant T as Table, readers
  participant M as Main thread
  W->>T: 1. open a scope
  W->>T: 2. go over the crates
  M->>T: 3. remove a crate
  T-->>M: 4. gone, still in memory
  W->>T: 5. close the scope
  M->>T: 6. collect
  Note over M: 7. the destructor<br/>runs
```

| Step | What happens                                                                                                                 |
| ---- | ---------------------------------------------------------------------------------------------------------------------------- |
| 1    | The worker opens a scope. From now on, nothing that it could find is destroyed                                               |
| 2    | It looks at the bits of a chunk, and then at the items                                                                       |
| 3    | The main thread removes a crate of the ship. Its handle finds nothing from now on, and its bit is taken away                 |
| 4    | The scope of the worker is older than the removal. So the crate stays in memory, and the main thread goes on without waiting |
| 5    | The worker has finished. If it was at this crate, it has seen a whole crate                                                  |
| 6    | The main thread collects. The scene does this once in each frame, and each removal does it too                               |
| 7    | The destructor runs on the main thread, and the place is empty. Its use count is one higher, so no old handle fits it        |

**When it fails (S9).** A tool opens a scope, and waits in it for the user.
Ships come and go, and each removed crate stays in memory. Nothing wrong is
shown, and no thread stands still. After 10,000 removed items, the log names the
tool. When its scope is closed, the next removal destroys them all.

## Decisions

What is decided [for components](README.md#decisions) in
[COMP_5](README.md#decisions) holds here for all items, whatever they are: they
do not move. The rest follows from it:

| #   | Decision                                                                          | Why                                                                                                                            | Rejected                                                                                                                                                                                                                   |
| --- | --------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------ | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | One layout for all tables                                                         | Whoever uses a table knows what holds, whatever is in it                                                                       | Choose for each type, as EnTT does. A pointer would be good or not depending on a line in another file                                                                                                                     |
| D2  | Finding takes no lock, adding and removing take one                               | Finding is by far the most frequent, and must get faster with more threads. Adding is rare and short                           | A lock that readers share: 16 threads together find a fifth of what one does alone. Or no lock at all: adding would become hard to prove right, for little                                                                 |
| D3  | Safe for threads is the default, and "exclusive" is a word that has to be written | A mistake then costs time, and not a wrong picture once a week                                                                 | A table that is only for one thread, or two kinds of tables. The first caller on another thread would be a bug that nobody sees                                                                                            |
| D4  | A removed item waits for its readers                                              | It is the only way that a reader needs no lock and still never sees an item disappear                                          | Count the readers of each item. Every look would write into memory that all threads share                                                                                                                                  |
| D5  | We write the bookkeeping of readers ourselves                                     | It is small. The standard has `std::rcu` and `std::hazard_pointer` in C++26, but the library of our compiler has neither yet   | Wait for them. Or use [Nexus](../../src/Oxygen/Nexus/Docs/slot-retirement.md), which knows the same states for places on the graphics card: it takes a lock for each question, and stands above the modules that need this |
| D6  | A place is retired when its use count is full                                     | An old handle must never find something else. It costs 12 bytes after 4,096 uses                                               | A larger count. It only happens later. Or let the count start again. Then an old handle finds what is there now                                                                                                            |
| D7  | An order is something one asks for                                                | Most loops need none. Who needs one says which, and pays for it                                                                | Keep every table in an order. Each new item would cost all of them                                                                                                                                                         |
| D8  | Our own table, and not `std::hive`                                                | It has the same layout, but no handles, and nothing for threads                                                                | Build on it. What is missing is the larger part                                                                                                                                                                            |
| D9  | The lowest empty place is taken first                                             | The front chunks stay full and the last ones become empty. So loops stay fast, and memory comes back                           | The place that is empty for the longest time. It spreads the uses, which D6 makes unnecessary                                                                                                                              |
| D10 | The lock for what is inside belongs to a chunk                                    | It takes 8 bytes for up to 512 items, and threads that write to different chunks do not wait                                   | One for each item: 800 KB for 100,000. Or one for the table: all who write wait for each other                                                                                                                             |
| D11 | A scope is an object that is handed on, and not a thread's                        | Work that is begun on one thread is finished on another, and its scope goes with it                                            | Remember it for each thread, which is what most libraries do                                                                                                                                                               |
| D12 | Finding needs an open scope as an argument                                        | It cannot be forgotten: without one it does not compile. A debug build also checks that it is one of the readers of this table | Open one in each call. The item could be destroyed before the caller looks at it                                                                                                                                           |
| D13 | All chunks have 512 places                                                        | A find is a shift and a mask. Tables are made for scenes with tens of thousands of nodes                                       | Small chunks first. It saves 84 KB in a table of three items, and finds took up to 45 % longer in every other                                                                                                              |

To let items stay, or to pack them, are both described in
[the article](https://bitsquid.blogspot.com/2011/09/managing-decoupling-part-4-id-lookup.html)
that the header of `ResourceTable` names as its source: "array with holes",
which this is, and "packed array".
[Godot](https://github.com/godotengine/godot/blob/master/core/templates/rid_owner.h)
keeps the resources of its servers in chunks that never move, with safety for
threads as a choice.

## Limits

| What                    | How much                                                            | What it forces                                                                                              |
| ----------------------- | ------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------- |
| Items in a table        | Up to 4 billion. Built for some 500,000                             | Chunks. The slowest single addition takes 25 µs                                                             |
| Finds, with one thread  | 220 to 500 million a second in one scope, 120 with a scope for each | A scope is opened around the work, and not around each find                                                 |
| Finds, with 16 threads  | 4,600 million a second                                              | No lock and no shared counter on this way                                                                   |
| Locked access           | 53 million a second, and 530 with 16 threads                        | Whoever only finds uses a scope                                                                             |
| A loop                  | 0.7 ns for each item, 1.4 when half are holes                       | Holes are filled first (D9)                                                                                 |
| One leaves, one arrives | 120 ns. 180 to 270 when the places are all over a large table       | Accepted: this happens thousands of times in a frame at most, not millions                                  |
| Memory beside the items | 12 bytes for each place, and one bit                                | It is in the chunk                                                                                          |
| The smallest table      | One chunk: 87 KB for transforms                                     | Accepted, for tables that are made for thousands (D13)                                                      |
| Use count               | 4,096 for each place                                                | The place is then retired (D6). 40 shots in each frame use up one place in 1.7 s, which is 25 KB in an hour |

Measured with items of 160 bytes, on 16 cores of x64, in a release build with
other programs running. The finds with 16 threads and the locked access are from
a prototype. It has not run on ARM. It does not lean on what x64 promises beyond
C++: finding uses the strictest order between threads that C++ has, which could
be slower there.

## Proof

| #   | Shows                             | Given, when, then                                                                                                                                               | How                                                             |
| --- | --------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------- |
| P1  | [S3](composition.md#what-happens) | Given a constructor that throws, when an item is added, then the exception comes out, and the number of items and the next handle are as before                 | Unit test                                                       |
| P2  | [S5](composition.md#what-happens) | Given an item whose constructor and destructor add and find others in the same table, when it is added and removed, then both end, and all items are right      | Unit test                                                       |
| P3  | S1                                | Given pointers to 1,000 items, when 10,000 others are added and removed at random, then each pointer leads to its item                                          | Unit test                                                       |
| P4  | S2                                | Given a full table, when 100,000 items are added, then no address changes, and no single addition takes a millisecond                                           | Unit test, and a benchmark for the time                         |
| P5  | S3                                | Given threads that find, loop, hold and write while others add and remove, then every item they see is whole, and in the end as many are destroyed as were made | Stress test, also under a detector for races and one for memory |
| P6  | S4                                | Given a held item, when it is removed and the hold is handed to another thread, then its handle finds nothing, and that thread still reads it                   | Unit test                                                       |
| P7  | S5                                | Given two numbers in an item that are always changed together, when threads write and read with locks, then they are always equal                               | Stress test                                                     |
| P8  | S6                                | Given a handle of a removed item, when the place is used 100,000 times, then the handle never finds anything                                                    | Unit test                                                       |
| P9  | S7                                | Given two tables with different numbers, when a handle of one is used in the other, then it finds nothing and removes nothing                                   | Unit test                                                       |
| P10 | S8                                | Given 1,000 items, when a sorted list or a sorted table is asked for, then the order is right, and the list from old to new leads each to its item              | Unit test                                                       |
| P11 | S9                                | Given an open scope with a name, when 10,000 items are removed, then the log has the name once, and closing the scope and removing one more frees all           | Unit test                                                       |
| P12 | S10                               | Given a function under `Write`, when it calls `Write` on the same table, then a debug build stops                                                               | Death test                                                      |

The detector for races must also be shown to work: a version in which removal
does not wait for readers has to fail the stress test.

## Reference

The names say how much care is needed. `T` is the item.

```cpp
class ReadingDomain {                         // "readers"
  auto Collect() -> void;                     // destroy what nobody reads
};

class ReadingScope {                          // can be moved, not copied
  explicit ReadingScope(ReadingDomain& domain, const char* name = "");
};

template <typename T> class ResourceTable {
  ResourceTable(ResourceTypeT kind, CustomT number, ReadingDomain& domain);

  auto Emplace(auto&&... args) -> ResourceHandle;
  auto EmplaceWith(auto&& make) -> ResourceHandle;  // make(handle) -> T
  auto Share(ResourceHandle handle) -> bool;        // one more owner
  auto Erase(ResourceHandle handle) -> bool;        // one owner less

  // Locked
  auto Read(ResourceHandle handle, auto&& use) const -> bool;
  auto Write(ResourceHandle handle, auto&& use) -> bool;

  // Reading
  auto Find(const ReadingScope& scope, ResourceHandle handle) const -> T*;
  auto ForEach(const ReadingScope& scope, auto&& visit) const -> void;
  auto ForEachChunk(const ReadingScope& scope, auto&& visit) const -> void;
  auto Hold(ResourceHandle handle) const -> Held<T>;

  // Exclusive
  auto FindExclusive(ResourceHandle handle) const -> T*;
  auto RearrangeExclusive(ResourceTable& to, auto&& less) -> HandlePairs;

  auto Sorted(const ReadingScope& scope, auto&& less) const -> HandleSet;
};
```

`ForEachChunk` gives a piece of memory and its live bits. With it, several
threads can share a loop, one chunk each.
