# Input assets

- **Purpose:** What a cooked action and a cooked mapping context hold, and how
  they become input that a game can use.
- **Status:** Built.
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

A game does not ask whether the space bar is down. It asks whether the player
wants to jump. An _action_ is such a wish, as an asset. A _mapping context_ is
another asset, which says which keys mean which actions, for one situation:
walking, steering, a menu. Both are loaded like any other asset. To be used,
they are turned into objects of the running input system, once for the whole
game.

How they are made from a text is [cooking input](../cooking/input.md). What an
action, a mapping and a trigger do while the game runs is in the guide of the
[input module](../../src/Oxygen/Input/README.md).

## Why

On the deck, E opens a hatch. At the wheel, E sounds the horn. In the menu, E
does nothing. The code that opens the hatch and the script that sounds the horn
are by different people, and neither wants to know about the other, nor about E.

If the code asked for the key, both would react at the wheel. And each game, and
each test, would have to be changed when a designer prefers F.

So the designer writes down who means what, and when. This must reach the
running game with the scene that needs it: who enters the ship gets the keys of
the ship, without a line of code for it.

## What happens

| #   | Situation                                       | What happens                                                                          |
| --- | ----------------------------------------------- | ------------------------------------------------------------------------------------- |
| S1  | A scene starts                                  | The contexts that it lists are loaded and active before the first frame               |
| S2  | The player takes the wheel                      | A script activates the context for steering. It lies above walking, and E is the horn |
| S3  | Two contexts map the same action                | It is one action. Whoever listens to it hears both                                    |
| S4  | Two sources each have an action `Jump`          | They are two actions. Names are for people                                            |
| S5  | A pak changes the keys of a context             | The context has the same key as before, so the scene starts the new one               |
| S6  | A context is damaged, or names an unknown key   | It is not loaded. The scene starts without it, and reports it. Other contexts work    |
| S7  | An action that a context names is missing       | The same: no half of a context is ever active                                         |
| S8  | A script activates a context that nobody loaded | It gets "no", and the log says what to do                                             |
| S9  | A tool lists all contexts of the game           | It gets names and priorities, without loading anything                                |

## The idea

**The asset says what is meant. The input system knows what is happening.**

- An asset never changes. Whether a key is down is known to the live object that
  was made from it.
- An action is known by its key, everywhere: in the asset, in the input system,
  in a script. So there is one live object for each action asset, however many
  contexts use it.
- The asset does not say when it is active. That belongs to the scene, or to the
  game.

```mermaid
flowchart LR
  scene(["Scene"]) -->|starts| context["Context<br/>asset"]
  context -->|names| action["Action<br/>asset"]
  context -->|becomes| livec["Live<br/>context"]
  action -->|becomes| livea["Live<br/>action"]
  livec -->|drives| livea
  livea -->|read by| game(["Game<br/>code"])
```

## Terms

- **Action**: something the player can want, with a value: yes or no, a number,
  or two numbers.
- **Mapping**: one key, button or axis that drives one action, with triggers, a
  scale and a bias.
- **Trigger**: the condition under which a mapping counts, such as "pressed" or
  "held for half a second".
- **Mapping context**: a list of mappings that are switched on and off together.
- **Slot**: the name of a key, a button or an axis, such as `Space` or
  `MouseXY`.
- **Live**: made for the running input system, with a state that changes.
- **Hydrate**: make the live context of an asset.

## Design

### Parts

| Part                                                                           | It decides                                       | It refuses to                     |
| ------------------------------------------------------------------------------ | ------------------------------------------------ | --------------------------------- |
| [Records](../../src/Oxygen/Data/PakFormat_input.h)                             | What an action and a context can say             | Hold a state                      |
| [Action loader](../../src/Oxygen/Content/Loaders/InputActionLoader.h)          | Whether an action is well formed                 | Know who uses it                  |
| [Context loader](../../src/Oxygen/Content/Loaders/InputMappingContextLoader.h) | Whether a context is, and which actions it needs | Leave out a mapping that is wrong |
| [Hydration](../../src/Oxygen/Content/InputContextHydration.h)                  | Which live objects are made, and which exist     | Add or activate the context       |
| [Input system](../../src/Oxygen/Input/InputSystem.h)                           | Which contexts are active, and in which order    | Know that there are assets        |
| [Scene start](../runtime/scene-instantiation.md#where-the-game-begins)         | Which contexts a scene begins with               | Stop the scene for a missing one  |

What they promise:

- **A loaded context** is right as a whole. Each slot exists on this platform,
  each trigger is of a known kind with a time that the engine can count, and
  each action that it names is loaded too. Nobody checks this again.
- **Hydration** gives a complete live context, or none, and then it has changed
  nothing. If the context is in the input system already, it gives that one.
- **The input system** has at most one context, and one action, for each key.

### What an action holds

Its name, the kind of its value, and two choices:

- **Whether it consumes.** When E opens the hatch, nothing below may react to
  the same E. What counts as the same is decided by the
  [input module](../../src/Oxygen/Input/Docs/mappings.md#consumption).
- **How several mappings add up.** Two keys for "forward" shall not make the
  player twice as fast; W and S together shall cancel out. The strongest one
  wins, or they are
  [summed](../../src/Oxygen/Input/Docs/actions.md#several-bindings-one-action).

An action does not say which key it belongs to. So a game can be written, and
tested, before anybody has thought of keys.

### What a context holds

Its name, a priority, and its mappings in order. The order counts: a mapping
that consumes stops those after it. Each mapping has its slot by name, its scale
and bias, and its triggers.

The slot is a name and not a number, because the numbers of keys belong to the
platform and change with it. The loader asks the
[platform](../../src/Oxygen/Platform/Input.h) for each name (S6).

The **priority** is the one that is used when nobody gives another. A scene
gives one for each context that it starts.

Some triggers need another action: a chord waits for it, a chain follows it, a
combo is made of several. These actions are references like that of the mapping
itself, and are loaded too.

### From asset to live object

1. The context is loaded, and with it
   [every action that it names](asset-loader.md#dependencies).
2. Hydration looks for each action in the input system. If it is there, it is
   used (S3). If not, it is made.
3. It makes the mappings with their triggers.
4. Only when all of this has worked, the new actions are given to the input
   system.
5. The caller adds the context with a priority, and activates it.

The last step belongs to the caller, because only the caller knows when. Adding
says that it exists, activating that it counts. A context that is switched off
[ends what it held](../../src/Oxygen/Input/Docs/mappings.md#activation), so
nobody runs on after a menu has opened.

### Who starts a context

| Who              | When                                                                  | Priority                    |
| ---------------- | --------------------------------------------------------------------- | --------------------------- |
| The program      | When a scene is shown                                                 | Its own choice              |
| The scene        | When it is shown (S1)                                                 | The one in the scene's list |
| A script         | [`activate()`](../scripting/input-scripting-api.md#sets-of-keys) (S2) | The one of the context      |
| Code of the game | Whenever it likes                                                     | Its own choice              |

All of them count until the next scene is shown. That one
[begins with an empty input](../runtime/host.md#the-keys-of-a-scene).

Nothing starts by itself, only because it is in a pak. A context that a script
names is loaded with the scene, if it is a
[parameter of the script](../scripting/script-parameters.md). If it is not
loaded, activating it fails at once (S8). Loading it then would take a moment,
and in that moment the script might have switched it off again.

The input system looks at the keys once in a frame, before all game code. So a
context that game code starts counts from the next frame.

### Walk through: at the wheel

```mermaid
sequenceDiagram
  participant script as Script
  participant hydrate as Hydration
  participant input as Input system
  Note over script: The player takes<br/>the wheel
  script->>hydrate: 1. Steering context
  hydrate->>input: 2. Is Horn there?
  input-->>hydrate: No
  Note over hydrate: 3. Makes Horn<br/>and the mappings
  hydrate->>input: 4. Horn
  hydrate-->>script: Live context
  Note over script,input: 5. The script adds the context<br/>with 200, and activates it
```

1. The script activates `Steering`, which came with the scene.
2. The context maps E to `Horn`. The input system does not have this action yet.
3. Hydration makes it, and the mappings.
4. Everything worked, so the input system gets `Horn`.
5. The context is added with its priority of 200, above `Walking` with 100. The
   next E sounds the horn. `Horn` consumes, so the hatch stays closed.

**When it fails (S7).** A pak was made without `Horn`. The context cannot be
loaded, since an action that it needs is missing, and the log names both. The
script is told "no" and can say so on the screen. Walking still works, and the
input system holds nothing of the steering.

## Decisions

| #   | Decision                                        | Why                                                                                   | Rejected                                                                                                         |
| --- | ----------------------------------------------- | ------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------- |
| D1  | Actions and contexts are assets                 | They are named, replaced by a patch, and shared by scenes                             | A part of the scene. Two scenes with the same keys would each have a copy                                        |
| D2  | Actions are known by their key                  | Two people may both think of "Jump"                                                   | By name. The second `Jump` would silently become the first                                                       |
| D3  | A context is complete, or not there             | A player who can walk but not stop is worse off than one who cannot walk and sees why | Leave out the mapping that is wrong                                                                              |
| D4  | An asset does not say that it starts            | Which keys count at the start is a fact of the scene                                  | A flag "active at start" in the context. Whatever was mounted would be active, also what belongs to another game |
| D5  | Everything about a context is in its one record | It is small, and nobody shares a part of it                                           | Tables of their own, as for scripts. They pay for large data that is shared                                      |
| D6  | Hydration is a function of the content module   | Scenes, scripts and tools need the same                                               | In the input module, which would then have to know assets, or in each of them                                    |
| D7  | Activating a context that is not loaded fails   | The script knows at once what is true                                                 | Load it and activate it later. It could come after the script has changed its mind                               |

## Limits

- **Slots** are those of keyboard and mouse. What input
  [cannot do yet](../../src/Oxygen/Input/README.md#capabilities-and-known-limits)
  is listed by the module.
- **A time** in a trigger goes up to 126 years, the longest that can be counted
  in nanoseconds without care.
- **Names** have no limit of their own.
- **While the game is paused**, the input goes on, and gameplay does not. Only a
  C++ module that asks to run while paused hears a key then. Scripts do not, so
  a script cannot open a pause menu by a key, or leave it.

## Reference

The records are in [PakFormat_input.h](../../src/Oxygen/Data/PakFormat_input.h).
They follow each other without gaps:

```text
InputActionAssetDesc              51 bytes
text                              its name

InputMappingContextAssetDesc     102 bytes
  InputActionMappingRecord        48 bytes, for each mapping
  InputTriggerRecord              74 bytes, for each trigger
  InputTriggerAuxRecord           32 bytes, for each step of a combo
text                              its name, and the slots
```

- A mapping names its triggers as a range of the list of triggers, and a combo
  its steps in the same way.
- The numbers in `fparams` and `uparams` of a trigger are: the time to hold, or
  the longest time of a tap; the interval of a pulse; the longest delay of a
  chain. The first of `uparams` says whether a chain needs its action held.
- A context has a field for flags. None is defined, and a reader refuses any.

`IAssetLoader::EnumerateMountedInputContextsAsync` gives the list of S9: for
each context its key, its source, its name and its priority. Of a context that
is in several mounts, it gives the one that would be loaded.
