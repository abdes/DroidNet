# When a script fails

- **Purpose:** What happens when a script of a running game can no longer go on:
  who hears of it, how, and who decides what it means.
- **Status:** Proposed. Stopping a script that fails exists, the rest does not.
- **Reviewed:** 2026-12-29

[Why](#why) · [What happens](#what-happens) · [Today](#today) ·
[The idea](#the-idea) · [Terms](#terms) · [Design](#design) ·
[Decisions](#decisions) · [Limits](#limits) · [Proof](#proof) ·
[Impact](#impact) · [Reference](#reference)

A script that fails is stopped, and the rest of the game goes on. The engine
then tells the game with an event, once, and with all that is known. What it
means is decided by the game: it may offer the last save, connect again, or do
nothing. If nobody listens, the engine shows a plain notice itself, so nothing
fails unseen. It never pauses, never asks and never ends anything. A failure is
not a log line: a log is what a script says, and this is what has happened to
it.

## Why

The crane on the quay hangs still. Its script has a mistake that shows only when
there is no crate, and the engine has stopped it.

Somebody plays the game. They walk around the crane, press all keys, and look
for a lever. They think that they have missed something. After half an hour they
give up, and tell others that the harbour is broken. This is true, and nobody
has told them so. The author has never heard of it either: the reason stands in
a log that nobody reads.

Other games do the opposite. They put a window over everything, with a page of
code, and ask whether to go on or to quit. Nobody can answer that, because what
one would have to know is not there: was it me, is my progress safe, and what
can I do now?

**In scope:** how a failure gets from the engine to the game, to whoever plays
and to whoever makes it.

**Not in scope:**

- What a game does about it: saves, a new connection, a report to its authors.
  The engine has none of these.
- Failures of the engine itself. If it cannot go on, no script can help.
- What is said about a mistake, and how it is found. That is the
  [diagnostic](../../scripting/script-diagnostics.md).
- Mistakes in what somebody types in [the console](console.md). They are its
  answer.

## What happens

The [mockup](mockups/console.html) shows the situations with a mark.

| #   | Situation                                                     | What the person does and sees                                                                                                                        |
| --- | ------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------- |
| F1  | A script fails, and the game has nothing prepared for it ◆    | The crane does not move any more, and all else goes on. A notice on the picture says `Crane has stopped working`, and below it file, line and reason |
| F2  | They go on playing ◆                                          | After ten seconds the notice becomes a small mark with a number. It stays as long as something is broken                                             |
| F3  | An author wants to know what is broken ◆                      | `errors` in the [console](console.md#the-words) lists it, with everything that is known                                                              |
| F4  | The author corrects the script ◆                              | It is read again, the crane moves, and the mark is gone                                                                                              |
| F5  | Twelve cranes with the same script fail                       | One notice: `12 nodes have stopped working`, with the script                                                                                         |
| F6  | A game for one person has its own way to say it               | It hears of the failure, stops, and offers the last save, in its own words and its own style                                                         |
| F7  | It happens in a game with many players                        | Nothing stops, because the world is on a server. The client loads its own part again, or connects anew. The server starts a part of its world again  |
| F8  | The game wants to write a save, and something is broken       | It asks what has failed, and decides itself. A good save is not lost to a broken world                                                               |
| F9  | An addon shows failures better than the game does             | It listens too. It needs nothing that the game does not have                                                                                         |
| F10 | The script that shows failures fails itself                   | No event is sent for it. It is stopped, so nobody listens any more, and the engine shows this failure and all that follow                            |
| F11 | A script fails while the scene starts, before anybody listens | The engine shows it. Whoever comes later finds it among those that are there                                                                         |
| F12 | Somebody wants the game to stand still at a failure           | They set a [breakpoint](debugger.md#what-it-can-wait-for) for it                                                                                     |
| F13 | An agent follows the game from outside                        | It gets the failure as an event of the topic `diagnostic`                                                                                            |

## Today

What can be used as it is:

- **A script that fails is
  [stopped](../../scripting/script-instances.md#when-a-script-fails),** and the
  others go on. It is told once, and starts again when its text has been
  corrected.
- **What is known about it is a
  [diagnostic](../../scripting/script-diagnostics.md)**, with file, line,
  reason, node, slot and hook. A host can hear of each one, and the player sends
  them to other programs.

What is missing:

- **No script hears of it**, so a game cannot do anything about it.
- **Nothing is on the picture.** It stands in the log.
- **Nobody can ask what is broken now.**
- **An error in a listener is no diagnostic**
  ([#239](https://github.com/abdes/DroidNet/issues/239)).

## The idea

**The engine tells of a failure, and the game decides what it means.**

```mermaid
flowchart LR
  failure(["Script fails"]) --> engine["Engine<br/>stops it"]
  engine -->|script.failed| listener{"Somebody<br/>listens?"}
  listener -->|yes| game["The game<br/>shows and decides"]
  listener -->|no| notice["Notice of<br/>the engine"]
  engine --> files[("Log of<br/>the script")]
```

- **The engine cannot know how bad it is.** To it, a crane in the background and
  the script that counts the goals are the same: a script that has stopped.
- **Nothing has to be configured.** Whoever listens has taken over.
- **There is always somebody who shows it**, also when the one who should have
  shown it is what has failed.

## Terms

- **Failure**: the engine has stopped a script because it could not go on, or
  could not start it. Something in the game no longer works.
- **Broken**: a script that has failed and is not repaired.
- **Repaired**: it has been read again and has started, or its node or its scene
  is gone.
- **Owner**: whose script it is. Today it is always the game. Addons would have
  their own.
- **Notice**: what the engine shows if nobody else does.

## Design

### Parts

| Part                                                                       | Module    | It decides                                             | It refuses to                   |
| -------------------------------------------------------------------------- | --------- | ------------------------------------------------------ | ------------------------------- |
| [Scripting module](../../../src/Oxygen/Scripting/Module/ScriptingModule.h) | Scripting | What is a failure, what is broken now, and who is told | Decide what it means for a game |
| Notice                                                                     | Host      | How long a failure is shown, and how small             | Find out what has failed        |
| A listener                                                                 | The game  | What it means here, and how it is said                 | Hide it from the log            |

What they promise:

- **Scripting module.** Each failure is told exactly once: with an event, or, if
  nobody listens, with the notice. It is in the log and a diagnostic in any
  case. The broken script does not run again until it is repaired.
- **Notice.** It takes no key and no click from the game. It is there only for
  failures that nobody else was told of.

### What counts as a failure

A script of the game that raises an error in a hook, in a listener or while it
starts; one that [never comes back](console.md#limits); one that cannot be read
or compiled.

An error that a script catches itself is none. Neither is a line that it logs
with `oxygen.log.error`: this is something that it has to say, and it goes on.

A listener that somebody has made in [the console](console.md) can fail later,
when nobody thinks of it any more. The notice shows it, with "The console" in
place of a node. The game is not told, because nothing of it is broken.

### How it is told

A failure is an event like all others:

```lua
local function show(failure)
  panel:add(failure.node.name .. " has stopped working", failure.message)
end

for _, failure in oxygen.scripts.failures() do show(failure) end
oxygen.events.on("script.failed", show)
```

It is sent at the start of the next frame, and never from within the failure.
The broken script is stopped by then, and who hears of it finds a world in
order.

A script can fail before anybody listens, while the scene starts (F11). So
whoever shows failures first asks for those that are there.

**Whoever listens takes over.** As long as a script listens to `script.failed`,
the notice of the engine is quiet. The game can then speak to its player as a
player needs it. What it does with a failure is its own affair: a first version
may do no more than log it. There is no setting for the notice, so it is only
quiet where somebody has taken over.

### It cannot go round in circles

A script that listens to `script.failed` can fail as well, and would be told of
its own failure. So for a script that listens, no event is sent. It is stopped,
and its listener goes with it. Nobody listens any more, so the engine shows all
that is broken: this failure, and the one that it was about to tell (F10).

Longer ways end too. The one that shows failures may use a second script, and
that one fails: this is told to the first, and is over. A script fails once, and
is stopped. So there are never more events than scripts.

### The notice

The engine draws it with ImGui, which is a part of the engine. So it is there in
every program that has a window, whatever the game has for its own UI. A server
has no window. There a failure is in [the log of the script](logs.md).

It has a line with the name of the node, and a smaller one with file, line and
reason. The first is for whoever plays, and the second for whoever has to repair
it: a player can take a picture of it, and send it.

One script is one notice, on however many nodes it has failed (F5). At most
three stand under each other, and the last one counts the others. After ten
seconds only a mark is left, which counts what is broken now. It goes away when
the last one is repaired.

### Walk through: the last crate

```mermaid
sequenceDiagram
  participant crane as crane.lua
  participant engine as Engine
  participant game as Script of the game
  participant person as Player
  crane->>engine: 1. error in line 18
  Note over engine: 2. stopped,<br/>broken
  engine->>game: 3. script.failed
  Note over game: 4. the crane is<br/>needed to win
  game->>person: 5. last save?
  person->>game: 6. yes
```

1. There is no crate, and the script asks for its weight.
2. The engine stops the script. The other scripts have their turn, and the
   picture is drawn.
3. At the start of the next frame, the game hears of it.
4. It knows that this crane lifts the last crate. The engine could not know
   that.
5. It stops, since it is a game for one person, and says: "The crane is broken.
   This was not your mistake, and your last save is ten minutes old."
6. The scene is loaded again. Nothing is broken in it.

**When it fails.** The script of the game asks for the name of the node, and
there is none. It fails, and is stopped. The engine sends no event, since it was
the one that listened. Its notice shows both failures, plainly.

## Decisions

| #    | Decision                                          | Why                                                                                                                | Rejected                                                                                                                                                               |
| ---- | ------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------ | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| F-D1 | The game decides what a failure means             | The same one is scenery in one game, and the end of another. What helps is a save here, and a new connection there | The engine pauses, or asks whether to go on or to quit. In a game with many players there is no pause, and nobody can answer without knowing if their progress is safe |
| F-D2 | It is told with an event                          | Scripts know events. Several can listen, and it comes when the world is in order again                             | One function that a game sets, as in World of Warcraft. The last one who sets it wins, and it runs in the middle of the failure                                        |
| F-D3 | If nobody listens, the engine shows it            | A failure that nobody sees is taken for a bad game, and its author never hears of it                               | Show nothing unless one asks, as World of Warcraft does. Or a setting for the notice: it would be off in a game that shows nothing                                     |
| F-D4 | It is not a log                                   | A log can wait, and is for those who make the game. This concerns those who play it                                | Leave it in the log, as today                                                                                                                                          |
| F-D5 | The engine does not ask how important a script is | It would do nothing with the answer. A game that wants to know can tell it from the script                         | A mark in the script, such as `essential`. One more thing to keep right, and its only use would be a pause                                                             |

## Limits

- **In a paused game, scripts hear nothing**, so the event comes when it goes
  on. What is broken can be asked at any time, and the notice does not wait.
- **There are at most as many failures as there are scripts on nodes.** One that
  fails in each frame does so once.
- **What a script has done before it failed stays.** A crane that has let go of
  its crate half way has let go of it.
- **It costs nothing while nothing fails.**

## Proof

| Shows   | Given, when, then                                                                                                                                                                                                                                                                         | How                           |
| ------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------- |
| F1, F2  | A script that fails in its third frame, beside one that counts. The other counts on. One notice, and a mark after ten seconds                                                                                                                                                             | Unit test, Host; by hand      |
| F3, F4  | The same. `errors` has file, line, reason, node and hook. The file is corrected: the script runs, `errors` is empty, and the mark is gone                                                                                                                                                 | Unit test, Scripting; by hand |
| F5      | Twelve nodes with this script give one notice with 12, and 12 failures                                                                                                                                                                                                                    | Unit test                     |
| F6, F9  | Two scripts listen. Both hear of each failure once, in the next frame, with all that the [reference](#reference) names. There is no notice                                                                                                                                                | Unit test, Scripting          |
| F8, F11 | A script that fails before another one listens. `failures()` has it, until it is repaired or its node is destroyed                                                                                                                                                                        | Unit test, Scripting          |
| F10     | The one that listens fails. No event is sent, the notice shows it, and the next failure of another script too. A second listener would still hear of all but itself                                                                                                                       | Unit test, Scripting          |
| F12     | See [the debugger](debugger.md#proof)                                                                                                                                                                                                                                                     |                               |
| F13     | A client that has subscribed gets each failure once                                                                                                                                                                                                                                       | Unit test, player             |
| F6, F9  | An example in the Showcase: a crane that fails, and a script that takes over and logs what it hears. The line is in the [log](logs.md) of this script, and there is no notice. Without this script, the notice is there. It stands for the UI of a game or of an addon until there is one | By hand, and by an agent      |

## Impact

- **[Script events](../../scripting/script-events.md)** gets `script.failed`,
  and the [script API](../../scripting/script-api.md) gets
  `oxygen.scripts.failures()`.
- **[Script instances](../../scripting/script-instances.md)** says who hears of
  a failure.
- **[Script diagnostics](../../scripting/script-diagnostics.md)** includes
  errors in listeners.
- **[Debug UI](../../runtime/debug-ui.md)** gets the notice, which is there
  without being asked for.

## Reference

What a failure has, in the event and in `oxygen.scripts.failures()`:

| Field            | What it is                                                                    |
| ---------------- | ----------------------------------------------------------------------------- |
| `script`         | The script, such as `/Harbour/Scripts/crane.lua`                              |
| `line`, `column` | Where. Nothing, if it could not be read at all                                |
| `message`        | Why, on one line                                                              |
| `code`           | The [code of the diagnostic](../../scripting/script-diagnostics.md#the-codes) |
| `node`, `slot`   | Which one. The first slot is 1                                                |
| `hook`           | What it was doing, such as `on_gameplay` or `listener of crate.landed`        |
| `owner`          | Whose script it is                                                            |
| `frame`          | When                                                                          |
