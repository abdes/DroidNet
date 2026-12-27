# OXYGEN_TYPED

- **Purpose:** How a class makes its objects recognizable, and how others can
  safely use them as what they are.
- **Status:** Built
- **Reviewed:** 2026-12-24

[The parts](#the-parts) ·
[What it puts into a class](#what-it-puts-into-a-class) ·
[What a question does](#what-a-question-does) · [Type erasure](#type-erasure) ·
[While an object is made](#while-an-object-is-made) ·
[Mistakes, and who finds them](#mistakes-and-who-finds-them) ·
[Decisions](#decisions) · [Limits](#limits) · [Proof](#proof) ·
[Reference](#reference)

This is the part of [the type system](README.md) that is in headers. It is
compiled into every class that is `OXYGEN_TYPED`, and into everybody who asks.
It gets the numbers from [the type registry](type-registry.md), and knows
nothing of how they are found.

## The parts

| What           | Its promise                                                                                                | It refuses to                                    |
| -------------- | ---------------------------------------------------------------------------------------------------------- | ------------------------------------------------ |
| `Object`       | Every object can be asked for its number and its names                                                     | Answer. Only a class that is `OXYGEN_TYPED` does |
| `OXYGEN_TYPED` | The objects of this class answer with it, and so do those of the classes below that are not `OXYGEN_TYPED` | Stand in one class and name another              |
| `IsTyped`      | True for a class that is `OXYGEN_TYPED`                                                                    | Accept a class that only inherits from one       |
| `Is`, `As`     | If the answer is yes, the object can be used as the class                                                  | Be asked for a class that is not `IsTyped`       |
| `TypeErased`   | Keeps an object without its class, and gives it back as what it was put in                                 | Take an object that has no type                  |

All of it can be used from any thread.

## What it puts into a class

`OXYGEN_TYPED(Winch)` puts two kinds of functions into the class. The one kind
belongs to the class, the other to its objects:

| What it makes                                   | Belongs to | Gives                                                                     |
| ----------------------------------------------- | ---------- | ------------------------------------------------------------------------- |
| `TypedClass`                                    | The class  | The class in which `OXYGEN_TYPED` stands                                  |
| `ClassTypeId`                                   | The class  | Its number. It asks the registry the first time, and remembers the answer |
| `ClassTypeName`, `ClassTypeNamePretty`          | The class  | Its two names                                                             |
| `GetTypeId`, `GetTypeName`, `GetTypeNamePretty` | The object | The same three, as overrides of the questions in `Object`                 |

A class below `Winch` that is not `OXYGEN_TYPED` inherits both kinds. For its
objects this is right, and it is all that makes a family.

For the class it is not. `HeavyWinch::ClassTypeId()` compiles, and gives the
number of `Winch`. Nothing in this expression shows that it is about another
class than the one that is written there. `TypedClass` is inherited too, and it
gives the mistake away: in `HeavyWinch` it still says `Winch`. So `IsTyped` only
has to compare the two:

```cpp
template <typename T>
concept IsTyped = std::same_as<typename T::TypedClass, T>;
```

In a class template, one writes the name without its arguments:
`OXYGEN_TYPED(Event)` in `Event<T>`. C++ takes it for the class that is being
made from the template, so each of them has a type of its own.

After `OXYGEN_TYPED`, the class is `private`, as at the beginning of any class.
So it stands first.

### The two names

`GetTypeName` is all that the compiler of this class writes. The registry gets
this one, and takes the class out of it. `GetTypeNamePretty` is what it has
found, and is the one for people. The registry keeps it, so the text is there
for as long as the program runs, also when the DLL of the class has gone. The
other one lies in this DLL, and goes with it.

## What a question does

`As<Winch>(machine)` has four steps. Two of them are over before the program
runs:

```mermaid
flowchart TB
  typed{"Is Winch<br/>OXYGEN_TYPED?"} -->|no| error["Does not<br/>compile"]
  typed -->|yes| known{"Is it a Winch<br/>by its C++ type?"}
  known -->|yes| same["The object,<br/>nobody is asked"]
  known -->|no| ask{"Same number?"}
  ask -->|yes| convert["The object<br/>as a Winch"]
  ask -->|no| nothing["Empty"]
```

**Why it is safe to convert.** The object answers through a virtual function, so
the answer comes from its real class if this is `OXYGEN_TYPED`, or else from the
nearest class above that is. If this is the number of `Winch`, the real class is
`Winch`, or one below it. In both cases there is a winch in the object. And
`static_cast` finds it at its right address, since the compiler knows how the
two classes are related. If they are not related at all, it does not compile.

**When a no is not the last word.** A class below `Winch` that is `OXYGEN_TYPED`
too answers with its own number. Known only as a machine, it is not found as a
winch. Known as a winch, it is one, since the second step comes first.

**What one gets depends on what one has.** To ask never changes who owns the
object:

| One has           | One gets                                                               | Who owns the object                |
| ----------------- | ---------------------------------------------------------------------- | ---------------------------------- |
| A reference       | An `observer_ptr`                                                      | As before. One only looks at it    |
| An `observer_ptr` | An `observer_ptr`                                                      | The same                           |
| A `shared_ptr`    | A `shared_ptr`                                                         | One more, together with the others |
| A `TypeErased`    | A `shared_ptr`                                                         | One more, together with the others |
| A `unique_ptr`    | It does not compile. One asks for `*owner`, and gets an `observer_ptr` | Whoever has the `unique_ptr`       |

If the answer is no, or if there was nothing to begin with, one gets an empty
one. From a constant object one gets a constant one.

A `unique_ptr` is left out for a reason (D4). To make one of another class out
of it, the object has to change hands. If the answer is then no, nobody can see
from the code who has it.

**From where one cannot ask.** Where `Object` is a virtual base, C++ has no
`static_cast` down from it. One asks from any class below.

`Is<Winch>` does the first three steps, and says yes or no. `GetTypeId` and
`ClassTypeId` can be compared directly where there is a number and no object.
Then one looks after the first step oneself, with `IsTyped`.

## Type erasure

A cache, or the data of a frame, keeps objects of classes that have nothing in
common. In C++ this is done with type erasure: the object is kept without its
class, and gets it back when somebody asks. The type system is made for this,
since it knows the class again. `TypeErased` is all one needs:

```cpp
std::unordered_map<Key, TypeErased> cache;

cache[key_1] = std::make_shared<Winch>();
cache[key_2] = std::make_shared<Picture>();

if (const auto winch = As<Winch>(cache[key_1])) {   // a shared_ptr<Winch>
  winch->Lift();
}
As<Winch>(cache[key_2]);                            // empty
```

- **Any object goes in** whose class is `OXYGEN_TYPED`, or below one that is. If
  there is none, it does not compile.
- **`Is` and `As` work as everywhere else.** One gets a `shared_ptr`, or an
  empty one if it is something else.
- **It owns the object together with others**, as any `shared_ptr` does. To copy
  a `TypeErased` does not copy the object.
- **It costs what one would write by hand**: a `shared_ptr<void>` and a number.
  There is no memory of its own, and no virtual call to ask.

It goes by the class as which the object is put in. A `shared_ptr<Winch>` goes
in as a winch, whatever the object is below that.

### What it takes care of

Put in as a `HeavyWinch`, an object comes out as a `Winch`, although the two may
not begin at the same address. These are the classes. Only `Winch` is
`OXYGEN_TYPED`:

```mermaid
classDiagram
  class Machine
  class Winch {
    OXYGEN_TYPED(Winch)
    int force = 3
  }
  class Logged {
    int entries = 42
  }
  class HeavyWinch
  Machine <|-- Winch
  Winch <|-- HeavyWinch
  Logged <|-- HeavyWinch
```

And this is one `HeavyWinch` in memory:

```mermaid
flowchart LR
  in["shared_ptr to<br/>HeavyWinch"] --> logged
  erased["TypeErased:<br/>void* and the<br/>number of Winch"] --> winch
  out["As Winch"] --> winch
  subgraph object ["One HeavyWinch"]
    logged["Offset 0: Logged<br/>entries = 42"]
    winch["Offset 16: Winch<br/>force = 3"]
  end
```

A `void*` can only be cast back to the class that it was made from. So
`TypeErased` first converts to the class that is `OXYGEN_TYPED`, here `Winch`,
and makes the `void*` from that. The `void*` and the number are then always
about the same class. `TypedClass` tells it which one that is:

```cpp
template <typename T>
TypeErased(std::shared_ptr<T> object)
  : type_(T::ClassTypeId())
  , object_(std::shared_ptr<typename T::TypedClass>(std::move(object)))
{
}
```

Whoever writes a collection of their own, with a `void*` and a number, does the
same step. Without it, the force of this winch would be read as 42.

## While an object is made

In a constructor, the parts below do not exist yet, and C++ calls the virtual
functions of the class whose constructor runs. So an object answers there as the
class above. The same holds in a destructor, in the other direction.

If neither that class nor one above it is `OXYGEN_TYPED`, there is no answer
yet, and the program ends. Whoever needs the type of an object asks when it is
finished.

## Mistakes, and who finds them

| The mistake                                                                     | Found                                                                                                  |
| ------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------ |
| To ask for a class that is not `OXYGEN_TYPED` ([S2](README.md#what-happens))    | By the compiler, at the question                                                                       |
| To ask for a class that the object cannot be                                    | By the compiler, at the question                                                                       |
| To copy a class, and leave the old name in `OXYGEN_TYPED`                       | By the compiler, at `OXYGEN_TYPED`. The function `GetTypeId` compares the name with the class it is in |
| To make an object of a class when neither it nor one above it is `OXYGEN_TYPED` | By the compiler, where the object is made                                                              |
| To ask by hand, with the numbers, for a class that is not `OXYGEN_TYPED`        | Not found. It is why nobody does it with an object at hand                                             |
| To make a class of a family `OXYGEN_TYPED`                                      | Not found (D3)                                                                                         |

## Decisions

These add to [those of the whole](README.md#decisions):

| #   | Decision                                                                       | Why                                                                                                                             | Rejected                                                                                                                                                                                                                                                             |
| --- | ------------------------------------------------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | Whoever asks gets the object as what they asked for                            | To ask and to convert name the class once                                                                                       | To compare numbers and convert by hand. The two steps can name two different classes, and the compiler does not see it                                                                                                                                               |
| D2  | `OXYGEN_TYPED` is a macro, and gets the name of the class                      | A class cannot find out its own name in C++20. One macro gives all functions, and they cannot fit together wrongly              | A base class template for it. It would stand between each class and the one above, in each constructor and each error                                                                                                                                                |
| D3  | Nothing warns when a class of a family becomes `OXYGEN_TYPED` and so leaves it | It is done on purpose, seldom, and by somebody who has the family before their eyes                                             | A warning from the compiler. Each class would have to name the class above it a second time                                                                                                                                                                          |
| D4  | One cannot ask a `unique_ptr`                                                  | Whoever only wants to know asks for `*owner`, and the owner keeps the object                                                    | To take the object out if the answer is yes, and to leave it if it is no. The code then says `std::move` in both cases, and only one of them moves                                                                                                                   |
| D5  | An object without its class has a class of its own, `TypeErased`               | Type erasure is common in an engine. The one step that is easy to forget is written once, and whoever uses it never hears of it | That each collection keeps a `void*` and a number itself. It works for most classes, and reads the wrong memory for some. Or `std::any`: it copies the object with itself, and gives it back only as exactly the class that went in, so a `HeavyWinch` is no `Winch` |

## Limits

| What                                        | How much                                           | What it forces                           |
| ------------------------------------------- | -------------------------------------------------- | ---------------------------------------- |
| To ask an object                            | 2 ns: one virtual call, and to compare two numbers | Nothing has to be remembered to avoid it |
| The number of a class, after the first time | 0.2 ns                                             | It is not kept in a variable             |
| What an object gets larger                  | Nothing                                            | Small objects can have a type            |

Measured with a prototype, compiled with MSVC for x64, on 4,096 objects of two
classes.

## Proof

| #   | Shows                                        | Given, when, then                                                                                                                                                                                                                                                                | How                    |
| --- | -------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------- |
| P1  | [S1](README.md#what-happens)                 | Given a class that is `OXYGEN_TYPED`, when an object is asked, then it has the number of this class                                                                                                                                                                              | Unit test              |
| P2  | [S2](README.md#what-happens)                 | Given a class that is not `OXYGEN_TYPED`, below one that is, then `Is` and `As` for it do not compile, although it has `ClassTypeId`                                                                                                                                             | A check when compiling |
| P3  | [S3](README.md#what-happens)                 | Given an object that is known as a class above, when it is asked for as what it is, then one gets it. As something else, one gets an empty one                                                                                                                                   | Unit test              |
| P4  | [S5](README.md#what-happens)                 | Given two classes that are not `OXYGEN_TYPED`, below one that is, when their objects are asked for as this one, then one gets both, and can use them. This holds where it does not lie at the beginning of the object                                                            | Unit test              |
| P5  | [S6](README.md#what-happens)                 | Given two classes that are `OXYGEN_TYPED`, below one that is not, then each is found as itself, and not as the other                                                                                                                                                             | Unit test              |
| P6  | [S8](README.md#what-happens)                 | Given a class in namespaces, then its readable name is the one in the source. Given a class template, then its name has its arguments too                                                                                                                                        | Unit test              |
| P7  | [A question](#what-a-question-does)          | Given a class below `Winch` that is `OXYGEN_TYPED` too, when it is known as a class above both, then it is not found as a winch. When it is known as a winch, then it is one                                                                                                     | Unit test              |
| P8  | [A question](#what-a-question-does)          | Given a reference, an `observer_ptr` and a `shared_ptr`, when each is asked for as what it is, then one gets what the table says. For something else, or from an empty one, the result is empty. From a constant object one gets a constant one. A `unique_ptr` does not compile | Unit test              |
| P9  | [Type erasure](#type-erasure)                | Given a `HeavyWinch` that begins with another part, when it is put into a `TypeErased` and asked for as a `Winch`, then the force is right. As something else, one gets an empty one. An object without a type does not go in                                                    | Unit test              |
| P10 | [While it is made](#while-an-object-is-made) | Given two classes that are `OXYGEN_TYPED`, one below the other, when the constructor of the one above asks, then it gets the number of the one above                                                                                                                             | Unit test              |
| P11 | [Mistakes](#mistakes-and-who-finds-them)     | Given each of the four mistakes that the compiler finds, then it does not compile                                                                                                                                                                                                | A check when compiling |
| P12 | [What it makes](#what-it-puts-into-a-class)  | Given a class template with two uses, then these are two types                                                                                                                                                                                                                   | Unit test              |

## Reference

```cpp
class Winch : public Machine {      // and Machine is below Object
  OXYGEN_TYPED(Winch)
public:
  // ...
};

template <IsTyped T, std::derived_from<Object> O>
auto Is(const O& object) noexcept -> bool;

// T is const where O is
template <IsTyped T, std::derived_from<Object> O>
auto As(O& object) noexcept -> observer_ptr<T>;

template <IsTyped T, std::derived_from<Object> O>
auto As(observer_ptr<O> object) noexcept -> observer_ptr<T>;

template <IsTyped T, std::derived_from<Object> O>
auto As(const std::shared_ptr<O>& object) noexcept -> std::shared_ptr<T>;

class TypeErased {
  template <typename T> TypeErased(std::shared_ptr<T> object);
  auto GetTypeId() const noexcept -> TypeId;
  explicit operator bool() const noexcept;     // whether there is an object
};
template <IsTyped T> auto Is(const TypeErased& erased) noexcept -> bool;
template <IsTyped T>
auto As(const TypeErased& erased) noexcept -> std::shared_ptr<T>;
```

The functions that it makes are described
[beside it](../../src/Oxygen/Composition/TypedObject.h), and the three questions
in [`Object`](../../src/Oxygen/Composition/Object.h).
