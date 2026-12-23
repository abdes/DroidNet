# Events

- **Purpose:** How scripts tell each other that something has happened, and how
  the engine tells them.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** 2026-12-24

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

The crane sets a crate down, and three others want to know: the counter, the
gate and the lamp above the quay. The crane sends an event with a name, and
whoever listens to this name is told. The engine uses the same way to say that a
key was pressed, or that two things touch. Nobody is told in the middle of their
own work: events are collected, and heard when all scripts have had their turn.

## Why

The first crane called the counter directly. Then the gate had to open when ten
crates are down, so the crane got to know the gate. Then somebody made a harbour
without a counter, and the crane failed, because its counter was `nil`. A script
that only lifts crates knew half of the harbour.

The crane should say what has happened, once, and not care who hears it. A
harbour without a counter is then a harbour in which nobody listens.

It must also be clear when they hear it. If the gate were called while the crane
is still in the middle of its step, the gate might look at a crate that hangs
half on the hook.

## What happens

| #   | Situation                                             | What happens                                                             |
| --- | ----------------------------------------------------- | ------------------------------------------------------------------------ |
| E1  | The crane sends "crate down", and three listen        | Each of them is called once, later in the same phase                     |
| E2  | Nobody listens                                        | Nothing                                                                  |
| E3  | One of them must be first                             | It says so with a number                                                 |
| E4  | A listener sends an event itself                      | It is heard the next time that events are heard, not at once             |
| E5  | The gate wants to make a node when it hears the event | It says that it wants to hear it when the scene [may be changed][phases] |
| E6  | Somebody wants to hear an event only once             | It is told the first time, and then forgotten                            |
| E7  | A script ends, or its node is destroyed               | It hears nothing any more                                                |
| E8  | A listener fails                                      | Its script stops, and the others are called                              |
| E9  | The player presses a key                              | The scripts that listen to the action hear it in the same frame          |
| E10 | A script sends an event that belongs to the engine    | An error. Nobody can pretend that a key was pressed                      |
| E11 | A script misspells the name of a phase                | An error                                                                 |
| E12 | A script misspells the name of an event               | Nothing. Nobody can know that it was meant to be another one             |

[phases]: script-api.md#when-what-is-allowed

## The idea

**An event is a message to nobody in particular, and it is heard when everybody
has finished.**

- Who sends does not know who hears. Who hears does not know who sent.
- What is sent in a phase is heard at the end of this phase, unless the sender
  names a later one.

```mermaid
flowchart LR
  crane(["Crane"]) -->|crate_down| queue["Waiting<br/>events"]
  engine(["Engine"]) -->|key, contact| queue
  queue -->|end of the phase| gate(["Gate"])
  queue --> counter(["Counter"])
```

## Terms

- **Event**: a name and, if the sender wants, one value with it.
- **Listener**: a function that is called when an event with a certain name is
  heard. It belongs to the script instance that made it.
- **Phase**: a [part of the frame][phases].
- **Edge**: the moment in which something about an input action changes, for
  example when it triggers.

## Design

### Parts

| Part                                                                                          | It decides                               | It refuses to              |
| --------------------------------------------------------------------------------------------- | ---------------------------------------- | -------------------------- |
| [Events](../../src/Oxygen/Scripting/Bindings/Packs/Core/EventsBindings.h)                     | Who is told, in which order, and when    | Know what an event means   |
| [Input bridge](../../src/Oxygen/Scripting/Input/InputScriptEventBridge.h)                     | Which event an edge becomes              | Decide who may hear it     |
| [Physics events](../../src/Oxygen/Scripting/Bindings/Packs/Physics/PhysicsEventsBindings.cpp) | Which event a contact becomes            | Find contacts              |
| [Scripting module](../../src/Oxygen/Scripting/Module/ScriptingModule.h)                       | When the phases of scripts begin and end | Call a listener in between |

### Sending and listening

```lua
local Crane = oxygen.script {}

function Crane:on_gameplay()
  if self.crate_is_down then
    self.crate_is_down = false
    oxygen.events.emit("harbour.crate_down", { crane = self.node })
  end
end

return Crane
```

```lua
local Gate = oxygen.script {}

function Gate:on_start()
  self.count = 0
  oxygen.events.on("harbour.crate_down", function(payload)
    self.count += 1
    oxygen.log.info("crates:", self.count, "from", payload.crane.name)
  end)
end

return Gate
```

`on` gives back a connection. With it, a script can stop listening before it
ends. Most scripts throw it away, because
[the engine forgets](script-instances.md#listeners) the listeners of an instance
that ends.

### When an event is heard

Each phase of scripts goes like this:

1. All instances have their hook.
2. The events that wait for this phase are taken out, all at once.
3. They are heard in the order in which they were sent. For each one, its
   listeners are called, the highest priority first, and with equal priority in
   the order in which they began to listen.

What a listener sends in step 3 waits for the next time that this phase is heard
(E4): in the next frame, or in the next fixed step. So two scripts that answer
each other's events cannot lock the game into one frame.

**The sender may name a phase**, `{ phase = "scene_mutation" }`. Then it is
heard there. If this phase of the frame is over, it is the one of the next
frame.

**A listener may name one too.** Then it hears only what is heard in this phase.
Without it, it hears the event whenever it comes.

The phases are `frame_start`, `fixed_simulation`, `gameplay`, `scene_mutation`
and `frame_end`. In a frame without a fixed step, nothing is heard in
`fixed_simulation`, and what waits for it goes on waiting. In a frame with
several, it is heard after the hooks of each step.

**While the game is paused**, there is no fixed step and no gameplay. What waits
for them is heard when the game goes on. The other three phases go on.

### The value that is sent

It is any value of Lua. A table is not copied: all listeners get the same one. A
listener that changes it changes it for those after it. So a sender does not use
its table again, and a listener treats it as something to read.

### Names

A name is any text. `area.what_happened` keeps two scripts from using the same
one by accident.

The names that begin with `app.`, `frame.`, `input.`, `scene.`, `render.` and
`physics.` belong to the engine. A script can listen to them, and not send them
(E10). Two of them are for everybody:

| Name          | When it is heard                |
| ------------- | ------------------------------- |
| `frame.start` | In each frame, in `frame_start` |
| `frame.end`   | In each frame, in `frame_end`   |

The others are reached through the functions of their area, below.

### Input

An [input action](../content/input-assets.md) says what a key is for: sound the
horn, steer the ship. A script gets the action as a
[parameter](script-parameters.md), and listens to one of its edges:

| Edge            | It means                                                       |
| --------------- | -------------------------------------------------------------- |
| `triggered`     | The condition of the action is met, such as a key that is down |
| `completed`     | It was triggered, and is over                                  |
| `canceled`      | It had begun, and was given up before it triggered             |
| `released`      | It was held, and is let go                                     |
| `value_updated` | The value has changed. The listener gets the new one           |

The edges of a frame are heard in the gameplay phase of the same frame, after
all `on_gameplay` (E9). While the game is paused, scripts have no gameplay, so a
key that is pressed then is not told to them, also not later.

For something that is held, such as a rudder, the script asks for the value in
its own hook instead:

```lua
local Ship = oxygen.script {
  params = {
    steer = oxygen.param.asset { kind = "input_action" },
    controls = oxygen.param.asset { kind = "input_mapping_context" },
  },
}

function Ship:on_start()
  if self.params.controls then
    oxygen.input.activate_context(self.params.controls)
  end
end

function Ship:on_gameplay(dt)
  local rudder = self.params.steer and oxygen.input.value(self.params.steer)
  if type(rudder) == "number" then
    self.node:rotate(oxygen.math.quat_from_euler_xyz(0, 0, -rudder * dt))
  end
end

return Ship
```

The value is `true` or `false`, a number, or a vector with two parts, as the
action says. It is `nil` as long as no context that uses the action was ever
started. Which context counts, and how one is started and stopped, is in
[input assets](../content/input-assets.md#who-starts-a-context). One that is
started in a hook counts from the next frame. In several fixed steps of one
frame the value is the same, so a movement of the mouse is read in
`on_gameplay`, where it is seen once.

### Contact

How a script is told that its node touches another one is in
[contact and queries](../physics/contact-and-queries.md#who-is-told-and-when).
Contacts are the exception to the order above: they are told at the beginning of
gameplay, before the hooks, because they belong to steps that are over.

### Walk through: the tenth crate

```mermaid
sequenceDiagram
  participant crane as Crane
  participant events as Events
  participant gate as Gate
  Note over crane: 1. on_gameplay
  crane->>events: 2. crate_down
  Note over gate: 3. on_gameplay
  events->>gate: 4. The tenth crate
  gate->>events: 5. open, for<br/>scene_mutation
  Note over gate: 6. on_scene_mutation
  events->>gate: 7. Take the bar away
```

1. The crane has its turn.
2. It has set a crate down, and says so. Nothing happens yet.
3. The gate and all others have their turn.
4. Now events are heard. The gate counts to ten.
5. It wants to remove the bar from its two wings, which is a node. This is not
   the time, so it sends itself an event for later.
6. In the same frame, the scene may be changed. Hooks come first.
7. The gate removes the bar.

**When it fails (E8).** The lamp also listens to "crate down", and its bulb was
removed. In step 4, its listener fails. The lamp's script stops, with a
diagnostic that names the line. The gate is called as if nothing had happened.

### What is not so yet

The code departs from this design in these places:

- **A listener hears one phase only.** Without a phase of its own, it gets the
  one in which it was made. A listener that was made in `on_scene_mutation`
  never hears what is sent in gameplay, and nothing says so
  ([#265](https://github.com/abdes/DroidNet/issues/265)).
- **A misspelled phase is taken** (E11). The listener is never called. An event
  that is sent to it waits for ever, and each one more takes memory
  ([#265](https://github.com/abdes/DroidNet/issues/265)).
- **`value_updated` brings no value**
  ([#102](https://github.com/abdes/DroidNet/issues/102)). The listener can ask
  for it.
- **An error in a listener is no diagnostic**
  ([#239](https://github.com/abdes/DroidNet/issues/239)).
- **Contacts must be fetched by hand**, and only one script gets them
  ([#182](https://github.com/abdes/DroidNet/issues/182)).

## Decisions

| #   | Decision                                          | Why                                                           | Rejected                                                                                                 |
| --- | ------------------------------------------------- | ------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------- |
| D1  | Events wait until the end of the phase            | Nobody is called in the middle of their own work              | Call at once, the simplest. The order of scripts would decide what a listener sees                       |
| D2  | A listener hears every phase unless it names one  | Who sends and who listens need not agree on a phase           | The phase in which it was made. It is invisible in the script, and the listener is deaf                  |
| D3  | Names are texts, and an unknown one is no mistake | A script can be used in a scene without the other one         | Declare events first. Then scripts depend on each other again                                            |
| D4  | Some names belong to the engine                   | A script can trust that a key was pressed                     | Trust everybody                                                                                          |
| D5  | One way for input, contact and scripts            | Order, priority and cleaning up are solved once               | Functions such as `on_key` for each area, called by the engine. Each area would need its own cleaning up |
| D6  | Listeners belong to the instance                  | [Nothing is left behind](script-instances.md#decisions) by it | The script removes them                                                                                  |
| D7  | The value is not copied                           | A table can be large, and can hold nodes                      | A copy for each listener                                                                                 |

## Limits

- **Events are for things that happen now and then.** A script that sends its
  position in every frame to forty others is better read by them: they can hold
  its node.
- **An event is heard once, and not kept.** Who begins to listen later has
  missed it. What must be known later is a state, on a node or in `_G`.
- **There is no answer.** An event goes one way.

## Reference

`oxygen.events` has `on`, `once` and `emit`, and for finding faults
`listener_count(name)` and `stats(name)`, which tells how often listeners were
called and how often they failed. `oxygen.input` has `on_action`, `once_action`,
`value`, `activate_context`, `deactivate_context` and the table `edges`.
