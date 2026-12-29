# Script API generation

- **Purpose:** How a C++ function becomes one that scripts can call, without
  anybody writing the code in between.
- **Status:** Partly built. Some areas are still written by hand, and
  [the last section of the design](#what-is-not-so-yet) says which.
- **Reviewed:** 2026-12-29

[Why](#why) · [What happens](#what-happens) · [Today](#today) ·
[The idea](#the-idea) · [Terms](#terms) · [Design](#design) ·
[Decisions](#decisions) · [Limits](#limits) · [Proof](#proof) ·
[Impact](#impact) · [Reference](#reference)

Whoever adds something to the script API writes one ordinary C++ function, with
a comment. Its declaration already says everything that a script has to know:
the names, the types, what may be missing, and in which phase it may be called.
Clang reads the declaration and writes down the names. Ordinary C++ does the
rest, the same way for every function. There are no macros and no marks, neither
in the engine nor in the API. What works on the Luau stack itself, such as
events, is declared in the same place, and reads its arguments by hand.

## Why

The lamps on the quay are to flicker in a storm. An engine programmer gives the
spot light a new number for it, and the renderer uses it the same afternoon. Now
the author of the storm script wants to set it.

For that, the programmer writes the name of the number seven more times: where
it is checked, where it is read, where it is given back, where it is set, twice
where the functions are listed, and once in a text that describes the type.
Nothing compares the seven with each other, or with the light.

They forget the place where it is checked. The author of the storm writes a text
where the number belongs. The script is told that all went well, and the lamps
stay as they are. The author looks for the mistake in the storm.

This happens because the same knowledge is written by hand again and again. It
is the reason why physics has no types at all, why a misspelled setting is
ignored in most places, and why each area answers a mistake in its own way.

**In scope:** how functions, settings and words of the engine reach a script,
how their arguments are checked, and where the list of definitions comes from.

**Not in scope:**

- What a script may do, and what it gets as an answer. That is
  [the script API](script-api.md). This design is a way to keep its promises.
- How scripts [start, run and end](script-instances.md), and how fast the Luau
  machine runs them.
- What a [cook checks](checking-scripts.md) in a script.

## What happens

| #   | Situation                                                                         | What the person does and sees                                                                                                                         |
| --- | --------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------- |
| S1  | A programmer adds a function                                                      | They declare it with a comment, write what it does, and build. Scripts can call it, and the definitions have it, with its comment                     |
| S2  | A programmer adds the flicker to the settings of the spot light                   | They build. Scripts can set it. Nobody has touched the script API                                                                                     |
| S3  | A script gives a text for a number, or writes `rang` for `range`                  | It stops with `Light: 'rang' is not a member of it. Did you mean 'range'?`. The lamp is as before                                                     |
| S4  | A script hangs a crate on the hook in `on_gameplay`                               | It stops with `SceneNode:set_parent: not allowed in gameplay, only in scene_mutation`                                                                 |
| S5  | A script moves a crate that a ship has taken away                                 | It gets `false`, and goes on. The programmer of the function never had to think of it                                                                 |
| S6  | A script asks for a material that has to be loaded, and ends before it is there   | The function that it gave is not called any more                                                                                                      |
| S7  | An author looks for what a lamp can do                                            | The definitions have each function and each setting, with what the engine programmer wrote about it. Physics is there too                             |
| S8  | A programmer declares something that scripts cannot have, such as a raw pointer   | The build stops, with the function, the parameter, its type and what to use instead. No function is left out in silence                               |
| S9  | A programmer renames or removes a setting of the engine                           | They build. The setting has the new name in scripts, or is gone. The test that checks the example scripts names each line that still uses the old one |
| S10 | Somebody builds without Clang, and has not changed what scripts see               | It builds as always                                                                                                                                   |
| S11 | The same person changes a declaration                                             | The build stops: `Lights.h has changed`, and it takes LLVM 23 to write the names again                                                                |
| S12 | Two branches each add a function, and are merged                                  | Git reports a conflict in the generated file, or none. Either way, the next build writes it anew from the declarations                                |
| S13 | Somebody corrects the generated file by hand                                      | The next build puts it back                                                                                                                           |
| S14 | A declaration does not compile                                                    | The build shows the error of Clang, with file and line. The generated files are as before                                                             |
| S15 | A function needs what no declaration can say, such as any number of values to log | The programmer declares it beside the others, with `lua_State*` as its parameter and its Luau type in the comment. Scripts see no difference          |

No screen of an application changes, so there is no mockup. What people see new
are the messages above and the definitions, which are shown
[further down](#what-the-author-of-a-script-sees).

## Today

**What it stands on:**

- Each function has
  [one row](../../src/Oxygen/Scripting/Bindings/Contracts/BindingDescription.h)
  with its name, its C function and its Luau type. The row registers the
  function and describes it.
- The
  [definitions writer](../../src/Oxygen/Scripting/Bindings/LuauDefinitions.cpp)
  makes `oxygen.d.luau` from these rows. A
  [test](../../src/Oxygen/Scripting/test/Bindings_definitions_test.cpp) compares
  them with what a running engine really has, and checks the example scripts
  against them.
- Three tools already generate code while the engine is built, among them
  [SceneSchemaCodeGen](../../src/Oxygen/Data/Tools/SceneSchemaCodeGen/README.md).
  They are written in Python, and their output is versioned.
- [`codemod`](../../tools/oxytools/docs/codemod.md) already reads the C++ of the
  engine with Clang. Its Python package for this is part of the
  [environment that all tools share](../../../../pyproject.toml).
- The engine already knows which settings make sense, and says why others do
  not: [`ValidateSettings`](../../src/Oxygen/Scene/Light/SpotLight.h) and
  [`EditError`](../../src/Oxygen/Scene/EditError.h).

**What is in the way** in an area that is written by hand: everything between
the row and the engine. Before the first area moved, these were 18,027 lines
with 393 functions that Luau calls.

| What is repeated                         | Where it shows                                                                                                                                                                                                                            |
| ---------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| The name of each setting                 | `source_radius` stands in seven places of [one file](https://github.com/abdes/DroidNet/blob/3e4fb9b0c4f3257b2e83c063d0eda9442dc34dd2/projects/Oxygen.Engine/src/Oxygen/Scripting/Bindings/Packs/Scene/SceneNodeLightBindings.cpp)         |
| The check of the phase                   | `RejectFixedSimulationWithNil` is written nine times, in [nine files of physics](../../src/Oxygen/Scripting/Api/Physics)                                                                                                                  |
| What happens when a thing is gone        | Each function for [the scripts of a node](https://github.com/abdes/DroidNet/blob/3e4fb9b0c4f3257b2e83c063d0eda9442dc34dd2/projects/Oxygen.Engine/src/Oxygen/Scripting/Bindings/Packs/Scene/SceneNodeScriptingBindings.cpp) begins with it |
| Each word of a choice, once for each way | `MobilityToString` and `TryParseMobility`, in the same file                                                                                                                                                                               |
| The type of each function, as a text     | 336 texts. None is compared with what the C++ function takes                                                                                                                                                                              |

**What is missing there:**

- Mistakes are mostly answered and not raised
  ([#263](https://github.com/abdes/DroidNet/issues/263)).
- Physics has no definitions
  ([#270](https://github.com/abdes/DroidNet/issues/270)).
- The definitions have no comments. They say that `max_opacity` is a number, and
  not what it does.

One part shows the way out: the
[environment of a scene](../../src/Oxygen/Scripting/Api/Scene/SceneEnvironmentBindings.cpp)
lists the settings of the sky in one table, and the same few functions read and
write all of them. Only the names in that table are still typed by hand.

## The idea

**The declaration is the API. Clang reads the names in it, and C++ does the
rest.**

A C++ declaration says nearly everything about a function already. What the
language cannot hand to a program today are only the _names_: those of
functions, parameters, fields and words, and the comments. So this is all that
is generated. The types, the checks and the calls are ordinary C++, written
once.

```mermaid
flowchart LR
  api["Script API"] -->|declarations| generator["ScriptApi<br/>CodeGen"]
  engine["Engine<br/>settings"] -->|"fields, words"| generator
  generator -->|writes| names[("Names")]
  names --> bridge["Bridge"]
  api -->|functions| bridge
  bridge -->|rows| registry["Binding<br/>registry"]
  registry --> luau["Table oxygen"]
  registry --> definitions[("Definitions")]
```

From this follows:

- A new setting reaches the scripts without anybody writing it down again.
- A mistake is found and reported in one way, because there is only one place
  that does it.
- What is forgotten does not go unnoticed. What the bridge cannot translate does
  not compile.
- When C++ can hand out names by itself, only the generator goes. The API and
  the bridge stay as they are.

## Terms

- **Script API**: the C++ functions that scripts can call. They know nothing of
  Luau.
- **Handle**: what a script holds of a thing in the engine, as in
  [the script API](script-api.md#terms).
- **Gone**: a thing that was there, and that the game has removed.
- **Permit**: the first parameter of each function of the API. It names the
  phases in which the function may be called, and gives access to what belongs
  to them, such as the scene. Only the bridge can make one, and only in the
  right phase.
- **Settings**: a struct whose fields a script writes as a table.
- **Changes**: the fields of some settings that a script has named, and only
  these.
- **Mistake**: something that is wrong in the script, as opposed to something
  that the game does not have.
- **Names**: the generated files. They hold names and comments, and no
  behaviour.
- **Conversion**: how one C++ type becomes a value of Luau and back, and what it
  is called in the definitions.

## Design

### Parts

| Part                                                                                | Where it is                                         | It decides                                    | It refuses to                          |
| ----------------------------------------------------------------------------------- | --------------------------------------------------- | --------------------------------------------- | -------------------------------------- |
| **[Script API](../../src/Oxygen/Scripting/Api/README.md)**                          | `Scripting/Api`, one folder for each module         | Which functions there are, and what each does | Include a header of Luau               |
| **[ScriptApiCodeGen](../../src/Oxygen/Scripting/Tools/ScriptApiCodeGen/README.md)** | `Scripting/Tools/ScriptApiCodeGen`                  | How a C++ name is written in a script         | Know what a function does, or skip one |
| **Names**                                                                           | `Generated.*`, beside each header                   | Nothing. They are data                        | Hold behaviour                         |
| **Bridge**                                                                          | `Scripting/Bindings/Bridge`                         | How values, mistakes and phases are handled   | Know a single function or setting      |
| **Functions for Luau**                                                              | In the headers of the API, as `(lua_State*) -> int` | What works on the stack of Luau itself        | Repeat what the bridge can do          |
| [Binding registry](../../src/Oxygen/Scripting/Bindings/BindingRegistry.cpp)         | `Scripting/Bindings`                                | What is in the table `oxygen`                 | Care who has written a row             |
| [Definitions writer](../../src/Oxygen/Scripting/Bindings/LuauDefinitions.cpp)       | `Scripting/Bindings`                                | How the definitions look                      | Know a function by itself              |

The arrows between them point one way. The scene, physics and all other modules
stay as they are, and do not know that scripts exist.

### Script API: writing a function

A header for each area, with ordinary declarations:

```cpp
namespace oxygen::scripting::api::scene {

//! Hangs the node, with all below it, on `parent`, or makes it a root of the
//! scene when `parent` is nil. It stays where it is in the world, unless
//! `keep_place` is false.
auto SetParent(const ChangingTree& now, SceneNode& self,
  const OrNil<SceneNode>& parent, std::optional<bool> keep_place)
  -> Result<void, Refusal>;

//! The light of the node, or nil when it has none.
auto GetLight(const Asking& now, const SceneNode& self) -> std::optional<Light>;

}
```

And what they do, without a word about Luau:

```cpp
auto SetParent(const ChangingTree& now, SceneNode& self,
  const OrNil<SceneNode>& parent, const std::optional<bool> keep_place)
  -> Result<void, Refusal>
{
  const auto scene = now.Scene();
  const auto keeps_place = keep_place.value_or(true);
  auto new_parent = parent.value;
  if (scene == nullptr) {
    return Err(Refusal {});
  }
  const bool is_done = new_parent
    ? scene->ReparentNode(self, *new_parent, keeps_place)
    : scene->MakeNodeRoot(self, keeps_place);
  if (!is_done) {
    return Err(Refusal {});
  }
  return {};
}

auto GetLight(const Asking& /*now*/, const SceneNode& self)
  -> std::optional<Light>
{
  return self.HasLight() ? std::optional { Light { self } } : std::nullopt;
}
```

This is the whole work for two functions. The declaration is read like this:

| In C++                                                         | In a script                                                                                               |
| -------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------- |
| The namespace `api::math`                                      | The table `oxygen.math`                                                                                   |
| `QuatNormalize`                                                | `quat_normalize`                                                                                          |
| A constant right in `api`, such as `kTime` of the class `Time` | The object `oxygen.time`. Its functions take it as `self`                                                 |
| A parameter with the name `self`                               | A method of this handle: `node:set_parent(…)`                                                             |
| `GetName(self)`                                                | The property `node.name`. With `SetName(self, name)` beside it, a script can also set it                  |
| `GetSettings(self)` and `SetSettings(self, changes)`           | A property for each setting, such as `light.range`, and the method `light:set({ … })` for several at once |
| `std::optional<T>` as a parameter                              | It may be left out                                                                                        |
| `OrNil<Handle>` as a parameter                                 | A handle or `nil`. It has to be written, because both mean something                                      |
| A struct, or `Changes` of one                                  | A table. A name that the struct does not have is a mistake                                                |
| A `std::variant` of structs                                    | A table with what any of them has. What the present one does not have is a mistake                        |
| An enumerator such as `kRealtime`                              | The text `"realtime"`                                                                                     |
| The comment above it                                           | The comment in the definitions                                                                            |

So a script has one way to do each thing. What can be read is a property and not
also a function, and all settings of a thing are properties of its handle. Two
handles may each have a `GetName`: C++ tells them apart by `self`.

An assignment such as `light.range = 12` gives no answer. When the light is
gone, it does nothing, and the script goes on: this happens in a correct game.
So what the scene can refuse has no assignment: `node.parent` can only be read,
and `node:set_parent` answers. When a single setting can be refused, its
[view](#script-api-when-scripts-need-another-view) says so.

What it gives back says what can go wrong. There is no other way to say it, so
all areas say it alike:

| It returns           | A script gets                                                                                                        | When a handle that it was given is gone    |
| -------------------- | -------------------------------------------------------------------------------------------------------------------- | ------------------------------------------ |
| `bool`               | Whether it was done                                                                                                  | `false`                                    |
| `WhileThere<T>`      | The value. The [definitions](checking-scripts.md#the-definitions) say `T`, since a thing that is there always has it | `nil`                                      |
| `std::optional<T>`   | The value, or `nil` when the thing has none, such as a light. The definitions say `T?`                               | `nil`                                      |
| `std::vector<T>`     | A list                                                                                                               | An empty list                              |
| `Result<T, Refusal>` | The value, or `nil` and why the scene refuses. Without a value, `true`, or `false` and why                           | The same, with that as the reason          |
| `Result<T, Mistake>` | One of the above, or an error that stops it                                                                          | As for `T`                                 |
| `Result<T, Failure>` | Both: a mistake stops it, a refusal is an answer                                                                     | As for a refusal                           |
| Any other type       | The value                                                                                                            | The function has to know what it says then |

The function has these answers from the engine, and hands them on. A node knows
whether it is still there, and the scene knows what it allows. The bridge does
not ask before the call: it would be the same question twice, and an answer that
is not the engine's.

**The promise of a function to its author:** when it runs, all its arguments
have been read, they have the right types, each number is finite, and the phase
is right.

**Its promise to the script:** it does all that it says, or changes nothing and
says so. For settings, the engine keeps this promise already: they are set as a
whole, or refused as a whole.

### Script API: permits

Which phase allows what is [settled](script-api.md#when-what-is-allowed). Rows
of that table with the same phases become one type:

| Permit               | Phases                                     | For                                                              |
| -------------------- | ------------------------------------------ | ---------------------------------------------------------------- |
| `Asking`             | All five                                   | Reading, finding, loading, asking physics                        |
| `Changing`           | Fixed simulation, gameplay, scene mutation | Moving a node, changing what is on it, pushing a body            |
| `ChangingTree`       | Scene mutation                             | Making, removing and hanging nodes                               |
| `ControllingPhysics` | Gameplay, scene mutation                   | Putting a body on a node, teleport, characters, joints, vehicles |

Every function takes one first, and the generator refuses a function without it.
So nobody can forget to decide. The scene, the frame, physics and the assets are
reached through the permit and through nothing else.

A wrong permit is still possible: C++ does not stop a function that takes
`Asking` from moving the node that it was given. But the choice now stands in
the declaration, where a review sees it.

### Script API: when scripts need another view

Sometimes a struct of the engine is not quite what an author wants to write. The
header of the API then says so, in C++ that the compiler checks:

```cpp
//! What all lights have in common stands beside the rest, not in a table of
//! its own.
template <> struct ScriptView<SpotLightSettings> {
  static constexpr auto kBeside = &SpotLightSettings::common;
};

//! How a lamp flickers is for the renderer only.
template <> struct ScriptView<FlickerSettings> {
  static constexpr auto kHidden = std::tuple { &FlickerSettings::seed };
};

//! Nobody can ask for a boundary that is not valid.
template <> struct ScriptView<WorldBoundaryMode> {
  static constexpr auto kHidden = std::array { WorldBoundaryMode::kInvalid };
};
```

```cpp
//! Each place in the sky is for one light only.
template <> struct ScriptView<DirectionalLightSettings> {
  static constexpr auto kRefusable
    = std::tuple { &DirectionalLightSettings::atmosphere_light_slot };
};
```

A script reads this one as a property, and changes it only with `light:set`,
which answers.

Beside these three, a view can only name a `std::variant` of settings. What is
hidden has no line in the names, so the generated file is the list of what
scripts see. Nothing is ever hidden by itself. A field whose type has no
conversion stops the build (S8) until somebody has decided.

### ScriptApiCodeGen

It reads the headers of the script API with Clang, as one file that includes
them all, with the same include folders and definitions as the module. It
follows the types of the parameters to the structs and enumerations of the
engine, and writes one file of names for each area:

```cpp
// Written by ScriptApiCodeGen from Lights.h. Do not edit.
template <> struct Fields<oxygen::scene::SpotLightSettings> {
  using Settings = oxygen::scene::SpotLightSettings;
  static constexpr const char* kName = "SpotLightSettings";
  static constexpr auto kAll = std::tuple {
    Field<&Settings::range> { "range",
      "Maximum reach of the light in world units. …" },
    Field<&Settings::source_radius> { "source_radius",
      "Radius of the emission disk in world units. …" },
    // and so on
  };
};

inline constexpr auto kSceneLightGetKind
  = FunctionNames<For<const Light &>(&scene::GetKind)> {
      .name = "kind",
      .parameters = { "self" },
      .comment = "What kind of light it is. …",
    };

struct SceneLights {
  static constexpr const char* kPath = "scene";
  static constexpr auto kMembers = std::tuple {
    Property<kSceneLightGetKind> {},
    SettingProperties<kSceneLightGetSettings, kSceneLightSetSettings> {},
    // and so on
  };
};
```

It is easy to read, and a review of it shows exactly what scripts gain or lose.

**Its promises:**

- Every declaration in `api` gets its names, or the build stops and says why. It
  refuses two functions with one name for the same handle, templates, default
  arguments, a function without a permit, or without a comment, and a `Set…`
  without its `Get…`. An argument that may be left out is a `std::optional`,
  because the value of a default argument cannot be handed on.
- The same declarations give the same bytes, on every machine and in every
  configuration.
- It writes all its files or none (S14), and none when nothing has changed. So
  nothing is compiled again without need.

**When it needs Clang.** Beside the names stands a list: every file of the
engine that declares something they use, with its SHA-256, and the same for the
generator and for what it wrote. `Lights.h` is on it, and so is `SpotLight.h`.
The build compares this list first. That takes Python only. Clang is needed when
something on it is different, and not before.

```mermaid
flowchart TB
  build(["Build"]) --> same{"Are the files<br/>on the list<br/>the same?"}
  same -->|yes| compile["Compile"]
  same -->|no| clang{"Is Clang<br/>there?"}
  clang -->|no| stop["Stop: name the<br/>changed header"]
  clang -->|yes| read["Read the<br/>declarations"]
  read --> valid{"Is all of it<br/>allowed?"}
  valid -->|no| fault["Stop: header, line,<br/>what to use"]
  valid -->|yes| write["Write<br/>the names"]
  write --> compile
```

**What the compiler checks.** The generator does not know which types have a
conversion. So beside each field and parameter it writes a check for the
compiler, with a message that has the name and the type (S8). And should a name
be wrong in spite of all this, it stands beside the address of its field or
function, and does not compile.

**Comments.** The definitions have the whole comment of a function and of a
setting. A setting of the engine that has no comment appears without one.

### Bridge

One function, `CheckedCall`, stands between Luau and every function of the API,
whether a script calls it or uses a property. The compiler gives it the types,
and the names give it the rest. For each call it does the same, in this order:

1. Read each argument with the conversion of its type. A wrong type, an unknown
   name, an unknown word or a number that is not finite is a mistake, with the
   name of the function and of the argument (S3). For a name that is nearly
   right, the message says which one may be meant.
2. Is the phase one of the permit? If not, a mistake (S4).
3. Call the function.
4. Hand its value to the script, or raise its mistake.

Nothing has been changed before step 3. So a mistake never leaves something half
done, and a phase that is wrong is reported also when the crate is gone.

**Conversions** are the only code that knows both sides. There is one for each
kind of type, and not for each type: numbers, texts, vectors, rotations, asset
references, lists, optional values, enumerations, settings, changes and handles.
Each has three things: how to read, how to write, and the name in the
definitions. Since the same conversion reads a value and names its type, the
definitions cannot say something else than what is checked.

**Handles.** A type becomes a handle with one conversion that says what it is
called, and when two are the same. Each has a tag of Luau, so a check is a
comparison of numbers and not of names. Methods and properties are found through
one table for each handle, which is made from the rows when the machine starts.
A name that a handle does not have is a mistake, and never `nil` in silence. The
same holds for the tables of `oxygen`, which are closed once all areas are
registered.

**A script has one handle for each thing**, when the type gives its things an
identity: a node, a light, a camera, an identifier, a hash. Whoever hands over
the crate, it is the same handle, so it can be the key of a table. The bridge
remembers the handles that scripts hold, without keeping them. A new thing can
get the identity of one that is gone, for example in the next scene. So a handle
is only handed out again while its thing is there.

A table that a script gets from a handle, such as `light.shadow`, cannot be
changed: `light.shadow.bias = 1` would reach nothing, so it is an error.
`light.shadow = { bias = 1 }` changes the bias, and leaves the rest of the
shadow as it is.

**What comes later.** A function that has to load something takes a `Later<T>`.
This is [not built yet](#what-is-not-so-yet):

```cpp
//! Loads a material. `done` gets it in a later gameplay phase, or nil.
auto LoadMaterial(const Asking& now, const AssetKey& material,
  Later<Material> done) -> bool;
```

`Later` can be moved and used once, from any thread. It
[hands over in gameplay](script-api.md#functions-that-are-called-later), as the
module does today, and does nothing when the instance has ended (S6).

### What only Luau can express

C++ has no type for any number of values, or for a table that belongs to the
script. A function that needs one of these takes `lua_State*`, and says in its
comment what it is in Luau:

```cpp
//! Writes the values to the log, as information.
//! \luau (...any) -> ()
auto Info(lua_State* state) -> int;
```

It stands in the same header as the others, and has its name, its comment and
its place in the definitions in the same way (S15). It reads its own arguments,
and checks the phase itself, so it is for what cannot be done otherwise:

- `oxygen.script`, `oxygen.param` and `self.params`, which work on the tables of
  the script itself;
- `oxygen.events`, and the listeners of `oxygen.input` that are built on it;
- `oxygen.log`, which takes any number of values of any type;
- `is_finite`, which has to take the numbers that the bridge refuses;
- `*` of a rotation, which gives a rotation or a vector.

A type that only Luau has, such as the options of an event, is a constant of the
type `LuauType` in the same header.

**Operators.** `\operator Quat.__mul` in the comment of a function makes it what
Luau calls for `*`. It has no other name.

**Constants.** `inline constexpr Axes kWorld` is `oxygen.conventions.world`.
Scripts cannot change it.

### What the author of a script sees

The definitions have the comments of the engine, and physics is part of them:

```lua
export type LightSettingsInput = {
  --- Maximum reach of the light in world units. …
  range: number?,
  -- and so on
}

declare extern type Light with
  --- What kind of light it is. It decides which settings the light has. Can only
  --- be read.
  read kind: LightKind
  --- Maximum reach of the light in world units. …
  range: number
  --- How its shadows are made, when it casts any.
  read shadow: ShadowSettings
  write shadow: ShadowSettingsInput
  -- and so on
  --- Changes several settings together, and leaves the others as they are. …
  function set(self, changes: LightSettingsInput): (boolean, string)
end

declare extern type SceneNode with
  --- The light of the node, or nil when it has none. Can only be read.
  read light: Light?
  -- and so on
end
```

### Walk through: the storm dims a lamp

```mermaid
sequenceDiagram
  participant storm as Storm's script
  participant bridge as Bridge
  participant api as Script API
  participant scene as Scene
  storm->>bridge: 1. Set the light
  Note over bridge: 2. Values are right
  Note over bridge: 3. Phase is right
  bridge->>api: 4. SetSettings
  api->>scene: 5. Set as a whole
  scene-->>api: Done
  api-->>bridge: true
  bridge-->>storm: 6. true
```

1. In `on_gameplay`, the storm calls
   `lamp.light:set({ luminous_flux_lm = 200 })`.
2. `luminous_flux_lm` is a field of the settings, and 200 is a finite number. It
   is kept as a change.
3. `Changing` allows gameplay.
4. The function runs, with all of this settled.
5. It takes the present settings, applies the change, and sets them. The scene
   checks that the lamp is there, and whether the settings make sense together.
6. The script goes on.

**When the script is wrong (S3).** It has written `lumens = 200`. Step 2 looks
for `lumens` among the fields and does not find it. The script stops with a
[diagnostic](script-diagnostics.md) that names the function and the word. The
function was never called.

**When the value makes no sense.** It has written `luminous_flux_lm = -5`. The
number is finite, so step 2 lets it pass. In step 5 the scene refuses, and says
which field and why. The function returns this as a mistake. The rule stays
where it belongs, in the light.

**When the lamp is gone (S5).** A crane has knocked it over. The function runs,
and finds that the node has no light. The script gets `false`, and the reason.

### Walk through: a new setting

```mermaid
sequenceDiagram
  participant dev as Programmer
  participant build as Build
  participant generator as ScriptApiCodeGen
  participant names as Names
  dev->>build: 1. flicker_hz is new
  build->>generator: 2. SpotLight.h differs
  generator->>generator: 3. Read with Clang
  generator->>names: 4. One field more
  build->>build: 5. Compile
  build->>dev: 6. Definitions have it
```

1. The programmer adds `flicker_hz` to `SpotLightSettings`, with its comment.
2. `SpotLight.h` is on the list, and its hash is different.
3. Clang reads the declarations of the API again.
4. The names of the lights have one field more. The other files stay untouched.
5. The bindings of the lights are compiled again.
6. The storm can set `flicker_hz`, and the author finds it with its comment.

**When it fails (S8).** The programmer has made it a `FlickerCurve*`. There is
no conversion for a pointer. The build stops with
`SpotLightSettings::flicker is a FlickerCurve *, which scripts cannot have. Use a type that has a conversion, or write one`.

### What is not so yet

The code departs from this design in these places:

- **These areas are written by hand:** the script slots of a node, the
  environment, physics, content and input. Their mistakes are mostly answers
  ([#263](https://github.com/abdes/DroidNet/issues/263)), and physics has no
  definitions ([#270](https://github.com/abdes/DroidNet/issues/270)). The
  [plan](../../plan/script-api-migration.md) says when each of them moves.
- **There is no `Later<T>`.** It needs a design of its own first
  ([SR-04](../../ROADMAP.md#sr-04)), and content cannot move before.
- **`ControllingPhysics` is not there.** It comes with physics.
- **A refusal has no reason of its own.** Each says `NOT IMPLEMENTED YET #282`,
  until the scene gives one
  ([#282](https://github.com/abdes/DroidNet/issues/282)).
- **No test proves that a type without a conversion stops the build** (S8). The
  check is generated, and what the generator itself refuses is tested.

## Decisions

| #   | Decision                                                                                   | Why                                                                                                                                                                   | Rejected                                                                                                                                                                                                           |
| --- | ------------------------------------------------------------------------------------------ | --------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| D1  | Clang reads the names out of plain C++                                                     | The declaration is the only place where they are written. The compiler, the code editor and the reader see normal code                                                | **Macros**: a second language in each header, that hides what the code is. **Templates alone**: C++ cannot give them the names of parameters and fields, or the comments, so all of these are typed again as texts |
| D2  | The API is a set of functions of its own, in Scripting                                     | What a script may do is not what C++ may do: it needs a phase, and an answer for a thing that is gone. No other module has to know scripts                            | Mark the classes of the engine, as other engines do. The scene would know its scripts, and each change of it would change the API without a decision                                                               |
| D3  | Settings are the structs of the engine                                                     | They hold values only, and the engine checks them. A new one is there at once                                                                                         | Structs for scripts, copied field by field. This is the work that shall go                                                                                                                                         |
| D4  | Only names are generated                                                                   | Behaviour in ordinary C++ can be read, tested and debugged. A mistake in it is corrected once                                                                         | Generate the whole C function. The logic would then stand in the text templates of a tool, and in hundreds of copies                                                                                               |
| D5  | The phase is a parameter                                                                   | It cannot be forgotten, and a review sees it                                                                                                                          | A list of phases beside the function, or a check in its body. This is what is forgotten today                                                                                                                      |
| D6  | The engine answers for a thing that is gone                                                | Each call of the scene checks it already, and only the scene knows what it allows                                                                                     | The bridge asks before each call. The check is made twice, each write is slower, and the reasons are not those of the scene                                                                                        |
| D7  | A setting has the same name in a script as in the engine                                   | One thing has one name. The comment, the message of the engine and the script agree                                                                                   | A list of other names for scripts. The environment has one today, and 25 of its 49 names differ, as in `planet_radius_m` and `planet_radius_meters`                                                                |
| D8  | Each setting is a property of its handle, and `set` takes several as a table               | It is the shortest that a script can write, and a new setting needs no function. With `set`, the engine checks several together                                       | **Two functions for each setting**, as the lights had: each new one needs two more declarations. **Only a table**: a script then reads all settings to know one                                                    |
| D9  | The names are versioned, with a list of what they were made from                           | Who does not change the API needs no Clang. A review shows what scripts gain and lose                                                                                 | Write them in each build tree. Each user of the source would need LLVM. Compare times instead of hashes: after a checkout, they say nothing                                                                        |
| D10 | Python with libclang                                                                       | The repository has both, and three generators like this                                                                                                               | A tool in C++ on LibTooling. It needs the libraries of LLVM in the build, for the same names. The JSON that Clang can print: it has the whole engine in it, and its form is not promised                           |
| D11 | What works on the Luau stack is declared in the same header, with `lua_State*`             | Who asks what there is finds all of it in one place. The parameter shows that it is written by hand                                                                   | **A table of rows beside the header**: two places for one API. **Generate everything**: a language of its own, for a few functions                                                                                 |
| D12 | No description of the API in a data file                                                   | The C++ exists already, and a file beside it is a second truth                                                                                                        | A YAML file, as for the [scene schema](../../src/Oxygen/Data/Tools/SceneSchemaCodeGen/README.md). That one is the source of its code. It also covers only what a scene stores, and no functions, bodies or assets  |
| D13 | No library for bindings                                                                    | The phases, the things that are gone and the definitions would still be ours, and they are most of the work                                                           | [LuaBridge3](https://kunitoki.github.io/LuaBridge3/Manual), which supports Luau. It replaces step 1 and step 5 of the bridge, and still wants each name as a text                                                  |
| D14 | An assignment does nothing when the thing is gone, and what the scene can refuse has none  | That something is gone happens in a correct game, and [no script can prevent it](script-api.md#what-a-script-is-told). A refusal without an answer would go unnoticed | An error for both: scripts would ask before each line whether the thing is there. Silence for both, as a node had it                                                                                               |
| D15 | A folder for each module, with what is generated beside its header                         | The API is what one looks for. How a part of it was made is seen in its name                                                                                          | Folders for what is generated, and for what is written by hand                                                                                                                                                     |
| D16 | What a thing always has is not optional in the definitions: `WhileThere<T>`                | A script that holds a node need not ask in each line whether it has a name. What is gone happens, and is an answer                                                    | `T?` for all that can be `nil`. Correct scripts were full of errors, and their authors would switch the check off                                                                                                  |
| D17 | One handle for each thing                                                                  | Every game keeps tables by node: who is selected, who was hit                                                                                                         | A new handle for each answer, which are equal and still two keys. Such a table finds nothing, and nobody says why. Or an identifier to use as the key: a second way to name the same thing                         |
| D18 | An area that is a thing is an object, and one that is a collection of functions is a table | `oxygen.time` has fields as a node has, and `oxygen.math` has functions                                                                                               | Tables for all. What can be read would be a function there, and a field on a node                                                                                                                                  |
| D19 | An operator has no second name                                                             | [One way for each thing](script-api.md#how-the-api-is-made)                                                                                                           | `quat_mul` beside `*`                                                                                                                                                                                              |
| D20 | A property can be only set: `\write_only`                                                  | Something that is said to many things has no value to read. The checker and the running script both say so                                                            | A method `set_material`. The same thing would be a field on one surface and a method on many                                                                                                                       |

**The simplest alternative** is to go on by hand, and to share the helpers that
are written several times today. It removes the copies of a check. It does not
remove the names that are typed seven times, it gives physics no types, and the
next function can again forget its phase.

**Reflection of C++26** will hand out names without a tool. The
[proposal](https://isocpp.org/files/papers/P2996R13.html) is part of the
standard, but the compiler of the engine does not have it. The design is made
for that day: its input is plain C++, which is also what reflection reads. The
generator and its files are then deleted, and `Fields` and `FunctionNames` are
filled by the compiler. The API and the bridge do not change.

## Limits

| What                 | How much                                     | What it forces                                                                                                                                                                                                                                                                                          |
| -------------------- | -------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Functions            | 393 today, made for 1,000                    | One file of names for each area, so that a change compiles one area again                                                                                                                                                                                                                               |
| Kinds of handles     | 128 tags in one Luau machine                 | A handle for each kind of thing, and never for each setting. There are fewer than 40 kinds today                                                                                                                                                                                                        |
| A call from a script | Not slower than the one written by hand      | Measured with `translate`, on the same machine: 125 ns by hand and 109 now. [`run.py`](../../src/Oxygen/Scripting/Benchmarks/run.py) measures each function that has moved, and compares it with the last result. If a function that is called very often turns out slower, it takes `lua_State*` (S15) |
| Check of the list    | 0.5 s                                        | Python only, and only the files on the list. It runs when one of them has a new time                                                                                                                                                                                                                    |
| Reading with Clang   | Once for a change of the API or its settings | 0.9 s for the lights, and 4.4 s the first time, when no header is in memory. Nearly all of it goes to the headers of the scene. All areas are read as one file, so these headers are read once. If physics and content bring it above ten seconds, areas are read by themselves, at the same time       |
| Version of LLVM      | 23, as for `oxytidy`                         | The Python package for libclang is at 21, and works with LLVM 23. Both are updated together from now on                                                                                                                                                                                                 |
| Compiler             | MSVC compiles, Clang only reads              | A declaration must be good C++ for both. `clang-tidy` asks for the same today                                                                                                                                                                                                                           |
| Thread               | The engine's main thread, except for `Later` | The bridge needs no lock                                                                                                                                                                                                                                                                                |

## Proof

| Situation | Example                                                                                                                                                                        | How                                                  |
| --------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ | ---------------------------------------------------- |
| S1        | Given a function in a test API, when it is generated and built, then a script calls it, and the definitions have its type and comment                                          | Test of the generator, unit test                     |
| S2        | Given a struct with one more field, when the names are written, then one field is new, and nothing else                                                                        | Test of the generator                                |
| S3        | Given each kind of conversion, when a script gives a wrong value, then the error names function and argument, and the thing is as before                                       | Unit test for each conversion                        |
| S4        | Given each permit, when it is used in each of the five phases, then it is allowed exactly where the design says                                                                | Unit test, 4 × 5 cases                               |
| S5        | Given a handle whose thing is gone, when it is `self` or another argument, then the answer is the one of the return type, and nothing has changed                              | Unit test for each return type                       |
| S6        | Given an instance that has ended, when its `Later` is used on another thread, then nothing is called                                                                           | Unit test                                            |
| S7        | Given an area that has moved, when its definitions are compared with those before, then they differ only by comments and by what [Impact](#impact) names. `any` stands nowhere | Comparison of `oxygen.d.luau`                        |
| S8        | Given each kind of declaration that is refused, when it is built, then the message has the name, and the file and line when the generator finds it                             | Test of the generator, and one that must not compile |
| S9        | Given a setting that was renamed, when the examples are checked, then the line that uses the old name is reported                                                              | The test of today, on the examples                   |
| S10, S11  | Given a path without LLVM, when nothing has changed, then it builds. When `SpotLight.h` has changed, then it stops and names it                                                | Test of the generator                                |
| S12, S13  | Given names with a conflict or a change by hand, when it is built, then the files are again what the declarations say                                                          | Test of the generator                                |
| S14       | Given a declaration with an error, when it is generated, then no file has changed                                                                                              | Test of the generator                                |
| S15       | Given an area with functions of both kinds, when a script uses them, then it cannot tell them apart                                                                            | The coverage test of today                           |

For each area that moves, a
[benchmark](../../src/Oxygen/Scripting/Benchmarks/run.py) of its functions
belongs to it, against those that were written by hand.

### What it brings

| Lines written by a person                               | By hand | Declared |
| ------------------------------------------------------- | ------- | -------- |
| Lights                                                  | 1,436   | 255      |
| Cameras                                                 | 669     | 222      |
| `Core`                                                  | 3,346   | 1,929    |
| What events and scripts need of the engine, from `Core` | 0       | 970      |
| Shared by all modules: bridge and vocabulary            | 0       | 3,475    |

- The lights lose more than four fifths of their lines, and `Core` about an
  eighth. The gain is where there are settings, and `Core` has none. There it is
  in what a script is told: types, comments and mistakes come with each
  function.
- `Core` is the hardest module: it has constants, operators, values such as
  rotations, functions with any number of arguments, and events.
- 43 functions of the lights became five functions, a property of the node, and
  one property for each setting. 24 functions of the cameras became three, a
  property of the node, and the settings. What works for every kind of light,
  such as `light.affects_world = false`, needs no question about the kind.
- The definitions name mistakes before the script runs: a misspelled method, a
  misspelled setting and a text for a number.
- **A comment can get lost.** Clang does not see a `//!` comment when a
  `// TODO` with a `#` stands between it and the field. The setting then has no
  comment. The comment has to stand right above the field.

The outcome is reached when all of this is true:

- no file in the script API includes a header of Luau, and none has a macro;
- to add a setting to the engine changes no file that a person writes in
  Scripting;
- [#263](https://github.com/abdes/DroidNet/issues/263) and
  [#270](https://github.com/abdes/DroidNet/issues/270) are closed for all areas
  that have moved.

## Impact

**The amount of code**, for all areas together. The first column was counted
before the first one moved, the second is an estimate. It rests on what the
examples above need: about ten lines for a function, with its comment.

| Written by hand                                           | Before | After        |
| --------------------------------------------------------- | ------ | ------------ |
| Functions of the API, with their checks, tables and types | 15,500 | About 5,500  |
| Events, script, log, operators and the rest that stays    | 2,500  | 2,500        |
| Bridge                                                    | 0      | About 3,000  |
| **All**                                                   | 18,000 | About 11,000 |

So more than a third goes. This is not the main gain. What a new function costs
falls from the function, its checks, its row, its type and its tests for wrong
arguments to the function and its test. What a new setting costs falls to
nothing.

**What scripts notice when an area moves:**

- A mistake stops the script, where it was answered with `false` or `nil`
  before. This is what [the script API](script-api.md#what-a-script-is-told)
  asks for.
- Settings get the names of the engine (D7): `planet_radius_m` for
  `planet_radius_meters`. Those of the automatic exposure stand in a table
  `exposure`, without their long prefix. The old names go, without a message.
  The scripts of the showcase are changed with them.
- The lights lose all their functions but those that attach and detach one (D8).
  `node.light.range = 12` takes the place of `light_set_range`,
  `node.light ~= nil` that of `has_light`, and `node.light.kind` that of
  `light_type`.
- The cascades of a directional light stand in a table `cascaded_shadows`, as in
  the engine, and their `split_mode` is a word and no number.
- Every `get_…` of a handle that needs no argument becomes a property, and the
  function goes. Today a node has both for some.
- The cubemap of the sky is given as the texture itself, and not as its number.
- A mask can use all of its 32 bits.
- Physics is checked before a script runs. This may find mistakes in scripts
  that seemed to work.

**What changes in the engine**, with each area or with the last one:

- [Script API](script-api.md): the list of what is not so yet gets shorter.
- [Checking scripts](checking-scripts.md): physics gets its definitions.
- [Guide to the bindings](../../src/Oxygen/Scripting/Bindings/README.md): its
  second half explains the areas that are written by hand, and goes with the
  last of them.
- Tests that expect `false` for a mistake expect an error.

**What goes:** the hand-written functions, rows and texts of types in the packs
for scenes, content and physics, the parsers and texts for words, the checks of
phases in each file, and the parts of core and input that are not named
[above](#what-only-luau-can-express).

**What does not change:** cooked content, the format of scripts, and every
module outside of Scripting.

## Reference

**How names are written.** `UpperCamelCase` becomes `snake_case`, and so does an
enumerator without its `k`: `SetLocalPosition` is `set_local_position`,
`kAabbClamp` is `"aabb_clamp"`. Fields and parameters have this form already.
Two that become the same name are refused.

**What stops the build**, and what to do instead. The last one is found by the
compiler, and the others by the generator:

| Declaration                              | Instead                                                 |
| ---------------------------------------- | ------------------------------------------------------- |
| Two functions with one name for a handle | Two names, or a `std::variant` as the parameter         |
| A `Set…` without its `Get…`              | Add it, or use another name                             |
| `lua_State*` without a type in Luau      | A line `\luau (...any) -> ()` in the comment            |
| A default argument                       | `std::optional`                                         |
| A template                               | A function for each type                                |
| No permit                                | One of [the four](#script-api-permits)                  |
| No comment                               | A comment. It is the only help that an author gets      |
| Two enumerators with the same value      | Hide one in a `ScriptView`                              |
| A type that has no conversion            | Hide the field, use another type, or write a conversion |

**The conversions.** Those with an area in the last column come with it:

| C++                         | Luau                            | Checked                                                             | There                          |
| --------------------------- | ------------------------------- | ------------------------------------------------------------------- | ------------------------------ |
| `bool`                      | `boolean`                       | Only `true` and `false`                                             | Yes                            |
| `float`, `double`           | `number`                        | Finite                                                              | Yes                            |
| Integers up to 32 bits      | `number`                        | Whole, and in the range of the type, all 32 bits of a mask included | Yes                            |
| Integers of 64 bits         | None                            | They are [not exact in Luau](script-api.md#limits)                  | Yes                            |
| `std::string`               | `string`                        | A number is not a text                                              | Yes                            |
| `Vec3`                      | `vector`                        | Finite                                                              | Yes                            |
| `Quat`                      | `Quat`                          | Finite, and not zero                                                | Yes                            |
| `AssetKey`                  | `string`                        | The text of an asset reference                                      | With content                   |
| `ResourceKey`               | The handle of the resource      | The kind                                                            | With content                   |
| Enumeration                 | Its words, such as `"realtime"` | One of them                                                         | Yes                            |
| Settings, `Changes` of them | Table                           | Every name is known, and every value is right                       | Yes                            |
| `std::vector<T>`            | `{ T }`                         | Each value. A list without holes                                    | Yes                            |
| `std::optional<T>`          | `T?`                            | As for `T`                                                          | Yes                            |
| `WhileThere<T>`             | `T`                             | Only given to a script                                              | Yes                            |
| `OrNil<Handle>`             | The handle, or `nil`            | That the script has written one of them                             | Yes                            |
| `MayLeaveOut<T>`            | As for `T?`                     | That it is not a written `nil`                                      | Yes                            |
| `std::variant` of settings  | Table                           | As for settings, and that the present kind has them                 | Yes                            |
| `std::variant<A, B>`        | `A \| B`                        | Two that look the same in Luau are refused by the compiler          | Yes                            |
| Handle                      | Its name, such as `SceneNode`   | The kind                                                            | Yes                            |
| `Callback<T>`               | `(value: T) -> ()`              | It is a function                                                    | Yes                            |
| `Later<T>`                  | `(T?) -> ()`                    | It is a function                                                    | [Not yet](#what-is-not-so-yet) |
