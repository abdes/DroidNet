# Scripts and input

- **Purpose:** How a script hears what the player wants, and decides which keys
  mean what at the moment.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** Not yet

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

A script never asks for a key. It has the _action_ that it needs, such as
"steer" or "sound the horn", as one of its parameters, and looks at it: how far,
since when, has it just happened? Which key it is, and whether it has to be
pressed, held or tapped, stands in the [input file](../cooking/input.md). So a
designer can change it without touching the script. A script can also switch a
whole set of keys on and off, for example when the player takes the wheel.

## Why

The ship has a horn, a rudder and a mooring line. The horn sounds when the
player presses a key. The rudder turns for as long as one is held. The line is
thrown further, the longer the player has held the key.

These are three questions about time: has it just happened, is it going on, how
long has it lasted? If a script gets only "the key is down", its author counts
seconds and remembers what was true in the last frame, for each of the three,
and again in the next script. And when somebody finds that a horn should need a
long press, the script has to be changed, although it still does the same: it
sounds a horn.

When the player goes ashore, the same keys walk. The script of the ship should
not have to ask in each line whether anybody is at the wheel.

## What happens

| #   | Situation                                                | What the script does and gets                                                                |
| --- | -------------------------------------------------------- | -------------------------------------------------------------------------------------------- |
| I1  | The player presses the horn                              | `horn.was_triggered` is true in this frame, and in no other                                  |
| I2  | The player holds the rudder to the left                  | `steer.value` is -1 for as long as it is held, and 0 afterwards                              |
| I3  | The player lets the line go after 0.8 s                  | `throw.was_triggered` is true, and `throw.elapsed_seconds` is 0.8                            |
| I4  | They let it go too early                                 | `throw.was_canceled` is true                                                                 |
| I5  | A lamp wants to be told, and has nothing else to do      | It listens: `horn:on("triggered", …)`                                                        |
| I6  | The player takes the wheel                               | The script activates the set of keys for steering                                            |
| I7  | W is held meanwhile, and means "ahead" there too         | Walking ends with "canceled". W steers once it is pressed again                              |
| I8  | The player presses a key, and the frame has three steps  | A script that asks in the fixed step sees it in the first of them                            |
| I9  | The frame has no step at all                             | It sees it in the next step, whenever that is                                                |
| I10 | No set of keys uses the action at the moment             | Nothing happens: the value is zero, and nothing was triggered                                |
| I11 | A parameter was left empty in the scene                  | It is `nil`, as for every parameter                                                          |
| I12 | The player presses a key while the game is paused        | [Scripts do not hear of it](../engine/pause-and-sessions.md#keys-in-a-pause), also not later |
| I13 | A designer makes the horn a long press                   | The script stays as it is. The horn sounds a moment later                                    |
| I14 | A script misspells an edge, or compares a number to text | An [error](script-api.md#what-a-script-is-told), with what was meant                         |

## The idea

**An action is a thing, like a node.** A script has it as a parameter and asks
it.

- **How it is triggered is not the business of the script.** The input file says
  "pressed", "held for a second" or "twice in a row". The script hears the
  result, which means the same for all of them.
- Which keys count is said by sets, and a script only switches these.

```mermaid
flowchart LR
  file(["Input file"]) -->|key, trigger| input["Input<br/>system"]
  scene(["Scene"]) -->|first sets| input
  script(["Script"]) -->|activate| input
  input -->|value, edges| action["Action"]
  action --> script
```

## Terms

_Action_, _mapping_, _trigger_ and _mapping context_ are explained in
[input assets](../content/input-assets.md#terms). This page calls a mapping
context a **set of keys**. It adds:

- **Activation**: the time in which something is going on with an action, from
  the first sign of it to the end. A press is one, and so is a rudder that is
  held for a minute.
- **Edge**: the moment in which something changes: it _started_, _triggered_,
  _completed_ or was _canceled_.

## Design

### Parts

| Part                                                            | It decides                                    | It refuses to                        |
| --------------------------------------------------------------- | --------------------------------------------- | ------------------------------------ |
| [Input system](../../src/Oxygen/Input/README.md)                | What a key does to an action, and when        | Know that there are scripts          |
| [Input snapshot](../../src/Oxygen/Input/Docs/input-snapshot.md) | What was true of all actions in this frame    | Change during the frame              |
| [Input functions](../../src/Oxygen/Scripting/Api/Input)         | How a script asks for it                      | Interpret it: edges are the engine's |
| [Events](script-events.md)                                      | In which order listeners are called, and when | Know what an edge means              |

What they promise:

- All scripts see the same input during a frame, from its first step to its end.
- An activation starts with one edge and ends with one: completed if it has
  triggered at least once, and canceled if it has not, or was interrupted.
- What the keyboard repeats while a key is held is never a new press.

### Looking at an action

```lua
local Ship = oxygen.script {
  params = {
    steer = oxygen.param.asset { kind = "input_action" },
    horn = oxygen.param.asset { kind = "input_action" },
    throw = oxygen.param.asset { kind = "input_action" },
  },
}

local MOST_SECONDS = 1.5

function Ship:on_gameplay(dt)
  local params = self.params
  self.node:rotate(oxygen.math.quat_from_euler_xyz(0, 0, -params.steer.value * dt))
  if params.horn.was_triggered then
    oxygen.log.info("Toot")
  end
  if params.throw.was_triggered then
    self:throw_line(math.min(1, params.throw.elapsed_seconds / MOST_SECONDS))
  end
end

function Ship:throw_line(strength)
  oxygen.log.info("a line, this strong:", strength)
end

return Ship
```

| Field             | What it says                                                                             |
| ----------------- | ---------------------------------------------------------------------------------------- |
| `value`           | What the action gives now, and zero when nothing is going on                             |
| `is_ongoing`      | Something is held, or has begun. It stays true after a trigger, until the player lets go |
| `elapsed_seconds` | How long the activation has lasted. Still there in the frame in which it ends            |
| `was_started`     | An activation began in this frame                                                        |
| `was_triggered`   | It happened: this is what most scripts want to know                                      |
| `was_completed`   | It is over, and had triggered                                                            |
| `was_canceled`    | It is over, and had not triggered, or was interrupted                                    |

**The value** is `true` or `false`, a number, or a vector with two parts, as the
action says. It has this kind always, so a script calculates with it without
asking what it is. Some triggers fire when the key is let go. Then the value is
zero already: ask `was_triggered` for those, and not the value.

**The time** is that of the player, as for all
[triggers](../engine/time.md#which-time-for-what): slow motion does not make a
long press longer.

### What each trigger tells

The script does not ask for the trigger. This table is for whoever chooses one
for an action, and wants to know what scripts will hear:

| Trigger          | `was_triggered`               | `is_ongoing`             | Let go early               |
| ---------------- | ----------------------------- | ------------------------ | -------------------------- |
| Pressed          | Once, at the press            | Never                    |                            |
| Released         | Once, when it is let go       | While held               |                            |
| Down             | In each frame while held      | While held               |                            |
| Hold             | Once, when the time is up     | While held               | Canceled                   |
| Hold and release | When it is let go             | While held               | Canceled                   |
| Pulse            | At each interval              | While held               | Canceled, if none has come |
| Tap              | When it is let go             | While held               | Held too long: canceled    |
| Chord, chain     | As the trigger beside it says | As the trigger beside it | The other key ends it too  |
| Combo            | At the last step              | From the first step on   | Not going on: canceled     |

How often something repeats is said here too, and never by the script: a gun
that goes on firing has a pulse, and its script is that of a gun that fires
once.

### Being told

```lua
local Lamp = oxygen.script {
  params = { horn = oxygen.param.asset { kind = "input_action" } },
}

function Lamp:on_start()
  self.params.horn:on("triggered", function()
    self.node.visible = not self.node.visible
  end)
end

return Lamp
```

`on` and `once` take one of the four edges: `"started"`, `"triggered"`,
`"completed"`, `"canceled"`. The function gets the value of the action at the
end of this frame's input. What comes back is the connection of an
[event](script-events.md#sending-and-listening), with the same options, and the
listener ends with the script in the same way.

Listeners are called [after all hooks](script-events.md#when-an-event-is-heard)
of the gameplay phase. So a listener that only remembers something for
`on_gameplay` acts one frame late. Who has something to do in each frame looks
at the action, and who does not, listens.

### Sets of keys

```lua
local Wheel = oxygen.script {
  params = {
    walking = oxygen.param.asset { kind = "input_mapping_context" },
    steering = oxygen.param.asset { kind = "input_mapping_context" },
    use = oxygen.param.asset { kind = "input_action" },
  },
}

function Wheel:on_gameplay()
  if self.params.use.was_triggered and not self.params.steering.is_active then
    self.params.walking:deactivate()
    self.params.steering:activate()
  end
end

return Wheel
```

- `activate()` and `deactivate()` count from the next frame. They answer `true`,
  or `false` and why. To activate what is active already is no fault.
- `is_active` says whether the set is switched on now.
- A set that is switched off ends what it held. Its actions are canceled, so
  nobody runs on after a menu has opened.
- A key that is held meanwhile counts in the new set once it is pressed again
  (I7).

**Everything else about a set belongs to its author.** Which one wins when two
use the same key is its
[priority](../content/input-assets.md#what-a-context-holds). Which ones work at
the start is
[said by the scene](../content/input-assets.md#who-starts-a-context). A set
takes only the keys that it uses, so walking goes on while a set above it uses
other ones.

A set that a script has as a parameter is loaded with the scene, whether it
works at the start or not.

### When what is allowed

| What                                                  | Phases                               |
| ----------------------------------------------------- | ------------------------------------ |
| `value`, `is_ongoing`, `elapsed_seconds`, `is_active` | All                                  |
| `was_started` and the other edges                     | Fixed step, gameplay, scene mutation |
| `on`, `once`, `activate`, `deactivate`                | All                                  |

**In the fixed step**, an edge is seen by exactly one step (I8, I9). A frame can
have none, and one that is slow has several. If a script saw the frame's own
edge there, a jump would be lost in the first case, and be three jumps in the
second. All scripts see it in the same step. The value is the same in all steps
of a frame, so a movement of the mouse is read in `on_gameplay`, where it is
seen once.

**In scene mutation**, a script can build a tower in the frame of the click: it
asks for the edge where it may make nodes.

### The mouse

Where the mouse is needs no action: `oxygen.input.mouse.position`, and
`oxygen.input.mouse.is_over_ui`. What a script makes of it is in
[scripts and the scene](scene-scripting-api.md#between-the-picture-and-the-scene).
How far it moved is an action like any other.

### Walk through: throwing the line

```mermaid
sequenceDiagram
  participant input as Input system
  participant action as Action "throw"
  participant ship as Ship's script
  Note over input: 1. Space goes down
  input->>action: 2. started
  Note over action: 3. held for 0.8 s
  ship->>action: 4. is_ongoing?
  action-->>ship: true, 0.8 s
  Note over input: 5. Space goes up
  input->>action: 6. triggered
  ship->>action: 7. was_triggered?
  action-->>ship: true, 0.8 s
```

1. The input file maps Space to `throw`, with "hold and release" and 0.3 s.
2. The activation begins. Nothing is thrown yet.
3. The keyboard repeats the key. This changes nothing.
4. In each frame, the script draws how far the line would go.
5. The player lets go. More than 0.3 s have passed.
6. The action triggers. Its value is zero again, since no key is down.
7. The script asks in its `on_gameplay`, in the same frame. The time is still
   there, and it throws the line.

**When it fails (I4).** The player lets go after 0.1 s. In step 6 the action is
canceled. `was_triggered` stays false, and nothing is thrown. The script takes
back what it has drawn, because `is_ongoing` is false. It did not have to know
about the 0.3 s.

### What is not so yet

The code departs from this design in these places:

- **A script has actions and sets as texts**, and functions of `oxygen.input`
  that take them: `value`, `on_action`, `once_action`, `event_name`,
  `activate_context` and `deactivate_context`. They go when this page is built.
- **Not all can be asked.** There is no `is_ongoing`, no elapsed time and no
  edge without a listener. A listener gets no value
  ([#102](https://github.com/abdes/DroidNet/issues/102)).
- **`value` is `nil`** as long as no set that uses the action was started.
- **Two edges are offered that this page does not have**, `released` and
  `value_updated`, and `started` is missing.

## Decisions

| #   | Decision                                        | Why                                                                                                      | Rejected                                                                                                               |
| --- | ----------------------------------------------- | -------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------- |
| D1  | A parameter is the action itself                | It is asked like a node, and offers its fields while the author types                                    | A text that is given to functions. Each line names both, and a wrong text is only found at run time                    |
| D2  | Look at it, and listen to it                    | Each fits half of the scripts. Looking acts in the same frame, and listening costs nothing in the others | Only listeners: scripts remember a click for the next frame. Only looking: a lamp needs a hook that asks in each frame |
| D3  | Four edges, those of the engine                 | They are enough for each trigger, and are known from Unreal                                              | `released` and `value_updated` too. The first is "completed or canceled", and for the second there is the value        |
| D4  | The trigger is said in the input file           | One script serves a press and a long press, and designers can try both                                   | Options in the script, such as "after half a second" or "repeat". Then two places say when an action happens           |
| D5  | No keys in scripts                              | They would go around the sets: the key works in the menu too, and nobody can change it                   | `is_key_down("W")`, which is quick to write in the first hour of a game                                                |
| D6  | A script switches sets, and does not order them | Two scripts that both want to win cannot know of each other. The priority stands beside the keys         | A priority in `activate`, as in Unreal, where a set has none of its own                                                |
| D7  | No switch for a single action                   | It would be a second way beside the sets. Who needs it puts the action into a set                        | `action:disable()`, as in Unity                                                                                        |
| D8  | An action is not loaded by a script             | Without a set that uses it, it never happens. With one, it is there                                      | Load it like a material. It would be a handle that never does anything                                                 |
| D9  | An edge is seen by one step                     | A press is one jump, at any number of pictures a second                                                  | The edge of the frame in each step; or no edges there, and each script remembers them itself                           |

## Limits

- **Keyboard and mouse.** Gamepads and keys that the player changes are
  [not there yet](../../ROADMAP.md#what-input-cannot-do-yet). Scripts will not
  change for them, because they never name a key or a device.
- **Which key belongs to an action** cannot be asked, so a script cannot write
  "press E". This comes with keys that the player changes.
- **A pause menu** cannot be a script, because scripts do not hear keys in a
  pause (I12).
- **Several activations in one frame** are one for a script: the edges say that
  something happened, and not how often.

## Reference

| Type           | Has                                                                                                                                                  |
| -------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------- |
| `InputAction`  | `value`, `is_ongoing`, `elapsed_seconds`, `was_started`, `was_triggered`, `was_completed`, `was_canceled`, `on(edge, callback, options?)`, `once(…)` |
| `InputContext` | `is_active`, `activate()`, `deactivate()`                                                                                                            |
| `oxygen.input` | `mouse`                                                                                                                                              |
