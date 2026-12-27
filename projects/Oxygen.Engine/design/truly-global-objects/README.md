# Truly global objects

- **Purpose:** How a program has one object of a kind, however many modules it
  is made of.
- **Status:** Built
- **Reviewed:** 2026-12-24

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Proof](#proof) · [Reference](#reference)

Some things may exist only once in a program: a clock that everybody goes by, a
list in which everybody is entered. In C++ one writes a global object for it.
But a program is made of modules, and each module can get a global object of its
own, without a word. This is how it stays one, for any kind of object. It works
with modules that are linked statically or dynamically, that are loaded later,
and that come from different compilers.

## Why

All ships of the harbour go by one clock. The game has the clock, and a plugin
for the weather has it too: both were built with the same source file. The
programmer has written it as everybody does:

```cpp
auto HarbourClock::Get() -> HarbourClock&
{
  static HarbourClock clock;
  return clock;
}
```

In the game there is one clock. When the plugin is loaded, there are two. Each
module has got a copy of the function, and with it a copy of the clock. Nothing
fails. The storm comes at twelve by the clock of the plugin, and the ships have
gone by the clock of the game.

It can be worse. If the object gives out numbers, two of them give the same
number to two ships. Whoever goes by the number then boards the wrong one.

How this comes about:

- **Each module has its own globals.** A program and its DLLs are linked one by
  one, and nobody ever puts their global objects together.
- **Nobody knows who begins.** The globals of a DLL are made before those of the
  program. A DLL can ask for the clock before the program has begun, and even
  before the DLL that has the clock.
- **Modules come later.** A plugin is loaded in the middle of the game. By then
  there is a clock, and the plugin has to find it.
- **Modules are linked in different ways.** One has the code in itself, another
  uses it from a DLL, and in one program there can be both.

If there is only one DLL with the clock, and everybody uses it from there, all
of this goes away. This is always the first thing to try. But one cannot always
have it, and one cannot see from the code whether it is so.

## What happens

| #   | Situation                                                                     | What the programmer does and gets                                                                                                    |
| --- | ----------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------ |
| S1  | Somebody needs one clock in the whole program                                 | They write `OXYGEN_TRULY_GLOBAL` beside the code of the clock, and get it with one function. Everybody has the same one              |
| S2  | The game uses the clock, and a plugin with a copy of its code is loaded later | The plugin gets the clock of the game                                                                                                |
| S3  | The game does not know the clock at all, but two plugins do                   | The first one has it, and the second gets it from there                                                                              |
| S4  | That first plugin is unloaded, and the second goes on                         | The clock is still there                                                                                                             |
| S5  | A plugin asks for the clock while it is being loaded                          | It gets it, even if the module that has the clock has not begun yet                                                                  |
| S6  | Two threads ask for the first time, at the same moment                        | Both get the same one                                                                                                                |
| S7  | The plugin was built for debugging, or with another version of the clock      | The program stops, and says which two modules do not fit together                                                                    |
| S8  | The code of the clock may be there only once, in one DLL that all use         | They say so where they get the clock. If a second copy is loaded, the program stops, and names both modules                          |
| S9  | A plugin is changed, and has to be loaded again while the game runs           | It has no copy of the clock, and uses it from a DLL that stays. So the old code goes, the new code comes, and the clock is as before |

## The idea

**Every copy of the code can be found by the others, and all use the object of
the first one.**

A module can have a function that others find by its name, while the program
runs. All systems have this. So each copy of the clock has such a function, its
**entry**, which leads to its clock. Whoever needs the clock looks through all
modules of the program for this name. The first module that has one is the
**provider**, and its clock is the one that counts. The others are never made.

Everybody looks in the same order: the program first, then the modules as they
were loaded. A module that comes later is always behind, so it never becomes the
provider after somebody else (S2, S3).

From this follow three things that are always true:

- **There is one object, or the program stops.** Nobody ever gets a second one,
  not even with a warning (TGO_1).
- **The object stays until the program ends.** The provider is not unloaded any
  more, whoever tries (TGO_2).
- **Who uses it understands it.** Two copies of the code work on one object only
  if they were built alike (TGO_3).

## Terms

- **Module**: the program, or a DLL. On Linux and macOS, a shared library.
- **Copy**: the code of the global object, as one module has it.
- **Entry**: the function by which a copy can be found from outside.
- **Provider**: the module whose object is used.

## Design

| What                                               | It decides                                                   | It refuses to          |
| -------------------------------------------------- | ------------------------------------------------------------ | ---------------------- |
| [`OXYGEN_TRULY_GLOBAL`](#to-make-an-object-global) | Under which name a copy is found, and what it says of itself | Be written in a header |
| [The search](#to-find-the-provider)                | Which module provides the object                             | Give a second object   |

Both are in the module Base, since any module may need them, and can be used
from any thread.

### To make an object global

One macro in the source file of the object, and one call:

```cpp
OXYGEN_TRULY_GLOBAL(HarbourClock, 1)

auto HarbourClock::Get() -> HarbourClock&
{
  return GetTrulySingleInstance<HarbourClock>(kHarbourClockEntry);
}
```

`OXYGEN_TRULY_GLOBAL` gives this copy its entry. It has to be in the same file
as `Get`. So whoever has the code has the entry too, and the linker cannot leave
it out.

The number is the version of the class. It is raised when its members change, or
what they mean.

The class itself is written as any other. It may have virtual functions, and it
allocates memory as it likes, since the provider makes the object and never goes
away. If several threads use the object, it takes care of that itself.

### To find the provider

The first call in each copy does this:

1. It takes the list of all modules, however many there are.
2. It asks each for the name of the entry. The entry has a C name, so it is
   written the same by every compiler.
3. It checks that its own entry was found. If not, others would not find it
   either, and the program stops.
4. It compares [what the provider says of itself](#built-alike) with what it is
   itself.
5. It [keeps the provider loaded](#the-provider-stays), and asks it for the
   object. The object is made when the first one asks.

After that, the copy remembers the object. Each further call reads one pointer,
and takes no lock.

**The search takes no lock either.** To ask a module for a name can wake it up:
if it has not begun yet, the system lets it begin first. This is why a plugin
can ask for the clock at any time (S5). But the module that wakes up may ask for
the clock itself, in the middle of the search and on the same thread. With a
lock, it would wait for itself. Without one, both search, and find the same
provider, since the order is the same for all (S6).

How each system does it:

|                             | Windows                                                                                         | Linux                                                          | macOS                                                |
| --------------------------- | ----------------------------------------------------------------------------------------------- | -------------------------------------------------------------- | ---------------------------------------------------- |
| The list of modules         | `EnumProcessModules`. It says how many there are, and is asked again if the space was too small | `dl_iterate_phdr` after the program itself                     | `_dyld_get_image_name`. The program is the first one |
| To ask for a name           | `GetProcAddress`                                                                                | `dlopen` with `RTLD_NOLOAD`, which loads nothing, then `dlsym` | The same                                             |
| To keep a module            | `GetModuleHandleEx`, with "pin"                                                                 | `dlopen` with `RTLD_NODELETE`                                  | The same                                             |
| To say which module it is   | `GetModuleFileName`                                                                             | `dladdr`                                                       | The same                                             |
| The program shows its entry | By itself                                                                                       | If it is linked with `--export-dynamic`                        | By itself                                            |

On Linux and macOS, asking a library for a name also asks the libraries that it
needs. So one entry can be found several times, and counts once.

### The provider stays

Everybody keeps a pointer to the object, and nobody can tell all of them that it
has gone. So the provider is never unloaded once it has provided (S4).

**A module that provides a truly global object is not reloaded.** Whoever tries
gets no error from the system. The module stays where it is, and to load it
again gives the old code. So a module that has to come and go never has a copy
of the object. It uses the object from a DLL that stays (S9).

### Built alike

All copies work on the bytes of one object. If one of them believes that a
member is somewhere else, it destroys what the others have written. So each
entry says three things, and all have to be equal (S7):

- the version from `OXYGEN_TRULY_GLOBAL`,
- the size of the class,
- whether the standard library is the one for debugging, since its classes are
  larger.

The size finds most forgotten versions, but not all: two members can change
places. And if the class only holds a pointer to what is really in it, the size
says nothing. There, the version is all there is.

### One copy only

For some objects, even two copies that are alike are a mistake: when the code is
only ever to come from one DLL, and a second copy shows that a module was built
wrongly. Whoever gets the object can say so:

```cpp
return GetTrulySingleInstance<HarbourClock>(
  kHarbourClockEntry, OtherCopies::kRefuse);
```

The search is the same. But now any other entry stops the program, and the
message has both modules (S8). It does not matter which one was loaded first:
whoever looks second finds the first.

### Walk through: a plugin joins

It works (S2). The game uses the clock, and loads the plugin for the weather.

```mermaid
sequenceDiagram
  participant G as Game
  participant W as Weather plugin
  Note over G: 1. look for entries:<br/>only my own
  Note over G: 2. make the clock
  Note over W: 3. look for entries:<br/>the game, then me
  W->>G: 4. your clock?
  G-->>W: here
```

| Step | What happens                                                                                             |
| ---- | -------------------------------------------------------------------------------------------------------- |
| 1    | The game asks for the clock. It looks through all modules, and finds only its own entry                  |
| 2    | So it is the provider, and makes the clock                                                               |
| 3    | The plugin is loaded, and asks for the clock. It looks too, and finds two entries. The game is the first |
| 4    | Both say the same of themselves. The plugin gets the clock of the game, and never makes its own          |

**When it fails (S7).** The plugin was built for debugging. It finds the entry
of the game, and the two do not say the same. The program stops: "two copies of
its code were not built alike", with the paths of the game and of the plugin.

## Decisions

TGO_1 to TGO_3 are what the design stands on: whoever changes one makes another
design. TGO_4 and TGO_5 are chosen: a better idea can change them, and what is
above still holds.

A number never changes, and a new entry takes the next that is free in its
document. The weight is in the order of the table.

| #     | Decision                                                                           | Why                                                                                                                                                                                                                                | Rejected                                                                                                                                                                                                                                                                                                 |
| ----- | ---------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| TGO_1 | There is no second object, and nobody only warns                                   | Two objects give wrong results later, and far away. A program with windows shows no warning to anybody                                                                                                                             | An object of its own for whoever finds no provider. It helps a program without DLLs. But as soon as one is loaded, there are two, and nothing says so                                                                                                                                                    |
| TGO_2 | The provider is never unloaded, and a module that is to be reloaded never provides | Pointers to the object are everywhere. Whoever writes a module that comes and goes knows it, and can use the object from a DLL that stays                                                                                          | To count who uses it, and to let the last one go. Every module would have to give it back, and one that forgets does as much harm as before. Or to move the object to the new code: nobody can find all pointers to it                                                                                   |
| TGO_3 | Copies that were not built alike stop the program                                  | It is found when the module is loaded, with both names, and not as damaged memory                                                                                                                                                  | To trust the build. It is right until somebody brings a plugin from elsewhere                                                                                                                                                                                                                            |
| TGO_4 | Copies find each other by a C name that each module shows                          | All systems have it, for modules that are there from the start and for those that come later. No compiler writes a C name in its own way. Nothing has to be installed, and nobody has to call anything at the start of the program | A `static` object, which each module has once more. Or a name for the whole computer, such as shared memory: it has to be cleaned up, two programs can meet there, and it leads to the object as little as before. Or that the program hands the object to each module: whoever forgets it gets no error |
| TGO_5 | Every copy of the code has an entry, and the first one provides                    | Then there is always a provider. Whoever uses the code cannot forget to add one, and it does not matter who comes first                                                                                                            | A DLL whose only purpose is to have the entry. Each program has to link it, has to pretend to use it so that the linker keeps it, and has to load it before anybody asks                                                                                                                                 |

## Limits

| What                                                     | How much                                                                                                                                  | What it forces                                                                                                                 |
| -------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------ |
| To search                                                | 17 µs with the modules of a small program                                                                                                 | Only the first call of each copy does it                                                                                       |
| To get the object afterwards                             | One read of a pointer                                                                                                                     | `Get` can be called anywhere                                                                                                   |
| Modules in the program                                   | Any number                                                                                                                                | The list grows. Tools with more than a thousand exist                                                                          |
| When the object ends                                     | With the globals of its provider                                                                                                          | It is not used in destructors of global objects of other modules                                                               |
| The order of the modules                                 | The program, then the others as they were loaded. This is how it was found to be on Windows and Linux. No system promises it for all time | The tests check it: with the first plugin that goes, and with a program that comes second                                      |
| Linux and macOS, with classes that all libraries can see | The system itself mixes the functions of the copies, before anybody can compare them. Copies that are not alike are then not found out    | The file with `OXYGEN_TRULY_GLOBAL`, and the class, are compiled as hidden from others. The entry is the only thing to be seen |

The time was measured with a prototype on x64.

## Proof

Each is an integration test with modules of its own, on Windows and Linux. The
object is a clock that has nothing to do with the engine.

| #   | Shows | Given, when, then                                                                                                                                                                                                                                                                          |
| --- | ----- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| P1  | S1    | Given a program and two libraries that are linked to one DLL with the clock, then all have the same one                                                                                                                                                                                    |
| P2  | S2    | Given a program that has used its clock, when a plugin with a copy of its own is loaded, then both have the same one. The same when the plugin asks before the program does                                                                                                                |
| P3  | S3    | Given a program without the clock, when two plugins with copies are loaded, then both have the same one. The same with 1,100 other modules before them                                                                                                                                     |
| P4  | S4    | Given these two, when the first is unloaded and a third is loaded, then the clock is the same, and can be used                                                                                                                                                                             |
| P5  | S5    | Given a plugin that asks from a global object of its own, when it is loaded, then it gets the clock. The same when one plugin brings two such others                                                                                                                                       |
| P6  | S6    | Given 16 threads, when all ask for the first time at once, then all get the same. The same when one thread loads a plugin that asks, and another asks meanwhile                                                                                                                            |
| P7  | S7    | Given a plugin that was built for debugging, one whose clock has another member, and one with another version, when they ask, then the program stops each time, and the message has both modules                                                                                           |
| P8  | S8    | Given a program that uses the clock from a DLL, and allows no other copy, when a plugin with a copy of its own asks, then the program stops, and the message has both modules. The same for a second DLL with the clock, for a program with a static copy, and in whatever order they come |
| P9  | S9    | Given a plugin that uses the clock from a DLL, when it is unloaded, then it is no longer among the modules. When it is loaded again, it gets the same clock                                                                                                                                |

A program for Linux that does not show its entry stops too, and says how to link
it.

All of this was run with a prototype on Windows, with MSVC and Clang, and on
Linux with GCC. macOS was not tried.

## Reference

```cpp
// In the source file of the object. `version` is raised when the class changes.
OXYGEN_TRULY_GLOBAL(type, version)           // defines kTypeEntry

enum class OtherCopies {
  kJoin,       // all copies use the object of the first one
  kRefuse,     // another copy stops the program
};

template <typename T>
auto GetTrulySingleInstance(const GlobalDeclaration& declaration,
  OtherCopies others = OtherCopies::kJoin) -> T&;
```
