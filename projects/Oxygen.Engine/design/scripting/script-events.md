# Events

- **Purpose:** When scripts are told that something has happened, in which
  order, and what the engine tells them.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** 2026-12-29

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

The crane sets a crate down, and three others want to know: the counter, the
gate and the lamp above the quay. The crane says it, and whoever listens is
told. The engine uses the same way to say that a key was pressed, or that two
things touch. Nobody is told in the middle of their own work: events are
collected, and heard when all scripts have had their turn.

What scripts say to each other, and how they declare it, is in
[what a script declares](script-declarations.md).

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

| #   | Situation                                                  | What happens                                                             |
| --- | ---------------------------------------------------------- | ------------------------------------------------------------------------ |
| E1  | The crane sends "crate down", and three listen             | Each of them is called once, later in the same phase                     |
| E2  | Nobody listens                                             | Nothing                                                                  |
| E3  | One of them must be first                                  | It says so with a number                                                 |
| E4  | A listener sends an event itself                           | It is heard the next time that events are heard, not at once             |
| E5  | The gate wants to make a node when it hears the event      | It says that it wants to hear it when the scene [may be changed][phases] |
| E6  | Somebody wants to hear an event only once                  | It is told the first time, and then forgotten                            |
| E7  | A script ends, or its node is destroyed                    | It hears nothing any more                                                |
| E8  | A listener fails                                           | Its script stops, and the others are called                              |
| E9  | The player presses a key                                   | The scripts that listen to the action hear it in the same frame          |
| E10 | A script wants to send an event that belongs to the engine | There is no way. Nobody can pretend that a key was pressed               |
| E11 | A script misspells the name of a phase or an option        | An error                                                                 |
| E12 | A script misspells the name of an event                    | [It is reported](script-declarations.md#known-names)                     |

[phases]: script-api.md#when-what-is-allowed

## The idea

**An event is heard when everybody has finished.**

- Who sends it is not told who hears it.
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

- **Event**: something that the engine tells everybody, or that a
  [thing](script-declarations.md#terms) is told or says. It has a name, and
  values.
- **Listener**: a function that is called when an event with a certain name is
  heard. It belongs to the script instance that made it.
- **Phase**: a [part of the frame][phases].

## Design

### Parts

| Part                                                                               | It decides                               | It refuses to              |
| ---------------------------------------------------------------------------------- | ---------------------------------------- | -------------------------- |
| [Events](../../src/Oxygen/Scripting/Bindings/EventRuntime.h)                       | Who is told, in which order, and when    | Know what an event means   |
| [Input bridge](../../src/Oxygen/Scripting/Input/InputScriptEventBridge.h)          | Which event an edge becomes              | Decide who may hear it     |
| [Physics events](../../src/Oxygen/Scripting/Api/Physics/PhysicsEventsBindings.cpp) | What a script is told of a contact       | Find contacts              |
| [Scripting module](../../src/Oxygen/Scripting/Module/ScriptingModule.h)            | When the phases of scripts begin and end | Call a listener in between |

### Sending and listening

```lua
local Crane = oxygen.script { says = { crate_down = {} } }

function Crane:on_gameplay()
  if self.crate_is_down then
    self.crate_is_down = false
    self:say("crate_down")
  end
end

return Crane
```

```lua
local Gate = oxygen.script {}

function Gate:on_start()
  self.count = 0
  oxygen.scene:on("crate_down", function(_, crane)
    self.count += 1
    oxygen.log.info("crates:", self.count, "from", crane.name)
  end)
end

return Gate
```

`on` gives back a connection. With it, a script can stop listening before it
ends, and ask whether it still listens: `connection:disconnect()`,
`connection.connected`. Most scripts throw it away, because
[the engine forgets](script-instances.md#listeners) the listeners of an instance
that ends.

### When an event is heard

Each phase of scripts goes like this:

1. All instances have their hook.
2. The events that wait for this phase are taken out, all at once.
3. They are heard in the order in which they were sent. For each one, its
   listeners are called, the highest priority first, and with equal priority in
   the order in which they began to listen. What a thing says is heard at the
   thing itself first, and then further up.

What a listener sends in step 3 waits for the next time that this phase is heard
(E4): in the next frame, or in the next fixed step. So two scripts that answer
each other's events cannot lock the game into one frame.

**The sender may name a phase**, as in
`self:say("crate_down", {}, { phase = "scene_mutation" })`. Then it is heard
there. If this phase of the frame is over, it is the one of the next frame.

**A listener may name one too.** Then it hears only what is heard in this phase.
Without it, it hears the event whenever it comes.

The phases are `frame_start`, `fixed_simulation`, `fixed_scene_mutation`,
`gameplay`, `scene_mutation` and `frame_end`. The two that are `fixed` belong to
the tick. In a frame without a tick, nothing is heard in them, and what waits
for them goes on waiting. In a frame with several, it is heard after the hooks
of each.

**While the game is paused**, there is no tick and no gameplay. What waits for
them is heard when the game goes on. The other three phases go on.

### Events of the engine

`oxygen.events.on(name, callback)` listens to them. Their names begin with
`app.`, `frame.`, `input.`, `scene.`, `render.` or `physics.`, and any other
name is a mistake there. Two of them are for everybody:

| Name          | When it is heard                |
| ------------- | ------------------------------- |
| `frame.start` | In each frame, in `frame_start` |
| `frame.end`   | In each frame, in `frame_end`   |

The others are reached through the functions of their area, below. A script
cannot send any of them (E10).

### Input

What the player does reaches a script as an [action](input-scripting-api.md),
which can be looked at, or listened to. The listeners of its edges are listeners
like all others. What an edge is, and when to listen, is said there.

The edges of a frame are heard in the gameplay phase of the same frame, after
all `on_gameplay` (E9). While the game is paused, scripts have no gameplay, so a
key that is pressed then is not told to them, also not later.

### Contact

How a script is told that its node touches another one is in
[contact and queries](../physics/contact-and-queries.md#who-is-told-and-when).
Contacts are the exception to the order above: they are told at the beginning of
a [fixed step](../engine/time.md#fixed-steps), before the hooks, because they
belong to the step before it.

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
   the time, so it tells itself something for later.
6. In the same frame, the scene may be changed. Hooks come first.
7. The gate removes the bar.

**When it fails (E8).** The lamp also listens to "crate down", and its bulb was
removed. In step 4, its listener fails. The lamp's script stops, with a
diagnostic that names the line. The gate is called as if nothing had happened.

### What is not so yet

The code departs from this design in these places:

- **Contacts must be fetched by hand**, and each script gets all of them
  ([#182](https://github.com/abdes/DroidNet/issues/182)).

## Decisions

| #   | Decision                                                    | Why                                                                                                            | Rejected                                                                                                 |
| --- | ----------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------- |
| D1  | Events wait until the end of the phase                      | Nobody is called in the middle of their own work                                                               | Call at once, the simplest. The order of scripts would decide what a listener sees                       |
| D2  | A listener hears every phase unless it names one            | Who sends and who listens need not agree on a phase                                                            | The phase in which it was made. It is invisible in the script, and the listener is deaf                  |
| D3  | Names are declared, and an unknown one is reported          | [Declarations](script-declarations.md#decisions) do not bind scripts to each other: each has only its own side | Any text as a name. A misspelled one is silence                                                          |
| D4  | Only the engine sends its events                            | A script can trust that a key was pressed                                                                      | Let scripts send any name. Each would have to be checked                                                 |
| D5  | One way for input, contact and scripts                      | Order, priority and cleaning up are solved once                                                                | Functions such as `on_key` for each area, called by the engine. Each area would need its own cleaning up |
| D6  | Listeners belong to the instance                            | [Nothing is left behind](script-instances.md#decisions) by it                                                  | The script removes them                                                                                  |
| D7  | All who listen get the same values, which cannot be changed | No listener disturbs the next one, and nothing is copied for each                                              | A copy for each listener. Or a table that all can change                                                 |

## Limits

- **Events are for things that happen now and then.** Where a crane is in each
  frame, others read on its node.
- **An event is heard once, and not kept.** Who begins to listen later has
  missed it. What must be known later is a
  [state](script-declarations.md#state).
- **There is no answer.** An event goes one way.

## Reference

`oxygen.events` has `on` and `once`, and for finding faults
`listener_count(name)` and `stats(name)`, which tells how often listeners were
called and how often they failed.
