# Script instances

- **Purpose:** What a script may do, when the engine calls it, and how it ends.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** 2026-12-29

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

The harbour has two cranes, and both run the script `crane`. Each of them is an
instance of its own: it knows its node, has its own speed, and remembers its own
things. The engine tells it when it starts, calls it in every frame, and tells
it when it ends. If one crane fails, it stops, and the other one goes on.

How the script got onto the crane is [starting scripts](starting-scripts.md).
Where the speed comes from is [script parameters](script-parameters.md).

## Why

The crane looks for its hook once, and then turns in each frame. If the engine
only knew "each frame", every script would begin with the question: is this the
first time? The first scripts were full of such flags.

The crane also listens: when a key is pressed, it sounds its horn. Then the
crane is taken away, and somebody presses the key. Who is there to forget the
horn? If the script had to do it, half of the scripts would not, and a crane
that is gone would go on sounding.

And two scripts on one crane, one that turns it and one that moves a camera
along, must run in the same order in every run. Otherwise the camera is one
frame behind, on some days.

## What happens

| #   | Situation                                        | What happens                                                                                    |
| --- | ------------------------------------------------ | ----------------------------------------------------------------------------------------------- |
| I1  | The scene runs for the first time                | Every script that is ready starts. Only then does the first of them work                        |
| I2  | One script must run before another               | The slot says so with a number. The lower one is first                                          |
| I3  | A key is pressed that the crane listens to       | Its function is called in the same frame, after the scripts have done their work for this phase |
| I4  | A crane fails while it turns                     | It stops, and this is [reported](script-diagnostics.md) once. All others go on                  |
| I5  | A crane is destroyed, or its script is taken off | The script is told, and nothing listens for it any more                                         |
| I6  | The file of the script is saved                  | [Its instances end, and new ones start](reloading-scripts.md). They do not remember anything    |
| I7  | A tool or another script changes the speed       | The crane goes on without a new start. When it reads the speed the next time, it is the new one |
| I8  | The load that the crane points at is destroyed   | The crane still has the node, and can ask whether it is alive                                   |
| I9  | Another scene is shown, or the session ends      | All instances end. After a session, nothing that a script has stored is left                    |
| I10 | The game is paused                               | Nothing turns. Only [one hook](#hooks) still runs                                               |
| I11 | A script is switched off, and on again           | It gets no hooks and hears nothing in between. Then it goes on where it was                     |

## The idea

**One slot is one instance, and the engine ends whatever the instance has
begun.**

- An instance starts once, works, and ends once. The script has one function for
  each of these, and writes only those that it needs.
- What an instance listens to belongs to it. It cannot leave anything behind.

```mermaid
stateDiagram-v2
  [*] --> Ready: slot has code
  Ready --> Started: on_start
  Started --> Started: each frame
  Started --> Off: switched off
  Off --> Started: switched on
  Off --> Ended: on_destroy
  Started --> Ended: on_destroy
  Ready --> Faulted: error
  Started --> Faulted: error
  Faulted --> Ended: no hook
  Ended --> Ready: new code
  Ended --> [*]
```

## Terms

- **Slot**: a place on a node for one script, with its order and its values. A
  node has as many as it needs.
- **Instance**: one slot while it runs. In a script, it is `self`.
- **Hook**: a function of the script that the engine calls, such as `on_start`.
- **Faulted**: an instance that raised an error. It gets no hooks any more.
- **Listener**: a function that is called when an event happens, for example
  when an input action triggers.

## Design

### Parts

| Part                                                                         | It decides                                                   | It refuses to                        |
| ---------------------------------------------------------------------------- | ------------------------------------------------------------ | ------------------------------------ |
| [Scripting component](../../src/Oxygen/Scene/Scripting/ScriptingComponent.h) | Which slots a node has, with their code, order and values    | Run anything                         |
| [Scripting module](../../src/Oxygen/Scripting/Module/ScriptingModule.h)      | Which instances there are, and when each hook runs           | Know where the code came from        |
| [Events](../../src/Oxygen/Scripting/Bindings/EventRuntime.h)                 | Who hears an event, and to which instance a listener belongs | Call a listener of an ended instance |
| [Input bridge](../../src/Oxygen/Scripting/Input/InputScriptEventBridge.h)    | Which event an input action becomes                          | Decide who may hear it               |

The component is part of the scene and knows nothing of Lua. The module follows
the scene: it is told when a slot gets code, changes or goes.

What they promise:

- `on_start` runs once, before any other hook of the instance.
- `on_destroy` runs once for each instance that started and did not fail.
- After an instance has ended, none of its listeners is called.
- While an instance is switched off, nothing of it runs. Only `on_destroy` is
  still called when it ends.
- All of this happens on the engine's main thread, one script after the other.

### What a script is

A script is a file that makes a table with `oxygen.script`, puts its hooks into
it, and returns it:

```lua
local Crane = oxygen.script {
  params = {
    speed = oxygen.param.float { default = 0.5, unit = "rad/s" },
    horn = oxygen.param.asset { kind = "input_action" },
  },
}

function Crane:on_start()
  self.angle = 0
  self.params.horn:on("triggered", function() oxygen.log.info("Toot") end)
end

function Crane:on_gameplay(dt)
  self.angle += self.params.speed * dt
  self.node.local_rotation = oxygen.math.quat_from_euler_xyz(0, 0, self.angle)
end

return Crane
```

The file runs once for each instance. What it returns must be the table of
`oxygen.script`. Otherwise the slot does not start, with `S0601`.

Each hook gets the instance as `self`:

| Field         | What it is                                                                                                |
| ------------- | --------------------------------------------------------------------------------------------------------- |
| `self.node`   | The node that has the slot                                                                                |
| `self.params` | The [values](script-parameters.md#reading-the-values) of its parameters, to read                          |
| `self.state`  | What it [shows to others](script-declarations.md#state), to read and to set                               |
| `self:say()`  | Tells about itself, to [whoever listens](script-declarations.md#saying-something)                         |
| `self.script` | Itself, as [others have it](scene-scripting-api.md#scripts-on-nodes): `self.script:remove()` takes it off |
| Any other     | The script's own. The engine does not look at it                                                          |

### Hooks

All of them are optional. A script also has a function `on_<name>` for each
message that it [hears](script-declarations.md#telling-a-thing-something).

| Hook                                | When                                                                                          | `dt`                               |
| ----------------------------------- | --------------------------------------------------------------------------------------------- | ---------------------------------- |
| `on_start(self)`                    | Once, in the rules of the first tick in which the slot has code. No other hook runs before it |                                    |
| `on_fixed_simulation(self, dt)`     | The rules: in every tick, so never, once or several times in a frame                          | The length of a tick               |
| `on_fixed_scene_mutation(self, dt)` | In every tick, after the rules of all scripts and before the physics. Nodes can come and go   | The same                           |
| `on_gameplay(self, dt)`             | Once in each frame, after its ticks                                                           | The game time since the last frame |
| `on_scene_mutation(self, dt)`       | Once in each frame, after gameplay, when the scene is being changed                           | The same                           |
| `on_destroy(self)`                  | Once, when a started instance ends                                                            |                                    |

- **What decides the game belongs in the tick**, in the two hooks with `fixed`
  in their name. There, it is the same however many pictures there are. A bullet
  that is made and thrown in `on_fixed_scene_mutation` flies in the same tick.
- An instance begins with a tick, so in the same one at any number of pictures.
  This is 17 ms after its code is there, at most.
- In `on_destroy`, the node may be gone already. `self.node:is_alive()` tells.
- A paused game has no ticks and no gameplay, so nothing begins either.
  `on_scene_mutation` still runs for what has begun, and its `dt` is zero.

### Order

Within a phase, instances run by three things, the first that differs decides:

1. the **execution order** of the slot, a number that is 0 if nobody sets it;
2. the **age of the node**, the oldest first;
3. the **position of the slot** on the node.

So a game that begins with the same cooked content and makes the same nodes runs
in the same order each time. What the show makes between them, such as sparks,
does not matter.

### Dice

`math.random` throws two kinds of dice, by where it is called:

- **In a tick**, the dice begin anew with the seed of the tick. It comes from
  the seed of the game and the number of the tick. So the same game throws the
  same dice, at any number of pictures and on every machine.
- **Everywhere else**, they are different each time. However many sparks the
  show throws, the next bot is the same.

The variable `ngin.game_seed` sets the seed of the next scene that is played.
With 0, the engine draws one, and writes it to the log. `math.randomseed` counts
where it is called: in the tick until this tick ends, and everywhere else for
good. So a script of the show that seeds its dice once draws the same wood each
time.

All instances that start in one tick are started before any of them gets another
hook. So a crane can find in its first rules what the harbour master has
prepared in `on_start`.

### Listeners

A listener that is made in a hook, or in another listener, belongs to the
instance. When the instance ends or fails, its listeners go.

An event is not heard at once. It waits until all instances have had their hook
of the phase, and then all who listen hear it, the highest priority first. An
event that is sent while others are heard waits for the next time. So nobody is
called in the middle of their own work.

An [input action](../content/input-assets.md) that triggers, ends or changes its
value becomes an event in the gameplay phase of the same frame.

### When a script fails

An error in the file, in a hook or in a listener makes the instance faulted:

- its listeners go at once, and no hook is called any more, not even
  `on_destroy`;
- the error is published as one [diagnostic](script-diagnostics.md), with the
  line, the node, the slot and the hook;
- it stays like this until the slot gets new code, or the scene starts again.

An error in `on_destroy` is published as well. The instance ends anyway.

### What a script can reach

Each instance has its own space for global names. A script that writes
`count = 1` does not disturb the other crane. Only what is written to `_G` by
name is shared by all.

A script gets the harmless parts of the Luau library, such as `math`, `string`
and `table`, and `oxygen`. It cannot open files, start programs or load bytes as
code. The shared tables cannot be changed, so no script can break `math` for the
others.

When a session, one play of the game, ends, the whole Lua machine is replaced.
The next one starts empty.

### Walk through: a horn, and a crane that goes

```mermaid
sequenceDiagram
  participant scene as Scene
  participant module as Scripting module
  participant crane as Crane's instance
  participant events as Events
  scene->>module: 1. Slot has code
  module->>crane: 2. on_start
  crane->>events: 3. Listen to the horn
  Note over events: 4. The key is pressed
  module->>crane: 5. on_gameplay
  events->>crane: 6. Toot
  scene->>module: 7. Crane destroyed
  module->>crane: 8. on_destroy
  module->>events: 9. Forget its listeners
```

1. The crane's slot has its code. The module sees it in the next tick.
2. It runs the file, makes `self`, and calls `on_start`.
3. The crane listens to the horn. The listener is noted under this instance.
4. In a later frame, the player presses the key.
5. All cranes turn first.
6. Then the horn sounds.
7. The crane is destroyed. The scene tells it to the module at the end of the
   changes of this frame.
8. The crane may say goodbye. Its node is gone already.
9. The next press of the key reaches nobody.

**When it fails (I4).** The crane asks its load where it is, and somebody has
destroyed the load. The answer is `nil`, and the next line adds a number to it.
The module stops this instance, and publishes where it happened. The second
crane runs the same script and still has its load, so it turns on. The
programmer corrects the line and saves: the first crane starts anew.

### What is not so yet

The code departs from this design in these places:

- **A script cannot use a second file.** There is no way to load one
  ([#241](https://github.com/abdes/DroidNet/issues/241)).
- **An idle script costs time.** Its whole bytecode is hashed several times in
  each frame, to see whether it has changed
  ([#242](https://github.com/abdes/DroidNet/issues/242)).

## Decisions

| #   | Decision                                                     | Why                                                                    | Rejected                                                                                                   |
| --- | ------------------------------------------------------------ | ---------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------- |
| D1  | One instance for each slot, with `self`                      | Two cranes from one script need two memories                           | Bare functions with the node as an argument. Every script would keep its own table of cranes               |
| D2  | Separate hooks for start and end                             | "Once" is said by the engine, and not guessed by a flag                | One function for each frame                                                                                |
| D3  | A new code makes a new instance, and nothing is carried over | The new code never meets a table that the old code has filled          | Keep `self`. It works until a field changes its meaning. What must last belongs on nodes, or in parameters |
| D4  | A faulted instance stops until it gets new code              | One error in each frame would fill the log, and hide the first         | Try again in the next frame; or stop the game, which punishes everyone for one crane                       |
| D5  | No `on_destroy` after a fault                                | The instance is half done, and its goodbye would fail as well          | Call it always                                                                                             |
| D6  | The engine takes the listeners away                          | A script that is forgotten cannot do it, and one that failed even less | The script does it in `on_destroy`                                                                         |
| D7  | Events wait until the hooks are done                         | Nobody is called in the middle of their own work                       | Call the listeners at once                                                                                 |
| D8  | The order is a number on the slot, then the age of the node  | It is seen in the scene, and is the same in every run                  | The order in which scripts got ready. It would depend on the disk                                          |
| D9  | A changed value reaches the running instance                 | A new start would put the crane back to where it began                 | Start the instance anew                                                                                    |

## Limits

- **All scripts run on the main thread**, one after the other. A script that
  computes for 10 ms makes every frame 10 ms longer. Nothing interrupts an
  endless loop.
- **Values that are changed** are seen when the script reads them. A script that
  copies the speed in `on_start` keeps the copy.
- **Scripts talk** through what they [declare](script-declarations.md). An
  instance has no way to reach the `self` of another one.

## Reference

The hooks run in these [phases](../engine/frame.md#the-phases): `on_start` and
`on_fixed_simulation` in the fixed simulation, `on_fixed_scene_mutation` in the
scene mutation of the tick, `on_gameplay` in gameplay, `on_scene_mutation` in
scene mutation. The module has the priority `kScriptingModulePriority`, so it
runs in each phase before what depends on scripts.
