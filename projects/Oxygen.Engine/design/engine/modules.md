# Modules

- **Purpose:** How a part joins the engine, when it is called, how it finds the
  others, and how it leaves.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** 2026-12-24

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

Everything that a game is made of joins the engine in the same way: input,
physics, scripts, the renderer, and the game itself. A module says in which
[phases](frame.md) it wants a turn, and how early in them. When it fails, it is
taken out and the others go on. Whoever writes a module can say that the game
makes no sense without it. Then the engine stops, in order, and says why.

## Why

Somebody wants the harbour to count crates. They have a finished engine, and do
not want to change it. Their counter needs a turn in each frame, after the crane
has moved. It must be found by the panel that shows the number. It adds a
command that sets the number back to zero.

Then the counter has a bug. The harbour should still be there, without a number.
And the command must be gone too: it would set back a counter that is no longer
there.

With the input it is different. If it fails, there is a picture, but nobody can
play. To go on would only hide that something is wrong.

## What happens

| #   | Situation                                             | What happens                                                                        |
| --- | ----------------------------------------------------- | ----------------------------------------------------------------------------------- |
| M1  | The counter joins                                     | It gets the engine, can refuse, and has its first turn in the next phase it wants   |
| M2  | It refuses, because a file is missing                 | It never becomes part of the engine, and whoever added it is told                   |
| M3  | It must come after the scripts                        | It has a higher number than they have                                               |
| M4  | Two modules have the same number                      | The one that joined first comes first                                               |
| M5  | A panel needs the renderer, which joins later         | It asks to be told, and is told                                                     |
| M6  | The counter raises an error                           | It leaves after the phase, with its commands. The log names it and the error        |
| M7  | The counter cannot read one crate, and can go on      | It reports the crate, and stays                                                     |
| M8  | A module that is critical fails                       | The engine stops [in order](start-and-stop.md), and the program ends with a failure |
| M9  | A second renderer joins, or somebody takes its number | The program ends at once with a message. It was put together wrongly                |
| M10 | The engine stops                                      | Modules leave in the opposite order, the last one first                             |

## The idea

**The engine knows modules only by what they say about themselves.**

- A module says its name, its number, its phases, and whether it is critical.
  The engine asks nothing else, and has no special case for a module that it
  knows.
- Whatever a module registers through the engine goes when the module goes.

```mermaid
stateDiagram-v2
  [*] --> Asked: added
  Asked --> [*]: refuses
  Asked --> Working: accepts
  Working --> Leaving: error,<br/>or engine stops
  Leaving --> [*]: destroyed
```

## Terms

- **Module**: an object that the engine owns and calls in the phases it has
  chosen.
- **Priority**: a number. In each phase, the module with the lowest one begins.
- **Critical**: the game makes no sense without this module. Whoever writes the
  module says so.
- **To fail**: to let an exception out of a phase, or to report an error of the
  module.
- **Attached**: accepted, and part of the engine.

## Design

### Parts

| Part                                                      | It decides                                      | It refuses to                             |
| --------------------------------------------------------- | ----------------------------------------------- | ----------------------------------------- |
| [Module](../../src/Oxygen/Core/EngineModule.h)            | Its phases, its priority, and if it is critical | Know which other modules there are        |
| [Module manager](../../src/Oxygen/Engine/ModuleManager.h) | Who is called when, and who has to leave        | Decide how bad the failure of a module is |
| [Frame context](../../src/Oxygen/Core/FrameContext.h)     | Which errors were reported, and by whom         | Act on them                               |
| [Engine](../../src/Oxygen/Engine/IAsyncEngine.h)          | What a module can reach                         | Hand out the inside of the loop           |

What they promise:

- A module is called only between `OnAttached` and `OnShutdown`, only in the
  phases that it has named, and only on the main thread.
- `OnShutdown` is called once for each module that was attached, also after it
  has failed. Right after it, the module is destroyed.
- When one module fails, all others of this phase have their turn first.
- After a module has gone, no command of it can be called.

### Joining

Whoever puts the program together makes the module and gives it to the engine.
Then, in this order:

1. The engine checks the priority against [the reserved ones](#the-order) (M9).
2. `OnAttached` is called with the engine. Here a module prepares itself. When
   it returns `false`, it is destroyed, and the caller gets `false` (M2).
3. It registers its console variables and its commands. The engine remembers
   which commands were registered, and by whom.
4. It is called from the next phase on that it takes part in (M1).
5. Whoever wanted to know is told (M5).

Modules join between frames, usually before the first one. The
[host](../runtime/host.md) offers a call for a module that the application
cannot do without: when it refuses, the program does not start.

### The order

In a phase, modules begin in the order of their priorities, the lowest first.
Usual modules take something between the ones of the engine:

| Priority       | Module                                                                 | Why there                                                                                 |
| -------------- | ---------------------------------------------------------------------- | ----------------------------------------------------------------------------------------- |
| 0              | Commands, [input](../../src/Oxygen/Input/Docs)                         | All others should see their effect in the same frame                                      |
| 1              | [Scripts](../scripting/README.md)                                      | They decide what the others then do                                                       |
| 500            | The main module of an application, by custom                           |                                                                                           |
| 1000           | The debug panels                                                       |                                                                                           |
| Fourth to last | What [remembers movement](../../src/Oxygen/SceneSync) for the renderer | It keeps what has been decided, directly before it is needed                              |
| Third to last  | [Physics](../physics/scene-and-simulation.md)                          | It steps after the scripts have pushed, and then writes to the nodes where the bodies are |
| Second to last | What tells the [observers of the scene](../../src/Oxygen/SceneSync)    | All changes of the phase have been made                                                   |
| Last           | [The renderer](../vortex/README.md)                                    | It draws what the others have left                                                        |

Except for 0, 500 and the one of physics, these numbers are reserved: nobody
else can have them, and the modules that they belong to can have no other.
Otherwise a new module could move in between without anybody noticing.

There is one exception to the order. In `kPreRender` the renderer waits until
all others have finished, also those that had to wait for something. It needs
what they prepare. Without a renderer, as on a server, the others have their
turn all the same.

What the order means when a module has to wait is in the
[execution model](execution-model.md#the-turn-of-a-module).

### Finding each other

A module can ask the engine for another one by its type. The answer can be
"nobody", and the module must live with it: the panel then shows no number.

It asks each time when it needs the other one, and does not keep the answer. The
other one can have failed since. If it has to do something at the moment when
another one joins, it asks to be told, and says if it wants to hear about those
that are there already (M5). What it gets back is a token. When the token goes,
nobody calls it any more.

For the work of a frame, modules do not look for each other. They leave results
in the frame context or in the scene, and the next one finds them there. So the
renderer draws what a script has moved, and neither knows the other.

### When a module fails

An exception that leaves a phase, and a call to `ReportError`, mean the same:
**I cannot go on.** The others of the phase have their turn. Then the engine
takes the module out (M6):

1. Its commands go first, because each of them reaches into the module.
2. `OnShutdown` is called, and the module is destroyed.
3. The next phase begins without it.

**`ReportContentError` means something else**: one crate is damaged, and I can
go on (M7). The module stays, and the error is kept so that it can be shown. A
script with a bug is of this kind. The scripts would be of little use if one of
them could take the others along.

**A critical module cannot be taken out** (M8). The engine ends this phase,
begins no other, and
[stops as if it had been asked to](start-and-stop.md#stopping). The log names
the module and the error, and the program ends with an exit code that says that
it failed.

Who is critical is said by whoever writes the module, and by nobody else. The
engine cannot know if a game can do without its counter.

### Walk through: the counter fails

```mermaid
sequenceDiagram
  participant counter as Counter
  participant manager as Module manager
  participant commands as Commands
  participant panel as Panel
  manager->>counter: 1. gameplay
  counter--xmanager: 2. exception
  Note over manager: 3. others finish<br/>the phase
  manager->>commands: 4. take back<br/>"crates.reset"
  manager->>counter: 5. OnShutdown,<br/>destroyed
  Note over panel: 6. asks for the<br/>counter: nobody
```

1. In frame 812, the counter has its turn.
2. It divides by the number of ships, and there are none.
3. Physics comes after it in the same phase, and does not notice.
4. A player who types `crates.reset` is told that there is no such command.
5. The log has a line with the name of the module and the text of the exception.
6. In `kGuiUpdate` of the same frame, the panel finds no counter and shows no
   number. The harbour goes on.

**When the counter is critical**, step 3 is the last one of the game. The engine
stops, all modules have their `OnShutdown`, settings are saved, and the program
ends with a failure.

### What is not so yet

The code departs from this design in these places:

- **The failure of a critical module has no effect** (M8)
  ([#275](https://github.com/abdes/DroidNet/issues/275)). It is logged. The
  module stays, and has its turn again in the next frame, where it usually fails
  again. Its error is kept, and the list grows with each frame.

## Decisions

| #   | Decision                                                | Why                                                                                      | Rejected                                                                                                       |
| --- | ------------------------------------------------------- | ---------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------- |
| D1  | The game is a module like any other                     | What the engine's own modules can do, everybody can do                                   | A class "game" with functions that the engine calls. Its order among the others would be fixed                 |
| D2  | A number gives the order                                | It can be read, compared, and checked when a module joins                                | "After the scripts, before physics". It needs names of others in each module, and can go in a circle           |
| D3  | A module that fails is taken out                        | It is in a state that nobody has thought of. Its next turn could destroy what is healthy | Go on calling it. End the program, the simplest: a panel would then end a game                                 |
| D4  | Whoever writes a module says if it is critical          | Only they know                                                                           | The engine or the host decides, for example for the renderer. A server without pictures would be stopped by it |
| D5  | When a critical module fails, the engine stops in order | Settings are saved, files are closed, and whoever started the program learns why         | Go on, as if nothing were. Or end at once: what the player has done would be lost with it                      |
| D6  | The engine takes back the commands of a module          | A module that has failed cannot be trusted to clean up                                   | Each module does it itself. One that is forgotten calls into an object that is gone                            |
| D7  | A mistake in how a program is put together ends it      | It is there at each start, and the developer sees it at the first one                    | A warning. The order would be wrong, and nobody would look into the log                                        |

## Limits

- **A few dozen modules.** Who takes part in which phase is worked out only when
  a module comes or goes. In a frame it is a walk along a list.
- **No joining and leaving in the middle of a phase.** The list of the phase is
  made before it begins. A module that should go has to report an error, or wait
  until the frame is over.

## Reference

| A module has                                   | For                                               |
| ---------------------------------------------- | ------------------------------------------------- |
| `GetName`, `GetPriority`, `GetSupportedPhases` | What it says about itself. It has to have them    |
| `IsCritical`                                   | `false`, unless it says otherwise                 |
| `OnAttached`, `OnShutdown`                     | Its first and its last call                       |
| `RegisterConsoleBindings`, `RegisterCommands`  | Its variables and commands, once                  |
| `ApplyConsoleCVars`                            | Reading its variables, at the start of each frame |
| `OnSessionBegin`, `OnSessionEnd`               | [Sessions](pause-and-sessions.md#sessions)        |
| `TicksWhenPaused`                              | [Pause](pause-and-sessions.md#who-goes-on)        |
| `OnInput`, `OnGameplay`, …                     | One for each phase in which it can take part      |
