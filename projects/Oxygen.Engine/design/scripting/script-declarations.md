# What a script declares

- **Purpose:** How scripts work together without knowing each other.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** Not yet

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Proof](#proof)

A tower hits a bot. The tower knows nothing about bots, and the bot decides what
a hit means. This works because the bot says at the top of its script what
others can do with it: what can be set on it, what can be seen of it, what it
listens to and what it tells. Everybody reads the same declaration: the other
scripts, the game, the cook, the checker and tools. A name that nobody has
declared is a mistake that is reported, and not silence.

## Why

In
[Tower defence](../../Examples/Showcase/Content/Scenes/TowerDefence/README.md)
there are bots, three kinds of towers, a lighthouse and a game. The simplest way
to let their scripts work together is a table that all share. The game writes a
record for each bot into it. Towers take health away there, frost changes the
pace, the bot reads both, and the game removes the record at the end.

Nobody can say then who changes the health of a bot, short of reading all
scripts. When a tower writes `bot.helth -= 3`, nothing happens and nothing is
said. A crate that breaks when it is hit needs a change in every tower. And no
tool can show how a bot is doing, since a table in Lua is not a thing that it
can find.

What is needed:

- to tell a thing something, without knowing what it is;
- to be told when something happens to it;
- to see how it is doing;
- to find the things for which this makes sense.

Code that several scripts share is not a part of this. It needs a second file:
[#241](https://github.com/abdes/DroidNet/issues/241).

## What happens

| #   | Situation                                                        | What happens                                                                                                     |
| --- | ---------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------- |
| W1  | A tower tells a bot that it was hit                              | The bot's function for it is called, and that of no other bot                                                    |
| W2  | It hits a tree, which has no script                              | Nothing                                                                                                          |
| W3  | It hits the head, a node below the bot                           | The bot is told, and also that it was the head                                                                   |
| W4  | A bot stands on a ship, and both can be hit                      | The bot is told, and the ship is not                                                                             |
| W5  | Two scripts of the bot want to know: its health, its armour      | Both are told, in their [order](script-instances.md#order)                                                       |
| W6  | A bot says that it has fallen                                    | The tower that aims at it hears it, and the game, which listens to all bots                                      |
| W7  | It says so, and is destroyed at once                             | They hear it all the same                                                                                        |
| W8  | A health bar shows the health of a bot                           | It reads the value, or is told when the value has changed                                                        |
| W9  | A tower looks for something to hit                               | It asks the scene for all that can be hit: bots, crates, barrels                                                 |
| W10 | A tower tells `hti`, listens to `falen`, or reads `helth`        | It is reported, with the name that may be meant                                                                  |
| W11 | A tower tells `hit` without `harm`, or with a text for it        | An error in the tower, at this line. The bot is not told                                                         |
| W12 | A tower tries to set the health of a bot                         | An error. Only the bot can                                                                                       |
| W13 | A bot sets a state that it has not declared                      | An error, when the file is saved                                                                                 |
| W14 | Two scripts of one node declare the same state, such as `health` | The analyser reports it: the cook refuses, and a tool shows it. In a running game, the second one does not start |
| W15 | A bot is switched off for a cutscene, and is hit                 | It is not told, also not later. Its state can still be read                                                      |
| W16 | The script of the bot is saved while the game runs               | It starts anew, with its usual state. Who listens to the bot goes on listening                                   |
| W17 | The function of the bot fails                                    | Its script stops. The tower and everybody else go on                                                             |

## The idea

**A script declares four things, and each has one side that writes and one that
reads.**

|                  | Others write, the script reads | The script writes, others read |
| ---------------- | ------------------------------ | ------------------------------ |
| **How it is**    | `params`                       | `state`                        |
| **What happens** | `hears`                        | `says`                         |

- Nobody reaches into another script. So it is always clear who changed a value.
- Who uses it speaks to the thing, a node, and not to one of its scripts.
- Because all is declared, a wrong name can be told from one that does not
  matter here.

```mermaid
flowchart LR
  scene(["Scene, others"]) -->|params| bot[["Bot"]]
  tower(["Tower"]) -->|hears: hit| bot
  bot -->|state: health| bar(["Health bar"])
  bot -->|says: fallen| game(["Game"])
```

## Terms

- **Thing**: a node with its scripts and all that hangs below it.
- **State**: a value that a script shows to others, and that only it can change.
- **Message**: a name with the values that belong to it. A script **hears** a
  message that somebody **tells** it, and **says** one about itself.
- **Listener**: a function that is called when a thing says something.
- **Known name**: a name that at least one script of the game declares.

## Design

### Parts

| Part                                                                    | It decides                                               | It refuses to                  |
| ----------------------------------------------------------------------- | -------------------------------------------------------- | ------------------------------ |
| [Analyser](../../src/Oxygen/Scripting/Analysis/ScriptAnalyzer.h)        | What a script declares, and whether it uses it like that | Run it                         |
| [Script asset](../../src/Oxygen/Data/ScriptAsset.h)                     | What of the declaration a cooked script holds            | Hold hints for people          |
| [Slot](../../src/Oxygen/Scene/Scripting/ScriptingComponent.h)           | The state that each script on a node shows               | Know what a state means        |
| [Messages](../../src/Oxygen/Scripting/Api/Scene/Messages.h)             | Who is told something, and what is wrong with a message  | Call a script itself           |
| [Events](../../src/Oxygen/Scripting/Bindings/EventRuntime.h)            | In which order they are called, and when                 | Know where a name was declared |
| [Scripting module](../../src/Oxygen/Scripting/Module/ScriptingModule.h) | Which names no script of the game declares               | Report the same name twice     |

What they promise:

- Nothing of a script's declaration is found out by running it.
- What another script sees of a thing was written by a script of this thing.
- A message is complete and has the right kinds, or it is not delivered to
  anybody and the sender is told.
- Nobody is called in the middle of their own work.

### The declaration

```lua
local Bot = oxygen.script {
  params = {
    speed = oxygen.param.float { default = 1.7, unit = "m/s" },
  },
  state = {
    health = oxygen.param.float { default = 5, description = "It falls at 0" },
    target = oxygen.param.node {},
  },
  hears = {
    hit = { harm = oxygen.param.float {} },
    freeze = { seconds = oxygen.param.float { default = 2 } },
  },
  says = {
    fallen = { worth = oxygen.param.int {} },
    arrived = {},
  },
}

function Bot:on_hit(hit, at)
  local harm = if at.name == "Head" then 2 * hit.harm else hit.harm
  self.state.health -= harm
  if self.state.health <= 0 then
    self:say("fallen", { worth = 12 })
  end
end

return Bot
```

All four are optional. The
[rules of parameters](script-parameters.md#the-declaration) hold for all of
them: plain values, nothing computed, each name once. In addition:

1. Each name in `hears` has a function `on_<name>`. If it is missing, this is an
   error.
2. A name in `hears` is not one of the [hooks](script-instances.md#hooks), such
   as `start` or `gameplay`.
3. A value of a message without a usual value must be given. A parameter would
   be zero then, but a hit without harm is a mistake.
4. A name in `state` cannot stand in the state of another script of the same
   node (W14). A thing has one health.

One file does not show the last one. So the analyser has a second check, which
gets the declarations of all scripts of a node, and names both scripts and the
state. Whoever puts scripts together asks it: the cook of a scene, a tool that
adds a script to a node, and the game before a script starts. The rule is only
there.

### Telling a thing something

```lua
spark.target:tell("hit", { harm = 3 })
```

**The nearest one who hears it is told**, from the node upwards. A ray finds one
of the many nodes of a bot, and the author means the bot (W3). It stops at the
first node with a script that declares this name. There, all scripts that
declare it are told, and nobody further up (W4). An
[outline](../vortex/object-effects/README.md) finds its thing in the same way. A
script that is switched off still counts here: a hit on a bot that stands still
for a cutscene does not reach the ship (W15).

`tell` returns whether there was somebody. The function gets the message and the
node to which it was told.

**A message waits for a script that has still to start.** A game makes a bot and
tells it where to go, in the same breath. The bot starts with the next tick, and
hears it then.

### Saying something

```lua
self:say("fallen", { worth = 12 })

bot:on("fallen", function() self.target = nil end)
field:on("fallen", function(fallen, who) self.gold += fallen.worth end)
oxygen.scene:on("fallen", function(fallen, who) … end)
```

**Everybody who listens to the thing, or to something that contains it, is
told.** The game does not listen to each of sixty bots, but to the field on
which they walk, or to the whole scene. The listener gets the message and the
node of the script that has said it.

Up the tree, a message that is told stops at the first, and one that is said
does not. The first wants something done, and it must not be done twice. The
second is only news.

`on` and `once` return a connection, as
[today](script-events.md#sending-and-listening). A listener ends with the script
that made it, or with the node that it listens to.

### State

```lua
self.state.health -= 3                         -- the bot
if bot.state.health > 0 then … end             -- a tower
bot:on_change("health", function(health) … end) -- a health bar
```

- **Reading is immediate.** It gives the value of this moment, also in the
  middle of a phase, as the place of a node does.
- **A change is told later**, with the events of the phase, once for each phase
  and with the last value. Five hits in one frame move the health bar once. The
  same value again is no change.
- `bot.state` has the state of all scripts of this node, and not that of nodes
  above or below it. Who has met the head asks `bot:nearest_with("health")`.
- What nobody on this node declares is `nil`, as `node.light` is.
- The usual state is there as soon as the node has the script, before
  `on_start`. So the order in which scripts start does not matter.
- When the script ends or fails, its state is gone, and reads `nil`.

### Finding things

```lua
for _, thing in oxygen.scene:query("**"):hearing("hit"):all() do … end
for _, thing in oxygen.scene:query("**"):with_state("health"):all() do … end
```

What a thing can do is known from its declarations. So nobody has to mark bots
as enemies by hand, and a barrel that can be hit is found by towers on the day
when somebody makes it.

### When it is heard

Messages and changes are heard like all events: after the hooks of the phase, in
the order in which they were sent. `{ phase = "scene_mutation" }` names a later
one. What is sent while others are heard waits for the next time. The
[order in a phase](script-events.md#when-an-event-is-heard) is that of all
events.

**Who is told is decided when the message is sent.** Who was hit is a fact of
this moment. So a bot that says goodbye and goes is still heard (W7). A receiver
that is gone when its turn comes is left out.

### The values of a message

They are checked where the message is sent. A field that is missing, unknown or
of the wrong kind is an error of the sender (W11). If two scripts of a thing
declare the same message with different fields, it must satisfy both, and the
error names the script that is not satisfied.

Receivers get a new table with the declared fields, which cannot be changed. So
the sender can use its own table again, and no receiver disturbs the next one.

### Known names

A crane must work in a harbour without a gate. So it is no mistake to tell a
tree that it was hit. But `hti` is a mistake everywhere, and the difference is
whether any script declares it.

| Who asks                        | It knows                                | An unknown name is                                         |
| ------------------------------- | --------------------------------------- | ---------------------------------------------------------- |
| Analyser, one file              | What this script declares               | An error in `self.state`, `self:say`, and what `on_…` gets |
| Analyser, with the names of all | What the scripts of the project declare | An error in `tell`, `on`, `on_change` and `state`          |
| Game                            | What the scripts of the scene declare   | A warning, once for each name, with the one that is meant  |

The game also knows the scripts that others have as a parameter, since they can
be put on a node. It only warns, because the script that declares the name may
be loaded later. Whoever calls the analyser hands it the names of all scripts: a
tool has them, and the cook of one script does not.

### What the checker knows

Luau finds a value of a wrong kind in `self.state` from the declaration alone,
as in `self.params`. It does not find all wrong names there, and knows nothing
of messages. So the analyser compares names and values itself, as it does with
[settings](checking-scripts.md#the-definitions). It follows a state that has got
another name, such as `local state = self.state`, and leaves alone what is only
known when the script runs, such as a name that is computed. This is a part of
reading the declaration, so a cook refuses such a script.

### Events of the engine

`oxygen.events` has what the engine tells everybody, such as `frame.start`. A
script cannot send one: what it has to say, it says as a thing.

### Walk through: the last spark

```mermaid
sequenceDiagram
  participant tower as Tower
  participant events as Events
  participant bot as Bot
  participant game as Game
  tower->>events: 1. tell the head: hit
  Note over events: 2. Who hears it?<br/>The bot
  Note over bot,game: 3. Their hooks
  events->>bot: 4. on_hit, at the head
  bot->>bot: 5. health is 0
  bot->>events: 6. say: fallen
  Note over events: 7. Next frame
  events->>game: 8. Fallen, worth 12
```

1. The spark arrives. The tower tells the node that it has met.
2. The head hears nothing. The bot, one further up, declares `hit`. The message
   has a `harm`, and it is a number.
3. All scripts have their turn, and nobody is interrupted.
4. The bot is told, and that it was the head.
5. It decides what this means: twice the harm. Its state changes.
6. It says that it has fallen.
7. What is sent while others are heard waits for the next time. Then the health
   bar is told, too.
8. The game listens to the field, and the bot is in it. It gets the gold.

**When it fails (W10).** The author of the tower has written `hti`. When the
file is saved, a tool shows the error at this word: no script hears `hti`, did
you mean `hit`? If nobody looks there, the game says the same when the first
spark arrives, and once only. The tower goes on, and its sparks do nothing.

### What is not so yet

The code departs from this design in these places:

- **No tool hands the names of all scripts to the analyser.** The game reports a
  name that nobody declares, and an editor does not yet
  ([#283](https://github.com/abdes/DroidNet/issues/283)).

## Decisions

| #   | Decision                                             | Why                                                                                           | Rejected                                                                                               |
| --- | ---------------------------------------------------- | --------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------ |
| D1  | Everything that others can use is declared           | Mistakes are found, and tools can show it. The analyser reads it already for parameters       | Any text as a name, the simplest. A misspelled name is then silence                                    |
| D2  | Each script declares its own side only               | The crane works without the gate                                                              | One list of messages for the whole game. Every script would depend on it                               |
| D3  | Only the script writes its state                     | There is one answer to "who has changed this?"                                                | Attributes on the node that all can write, as in Roblox                                                |
| D4  | One speaks to the thing, and not to a script         | A tower does not know how a bot is made                                                       | To the script. The bot could not be divided into health and armour later                               |
| D5  | Told: the nearest upwards. Said: all upwards         | A hit must be handled once. News can be heard by all                                          | The same for both. Either the ship is hurt with the bot, or the game listens to each bot               |
| D6  | Messages are heard after the hooks                   | Nobody is interrupted, and a mistake stops only the script that made it                       | To call the function at once. A mistake in the bot would stop the tower                                |
| D7  | The receiver is found when the message is sent       | Who was hit is a fact of that moment                                                          | When it is heard. Who falls and goes in one frame could tell nobody                                    |
| D8  | A change of state is told once for each phase        | Who listens wants to know how it is now                                                       | Each change, at once. Twenty towers would move one health bar twenty times                             |
| D9  | The kinds of parameters are used for all four        | One set of kinds for authors, checker, cook and tools                                         | Names of types as texts, `harm = "number"`. Luau does not know them, and there would be no usual value |
| D10 | `emit` for everybody goes                            | One way for scripts to tell something. The scene contains all, so who listens to it hears all | Keep both. Each author would have to choose, and half of the messages would not be declared            |
| D11 | An unknown name is a warning in the game             | The script that declares it may come later                                                    | An error. A game that loads a second island would fail on the first                                    |
| D12 | Declarations tell what a thing can do, without marks | A mark can be forgotten, or stay when the code has changed                                    | Tags or groups that an author gives, as in Roblox and Godot                                            |
| D13 | A state belongs to one script of a node              | With two of them, `bot.state.health` has no answer                                            | The first one counts. It would depend on the order, and the other script would write what nobody sees  |

Where other engines describe theirs:
[Roblox](https://create.roblox.com/docs/scripting/events/bindable) ·
[Defold](https://defold.com/manuals/message-passing/) ·
[Godot](https://docs.godotengine.org/en/stable/getting_started/step_by_step/signals.html)
·
[Unity](https://docs.unity3d.com/Packages/com.unity.ugui@2.0/manual/MessagingSystem.html)
· [World of Warcraft](https://warcraft.wiki.gg/wiki/API_Frame_RegisterUnitEvent)

## Limits

- **There is no answer to a message.** What somebody wants to know is a state.
- **State and messages have the kinds of parameters.** A list of any length is
  none of them, and neither is a function.
- **State is not kept** when a game is saved or a script is reloaded.
- **Twenty towers that look at sixty bots** read 1,200 states in a frame. A read
  may not cost more than that of a node's name, and is measured with it.
- **Ten thousand bots** that come and go leave nothing behind: no listener, no
  state and no address.
- **All of it runs on the main thread**, as all scripts do.

## Proof

| Situation     | Given, when, then                                                                                                                                           | How        |
| ------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------- |
| W1, W2        | Three bots and a tree. When one bot and the tree are told, one function is called                                                                           | Unit test  |
| W3, W4        | A head below a bot below a ship. When the head is told, the bot is called once with the head, and the ship is not                                           | Unit test  |
| W5            | Two scripts that hear `hit`, with an order. They are called in this order                                                                                   | Unit test  |
| W6, W7        | Listeners at the bot, the field and the scene. When the bot says something and is destroyed, each is called once                                            | Unit test  |
| W8            | When the health changes five times in a hook, the listener is called once with the last value; with the same value, never                                   | Unit test  |
| W9            | Bots, a barrel and a tree. The query finds the bots and the barrel                                                                                          | Unit test  |
| W10           | A script with each wrong name. The analyser and the game report it, with the name that is meant                                                             | Unit test  |
| W11, W12, W13 | Each wrong message and each forbidden change is an error at its line, and nobody is told                                                                    | Unit test  |
| W14           | The analyser gets two scripts that declare `health`, and names both. A scene with them is not cooked. The second one that is added in a game does not start | Functional |
| W15, W16, W17 | A script that is switched off, saved again, and fails                                                                                                       | Unit test  |
| Shipped       | A pak is made of a script with all four, and holds them                                                                                                     | Functional |
| Limits        | 10,000 bots come and go. A read is compared with that of a name                                                                                             | Benchmark  |
| All           | Tower defence shares no table. A barrel of powder goes up when it is hit, and no tower knows it                                                             | Played     |
