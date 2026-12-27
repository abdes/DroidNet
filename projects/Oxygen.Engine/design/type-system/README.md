# The type system

- **Purpose:** How an object in Oxygen says what it is, without RTTI.
- **Status:** Built
- **Reviewed:** 2026-12-24

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [The documents](#the-documents) · [Decisions](#decisions)

An engine holds many things without knowing what they are. Sooner or later
somebody has to ask one of them what it is, and then use it as that. C++ has
RTTI for this. But RTTI leaves to each compiler what it answers and what it
costs. So Oxygen does without it, and the type system takes its place, in the
whole engine. A class whose objects have to be recognized is made
`OXYGEN_TYPED`. All others need nothing. An object answers the same in every
part of the program, and when the answer is yes, one can rely on it.

## Why

### A game

A programmer builds a harbour. There is a crane, and it is made of components: a
place, a lamp, and in the evening remote operation. The crane does not know
their classes. This is what makes it so useful: one can give it a component that
nobody had thought of when the crane was written.

Somebody in the control room clicks on the crane. Can it be operated from here?
That depends on whether one of its components is the remote operation. The crane
does not know, so somebody has to ask each of them: are you the remote
operation?

If the lamp said yes, nothing would stop at once. The control room would write
the next movement of the crane into the memory of a lamp. Much later something
else would fail, and nobody would look at the lamp.

### The engine itself

The harbour needs a picture for the side of a crate. The loader has it already,
in a cache, together with shapes and scripts. The cache does not know what these
things are, just as the crane does not. So nobody has to change it when there is
something new to load. It gives back what it has under this key. Whoever asked
for a picture has to be sure that it is one.

There is something else here. An engine is not compiled in one piece, but as
some thirty DLLs. The loader is in one of them, and the renderer in another. The
loader has made the picture, and the renderer asks what it is. But each DLL is
compiled on its own. What a compiler knows about a class, it knows only for the
DLL that it builds. Still, both have to mean the same when they say "picture".

And not all DLLs come with the engine. It loads some while it runs: the graphics
for Direct3D 12, plugins, the modules of a game. Others may have built these,
with another compiler, and nobody asks with which.

### What the two have in common

Somebody holds things without knowing what they are, and that is good. It keeps
the crane and the cache simple, and open for what comes. The price is one
question: **"what are you?"**

It comes up everywhere. The window of a program looks for the renderer among the
modules. Modules leave something for each other in the data of a frame. Whoever
listens to the keyboard and the mouse gets all kinds of events. The crane is one
of many who ask.

Not everything has to be asked, though. When the picture is on the graphics
card, it is a _texture_. The graphics for Direct3D 12 has a class of its own for
textures, and so has each other graphics that the engine can load. But every
texture has a width, and whoever needs it calls a function, without knowing the
class. One asks only where one goes on with something that not all of them have.

### Why not RTTI

C++ has an answer to this question: RTTI, with `typeid` and `dynamic_cast`. One
could switch it on, and the crane and the cache would work. Nobody would have to
do anything in their classes.

But the DLLs of a program can come from several compilers, and "picture" must
mean the same in all of them. RTTI leaves that to each compiler:

- **They differ in what they answer**, above all where an object goes from one
  DLL to another. If an answer is wrong, we cannot correct it.
- **They differ in what it costs.** With MSVC, `dynamic_cast` takes 9 ns. The
  design here takes 2 ns. In an engine, four times as long is a lot. `typeid`
  takes 3 ns, but it cannot say "this is a texture". It only says which of the
  classes for textures it is.
- **Every class with a virtual function pays**, whether anybody ever asks it or
  not. With MSVC, that is about 210 bytes in each DLL that uses the class.

And RTTI has no small numbers for classes. With such a number, one can look
something up in a list at once, by its place. Somebody would still have to give
out these numbers.

So Oxygen has something of its own, and it does much less. It gives one answer,
at one small cost, and it gives a number. Only a class that wants to be
recognized pays. **It is not RTTI built once more:** it does not know which
class is below which, and does not try to find out.

### What it takes

One can only act on an answer that is never wrong. That means:

- If a question could get a wrong answer, the compiler says so, and the program
  is not even built.
- Whoever writes a class need not know of all others, not even when two have the
  same name.
- It does not matter in which DLL the object was made, in which one asks, and
  which compilers have built them.
- It costs so little that one does not have to think about it.

This design is not about these:

- What a [handle](../composition/resource-table.md#terms) says. A handle leads
  to an item in a table, and has a number for the kind of the item. This number
  is from a fixed list, which is known when the program is compiled.
- What a file says about its content. A file outlives the program, so its
  formats have numbers of their own.

## What happens

| #   | Situation                                                                                                                         | What the programmer does and gets                                                                                        |
| --- | --------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------ |
| S1  | Somebody writes the component for remote operation                                                                                | They write `OXYGEN_TYPED` with its name into the class. Everybody can ask for it from then on                            |
| S2  | Somebody asks for a class that is not `OXYGEN_TYPED`                                                                              | It does not compile, and the error names the class. They make it `OXYGEN_TYPED`, or ask for a class above it that is     |
| S3  | The cache gives back something, and it should be a picture                                                                        | They ask for it as a picture. They get the picture, or nothing                                                           |
| S4  | The picture was made by the loader, and somebody asks in a plugin. That is another DLL, built with another compiler               | They do nothing for it. The answer is the same                                                                           |
| S5  | Somebody goes over all that the graphics card uses, and looks for textures. Some are for Direct3D 12, others for another graphics | They ask for `Texture`, the class above all of them. It is `OXYGEN_TYPED`, and each of them answers that it is a texture |
| S6  | Somebody wants to know whether a component is a camera, and there are two classes of cameras                                      | They ask for the one and for the other                                                                                   |
| S7  | Two programmers who do not know each other each write a small class `Allocator`, that only their own source file uses             | They do nothing for it. Neither is ever taken for the other                                                              |
| S8  | An error has to say what an object is                                                                                             | It has the name of the class, as one writes it                                                                           |

The [other documents](#the-documents) go on with situations of their own.

## The idea

**What has to be recognized says what it is, and a yes can be relied on.**

What an object says is its **type**. A class gives its objects a type with
`OXYGEN_TYPED` and the name of the class. When does a class have to be
`OXYGEN_TYPED`? When somebody holds the objects as something more general, and
has to find out. The remote operation is looked for among the components of a
crane, so its class is `OXYGEN_TYPED`. If all who use a class know that they
have it before them, it does not have to be.

**Several classes can have one answer.** Whoever looks for textures wants to
know that something is a texture, and nothing more. For which graphics it is
does not matter. So `Texture` is `OXYGEN_TYPED`, and the classes below it are
not. All of them answer "a texture". This is true, and one can use them as
textures (S5). Such classes are a **family**.

Other classes have something in common too, but have to be told apart. A key
press and a movement of the mouse are both input events, and whoever listens
needs to know which. So each is `OXYGEN_TYPED`, and answers with itself.

In every case, an object gives one answer: that of its own class, or if this is
not `OXYGEN_TYPED`, that of the nearest class above that is.

**One can only ask for a class that is `OXYGEN_TYPED`.** Otherwise a yes could
be wrong. Somebody asks a texture whether it is one for Direct3D 12. This class
is not `OXYGEN_TYPED`. C++ would take the type of `Texture` instead, without a
word, and every texture would say yes. The fault is in the question, and not in
the textures. So this question does not compile (S2).

**All DLLs ask in one place.** Each DLL knows its classes only for itself. So
there is one **type registry** in the program,
[really only one](../truly-global-objects/README.md#why), and all DLLs go to it.
It knows
[when two of them mean the same class](type-registry.md#one-name-from-every-compiler),
and gives both the same number, the **type number**. From then on, to ask an
object is to compare two numbers. This is where they come from:

```mermaid
flowchart LR
  loader["Loader:<br/>made the picture"] --> registry["Type registry:<br/>one class,<br/>one number"]
  renderer["Renderer:<br/>asks for a picture"] --> registry
  plugin["Plugin, built<br/>by others"] --> registry
```

Three things are always true:

- **If the answer is yes, the object can be used as what one has asked for**
  (TS_4).
- **An object gives one answer**, and it never changes (TS_6).
- **A type means the same in every DLL**, whichever compiler has built it, for
  as long as the program runs (TS_3).

## Terms

All of them have been met above. This is to look them up.

- **`OXYGEN_TYPED`**: what a class writes to give its objects a type.
  [How it looks](oxygen-typed.md#what-it-puts-into-a-class)
- **Type**: what an object says it is. It belongs to the class that is
  `OXYGEN_TYPED`.
- **Family**: a class with a type, and the classes below it that are not
  `OXYGEN_TYPED`. All of them give the same answer.
- **Type number**: the number that a type has while the program runs. The code
  calls it `TypeId`.
- **Type registry**: gives each type its number. There is one in a program.

## The documents

| Document                                                  | Module      | What is designed there                                                                                                           |
| --------------------------------------------------------- | ----------- | -------------------------------------------------------------------------------------------------------------------------------- |
| [OXYGEN_TYPED](oxygen-typed.md)                           | Composition | What it puts into a class, what a question does, and why its answer is safe to use                                               |
| [The type registry](type-registry.md)                     | Composition | **Type registry**: how a class gets the same number in every DLL, from whatever compiler                                         |
| [Truly global objects](../truly-global-objects/README.md) | Base        | **Truly global objects**: how a program has one object of any kind, however many modules it is made of. The type registry is one |

## Decisions

TS_1, TS_2 and TS_3 are given: only the maintainer can change them. TS_4 to TS_6
are what the design stands on: whoever changes one makes another design. The
decisions in the other documents are chosen: a better idea or a new measurement
can change them, and these here still hold.

Only these decisions can be referred to from other documents. A number never
changes, and a new decision takes the next that is free. The weight is in the
order of the table.

| #    | Decision                                                                               | Why                                                                                                                                                                                                                                                                                                                      | Rejected                                                                                                                                                                                            |
| ---- | -------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| TS_1 | Oxygen has no RTTI                                                                     | Oxygen is built with several compilers, and a type must mean the same with all of them. RTTI leaves that to each compiler: they differ in what they answer and in what it costs. Our types give one answer, at one small cost, and a number that can be a place in a list. Only a class that wants to be recognized pays | RTTI. Nobody could forget anything, and most questions would work. But we could not correct a wrong answer, and we would still need a registry for the numbers                                      |
| TS_2 | A class has a type when somebody needs to recognize its objects, and only then         | A type that nobody asks for is one more thing to write, to read and to think about                                                                                                                                                                                                                                       | A type for each class that can have objects. It says more in a message, but it is a rule to follow for its own sake. And it takes away that a family can give one answer                            |
| TS_3 | A class has the same type in every DLL of the program, whichever compiler has built it | An engine is made of DLLs, and loads graphics, plugins and game modules that others have built. Objects go from one to another all the time. Whoever writes a class or asks for it should not have to know where the borders are                                                                                         | A type that is right only within one DLL, or among those from one compiler. Then somebody would have to know of each plugin how it was built, and a wrong one would load well and not be recognized |
| TS_4 | A yes is always true                                                                   | One acts on it, and nothing checks it a second time. A question that could get a wrong yes does not compile                                                                                                                                                                                                              | To trust whoever asks. A question for a class that is not `OXYGEN_TYPED` compiles, looks right, and is answered for the class above                                                                 |
| TS_5 | A class that is not `OXYGEN_TYPED` answers as the class above it                       | It is one, in every sense of C++. So a new kind of texture is recognized by all who know textures, and nobody has to do anything                                                                                                                                                                                         | To refuse such objects, or to have them say nothing. One would have to make a class `OXYGEN_TYPED` only for it to be allowed to exist                                                               |
| TS_6 | An object gives one answer                                                             | It is one number to compare, and everybody understands it. Whoever wants several types asks for each, and can see in the code which they mean                                                                                                                                                                            | To answer for all classes above it too. Without RTTI, each class would have to name the classes above it a second time, and could get it wrong. This is where one begins to build RTTI again        |
