# The type registry

- **Purpose:** How each type gets its number, and how classes with the same name
  are told apart.
- **Status:** Built
- **Reviewed:** 2026-12-24

[Why](#why) · [What happens](#what-happens) · [Terms](#terms) ·
[Design](#design) · [Decisions](#decisions) · [Limits](#limits) ·
[Proof](#proof) · [Reference](#reference)

[The type system](README.md) rests on one promise: a type means the same in
every DLL. This is where it is kept. It is in the module Composition, and nobody
uses it directly: [`OXYGEN_TYPED`](oxygen-typed.md#what-it-puts-into-a-class)
does.

## Why

A plugin and the loader both know the class for pictures, because both have read
the same header. One was built with Clang, the other with MSVC. Each has its own
copy of all that belongs to the class, and the two copies know nothing of each
other. When both ask for the number of "picture", they have to get the same one.

And two programmers have each written a small class `Allocator`, in two source
files that nobody else sees. When both ask for the number of "Allocator", they
must not get the same one.

So sometimes two names that look different mean one class, and sometimes two
that look alike mean two. The registry has to know the difference.

## What happens

These add to [the situations of the whole](README.md#what-happens):

| #   | Situation                                                          | What the programmer does and gets                                                          |
| --- | ------------------------------------------------------------------ | ------------------------------------------------------------------------------------------ |
| S1  | Two threads use a class for the first time, at the same moment     | Both get the same number                                                                   |
| S2  | A DLL is unloaded and loaded again                                 | The classes that others know have the numbers that they had before                         |
| S3  | An authoring tool is compiled with installed headers of the engine | They are other files than those with which the engine was compiled. The types are the same |
| S4  | Somebody writes a type number into a file                          | They must not. It is another one the next time the program runs                            |
| S5  | The engine was built with MSVC, and a game module with Clang       | The module asks for a winch that the engine has made, and gets it                          |

## Terms

- **Private class**: a class that only one source file can name, because it is
  in an unnamed namespace. A class template that is used with a private class is
  one too.

All other words are [explained for the whole](README.md#terms).

## Design

| What                              | It decides              | It refuses to                |
| --------------------------------- | ----------------------- | ---------------------------- |
| [Type registry](#to-get-a-number) | Which number a type has | Give one number to two types |

### To get a number

When a DLL uses a class for the first time, it goes to the registry with the
name of the class, and remembers the number. It never comes back for this class.
What the registry promises:

- **For the same name, the same number**, from whatever DLL, compiler and thread
  ([S4](README.md#what-happens), S1). For another name, never the same one.
- **Numbers begin with one, and have no gaps.** So a number can be the place in
  a list.
- **A number stays until the program ends**, also when the DLL has gone (S2).
  Only a private class may come back with a new one, since nobody else can have
  kept the old one.

It finds a name by its hash. Two names can have the same hash, though it will
hardly ever happen. So it compares the name that it has with the one that comes.
If they differ, the program stops and says both names, and one of the two
classes is renamed.

### One name from every compiler

A class cannot find out its own name. But a compiler can write the signature of
a function, and if the function is made for a class, its name is in there. This
is what they write for a function made for the class `Winch`:

| Compiler | What it writes                     |
| -------- | ---------------------------------- |
| MSVC     | `… Signature<class Winch>(void) …` |
| Clang    | `… Signature() [T = Winch]`        |
| GCC      | `… Signature() [with T = Winch]`   |

A DLL brings to the registry what its compiler has written. The registry knows
the three ways, and takes the name out: `Winch`. It leaves out words like
`class`, and spaces that only some of them write. So it goes by the name alone,
and never by who wrote it. The DLL needs to know nothing of this, and only one
place has to be changed if there is ever a fourth. Until then, the registry does
not guess: it stops the program, and says what it could not read.

This is certain for every class, and for class templates that are used with
classes. If a template is used with a number, a pointer or a value of an enum,
the compilers write that in ways that cannot be made alike. Between two DLLs of
the same compiler it works. Between different ones, the types may be two. Such a
class goes from one to the other under a name of its own.

### Two classes with one name

**A class that everybody can name is its name.** C++ allows only one class with
this full name in a program, so the same name always means the same class. The
registry does not ask where it was declared, because one class can come from two
files (S3).

**A private class is its name, and the place of its number.** Only one source
file knows the class, so in the whole program there is only one place where its
number is remembered. The address of this place comes with the name, and makes
the two `Allocator` two types ([S7](README.md#what-happens)). The registry only
compares it, and never reads what is there.

The compiler says whether a class is private: it writes the unnamed namespace
into the name. Each has its own words for it, and the three are known. The
header with `OXYGEN_TYPED` has a private class of its own, only to check this.
So a compiler with a fourth way is found when somebody builds the first DLL with
it.

### One registry in the program

All of this is worth nothing if there are two registries. Both begin with one,
so the same number means a lamp in one of them, and a winch in the other.
Somebody asks for a winch, and gets a yes for a lamp.

So the registry is a [truly global object](../truly-global-objects/README.md),
and it allows
[no second copy of its code](../truly-global-objects/README.md#one-copy-only).
If one comes into the program, whether in a plugin or in a DLL of its own, the
program stops at the first type that this copy is asked for.

### Walk through: two allocators

It works ([S7](README.md#what-happens)). The graphics for Direct3D 12 is one
DLL. Headless, which draws nothing and is used for tests, is another. Each has a
private class `Allocator` in one of its source files.

```mermaid
sequenceDiagram
  participant D as Direct3D 12
  participant T as Type registry
  participant H as Headless
  D->>T: 1. Allocator, private, here
  T-->>D: 18
  H->>T: 2. Allocator, private, there
  T-->>H: 19
  Note over H: 3. an object<br/>says 18: not mine
```

| Step | What happens                                                                                                 |
| ---- | ------------------------------------------------------------------------------------------------------------ |
| 1    | The first class brings its name, and the address where its number will be remembered. It gets 18             |
| 2    | The second brings the same name and another address. This is another type, and it gets 19                    |
| 3    | An object of the first class comes to the second DLL, which asks whether it is its `Allocator`. 18 is not 19 |

**When it fails.** The names of two classes have the same hash. When the second
class is used for the first time, the registry finds the name of the first one
under this hash. It does not give the number away. The program stops, and names
both classes.

## Decisions

These add to [those of the whole](README.md#decisions):

| #   | Decision                                                                                | Why                                                                                                                                                                                                                           | Rejected                                                                                                                                                                                                                                                                               |
| --- | --------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | A class is known by its name, which the registry takes out of what each compiler writes | It ensures [TS_3](README.md#decisions). No two compilers write the same for a class, but the name of the class is in all of it. One place knows the compilers, and it can be tested with their words, without having them all | What the compiler writes, as it is: a class then has one type for each compiler. The address of something in the class: each DLL has its own. A name or a number that people write into each class: a second thing to keep right, and two who do not know each other take the same one |
| D2  | The registry gives the number while the program runs                                    | The numbers are small and have no gaps, so a number can be the place in a list                                                                                                                                                | To compute the number from the name. It needs no registry, but the numbers are large, and if two names ever give the same one, nobody notices. Or to compare the names each time somebody asks. They are long, and it would cost many times as much                                    |
| D3  | A private class is told apart by the address of its own number                          | There is exactly one such address in the program, for as long as the class is there. Nobody has to do anything for it                                                                                                         | The file in which it is declared, for this or for all classes: a tool compiles with installed headers, so one class comes from two files, and would be two. Or to forbid types for private classes: small helpers and most tests would have to make public what is nobody's business   |
| D4  | A name is found by its hash, in a map made for this, and then compared                  | The map is the fastest that was measured. The comparison costs a few ns, and without it nobody would ever find out that two types are one                                                                                     | The hash alone. Or the map of the standard library with the names themselves. It is as right, but half as slow again, and there is nothing to gain from it                                                                                                                             |

## Limits

| What                              | How much                                                                                      | What it forces                                                                                                                                                 |
| --------------------------------- | --------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Types                             | 114 in the engine, and what a game adds                                                       | Nothing. With 10,000 it takes hardly longer for each                                                                                                           |
| How often somebody comes          | Once for each class and DLL that uses it: 240 times, with all 32 DLLs of the engine           | It may take a lock                                                                                                                                             |
| To come for the first time        | 0.12 µs. For a name that is there, 0.05 µs                                                    | All of the engine takes less than 0.05 ms                                                                                                                      |
| How long a number is good         | Until the program ends                                                                        | It is never written into a file, or sent to another program (S4)                                                                                               |
| Which compilers can share objects | Those that lay out classes in the same way: on Windows MSVC and Clang, on Linux GCC and Clang | This is decided by the compilers, and not here. A DLL that lays them out differently cannot use any C++ object of the engine, and would need an interface in C |

Counted in the DLLs of a Release build, and measured with a prototype on x64.
The times are for the hash and the map, without the lock and the comparison.

## Proof

| #   | Shows                        | Given, when, then                                                                                                                                                                                              | How                                                                                |
| --- | ---------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------- |
| P1  | [S4](README.md#what-happens) | Given two DLLs that use one class, when an object is made in one and asked in the other, then it is found. This holds for a program that is linked statically and loads a DLL later                            | Integration test, with DLLs of its own                                             |
| P2  | [S7](README.md#what-happens) | Given two DLLs, each with a private class of the same name, when an object of one comes to the other, then it is not found there. The same for a class template that is used with a private class              | The same                                                                           |
| P3  | S1                           | Given 16 threads, when all ask for a new name at once, then all get one number                                                                                                                                 | Unit test                                                                          |
| P4  | S2                           | Given a DLL that is unloaded, when it is loaded again, then its classes have their old numbers. A private class may have another one, but never that of another class                                          | Integration test                                                                   |
| P5  | S3                           | Given two DLLs that were compiled with the same header from two folders, when both ask, then they get the same number                                                                                          | Integration test                                                                   |
| P6  | S4                           | Given all formats of files, then none has a field for a type number                                                                                                                                            | By reading                                                                         |
| P7  | S5                           | Given what MSVC, Clang and GCC write for one class, then the registry takes the same name out of it, and gives it one number. The same for a class template that is used with a class, and for a private class | Unit test, with the text of each compiler. No test is built with a second compiler |

Two names with the same hash are tested with a registry that gives all names the
same one: the program stops, and the message has both names.

Different compilers were tried together with a prototype, on Windows: DLLs from
MSVC and from Clang in one program, both ways round. One class had one type, and
a winch made by one was used by the other.

## Reference

```cpp
// `place` is where the class remembers its number
auto TypeRegistry::RegisterType(const char* name, const void* place = nullptr)
  const -> TypeId;
```

All else is [as it is in the code](../../src/Oxygen/Composition/TypeSystem.h).
