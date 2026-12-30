# Debugging a running game

- **Purpose:** How a program, such as an agent or a test, stops a running game
  at the frame that it is looking for, and works in it frame by frame.
- **Status:** Proposed. Pausing and steps exist, breakpoints do not.
- **Reviewed:** 2026-12-29

[Why](#why) · [What happens](#what-happens) · [Today](#today) ·
[The idea](#the-idea) · [Terms](#terms) · [Design](#design) ·
[Decisions](#decisions) · [Limits](#limits) · [Proof](#proof) ·
[Impact](#impact) · [Reference](#reference)

A debugger stops a program at a line. This one stops a game at a frame. A
program says beforehand what it is looking for, and lets the game run at its
full speed. The game itself catches the moment, and stands. Then the program
looks at everything, changes what it wants, makes single frames, or goes on. It
can also run code in each of the next frames, and gets back what it recorded. It
is made for programs, through [remote control](../../runtime/remote-control.md).
People have [the console](console.md).

## Why

The crane drops its crate, but not always. It happens once in a few minutes, and
then within one frame: the hook is open, and the crate falls. An agent is asked
to find out why.

The game makes 100 frames in a second. When the agent asks "is the hook open?",
and has read the answer, the game is thirty frames further. If it steps instead,
it needs thousands of requests, and the game no longer runs as it does for a
player. Perhaps the crate never falls that way.

What it needs is what each programmer has for a program that is too fast to
watch: a breakpoint. "Stop when the hook is open and the crate is above the
ground." Then the game can run as fast as it likes. It cannot run past it.

**In scope:** when a game stops, how this is managed, and what can be done in
each frame on the way there.

**Not in scope:**

- Stopping within a frame, or at a line of a script. A processor does not stop
  in the middle of an instruction either.
- What the physics does in each of its steps. It could be collected as data for
  the frame, by the physics itself.
- What code can do, and what an answer looks like. Both are as in
  [the console](console.md#for-a-program).

## What happens

| #   | Situation                                                     | What the program does and gets                                                                                                                               |
| --- | ------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| B1  | It looks for a moment                                         | `debug.break` with `when: "hook.open and crate.world_position.z > 1"`, then `debug.continue`. The game runs. The answer comes when it stands, with the frame |
| B2  | It wants to look every 500 frames                             | `debug.break` with `after: 500`. The game stands after 500 frames                                                                                            |
| B3  | It wants to be there when a script fails                      | `debug.break` with `on: "error"`. The game stands in the frame of the error, and the answer has the diagnostic                                               |
| B4  | The game stands                                               | It runs code, takes pictures, thinks for a minute. Nothing has moved                                                                                         |
| B5  | It wants to go through the moment slowly                      | `ngin.step`, again and again. Each answer comes when the frame is over                                                                                       |
| B6  | It wants to know how a value got there                        | `debug.each` with `frames: 300` and `record: "crate.world_position.z"`. The answer has 300 values, one for each frame. The game has never stopped            |
| B7  | It wants to do something in each frame                        | `debug.each` with `frames: 300` and `code: "crate:translate(0, 0, 0.01)"`                                                                                    |
| B8  | It has lost track of its breakpoints                          | `debug.break` alone lists them: number, what each waits for, and how often it has stopped the game                                                           |
| B9  | One is no longer needed                                       | `debug.break` with `off: 2`                                                                                                                                  |
| B10 | The condition is still true when the game goes on             | It does not stop again at once. The condition has to be false once, and become true again                                                                    |
| B11 | Two breakpoints meet in one frame                             | The game stands once, and the answer names both                                                                                                              |
| B12 | The condition cannot be asked: there is no crate              | The game stands, with the error. Otherwise the program would wait for something that can never come                                                          |
| B13 | It makes 100 steps, and a breakpoint meets in the 40th        | The game stands there. The answer to the step says that 40 of 100 were made                                                                                  |
| B14 | It never happens                                              | The game runs on. The program calls its `debug.continue` off when it has waited long enough. The game goes on, and the breakpoint stays                      |
| B15 | A person at the window clicks "pause", or "go on"             | It counts. The answer to `debug.continue` says that somebody has paused the game. The person can go on at any time, also from a breakpoint                   |
| B16 | A person wonders why the game stands                          | The log says it: `paused by breakpoint 2: hook.open and …, frame 48210`                                                                                      |
| B17 | The scene is loaded again, or the game ends                   | The breakpoints are gone, and the answer to what still waits says why                                                                                        |
| B18 | The program goes away                                         | Its breakpoints go too. If the game stands at one of them, it goes on. A person who has never heard of the program does not have to free the game            |
| B19 | It wants to know what is at a place of a picture that it took | `host.pick` with the place gives the nodes there. The game stands, so the picture is still true                                                              |
| B20 | The program was started without scripts                       | `after` works. Whatever needs code is refused, with this reason                                                                                              |

## Today

What can be used as it is:

- **[Pause and steps](../../engine/pause-and-sessions.md).** A request to pause
  counts [before the next frame](../../../src/Oxygen/Engine/AsyncEngine.cpp)
  begins. So who asks for it at the end of a frame loses none. A step is a frame
  with a fixed length, and `ngin.step` answers when its frames are over.
- **A command can wait**, and
  [can be called off](../../runtime/commands.md#when-it-runs).
- **An error in a script** is a
  [diagnostic](../../scripting/script-diagnostics.md) that others can hear of.
- **`lifecycle`** tells all clients when a game is paused, and when it goes on.

What is missing:

- **Nobody asks a question in each frame.** A program can only ask from outside,
  and by then the frame is over.
- **`ngin.resume` answers at once.** It cannot say when the game stands again.
- **All commands are offered to people**, in the console and the palette, also
  those that only a program has a use for.

## The idea

**The frame is the program counter of a game: it can stand at any frame, and
never inside of one.**

```mermaid
flowchart LR
  running(["Running,<br/>full speed"]) -->|breakpoint| standing(["Standing,<br/>between two frames"])
  standing -->|continue| running
  standing -->|step| standing
  standing -->|run, dump,<br/>snapshot| standing
```

- **The game catches the moment, not the program.** The question is asked
  inside, at the end of each frame. So it does not matter how fast the game is,
  or how slow the one who waits.
- **Between two requests nothing is lost.** The game stands, or it runs towards
  the next breakpoint.
- **When to stop is a list that can grow.** The first three are enough to find
  most things. A new one, such as an event of a script, changes nothing else.

## Terms

- **To stand**: the game is paused, between two frames. All that belongs to one
  frame has happened, and nothing of the next one.
- **Breakpoint**: something that the game waits for, with a number. When it
  comes, the game stands. The program that has set it owns it.
- **To meet**: a breakpoint meets in the frame in which what it waits for has
  come.
- **Recording**: the values of an expression, one for each frame.
- **Frame of the game**: one in which gameplay runs. A frame in a pause is none.

## Design

### Parts

| Part                                                          | Module  | It decides                                             | It refuses to             |
| ------------------------------------------------------------- | ------- | ------------------------------------------------------ | ------------------------- |
| Debugger                                                      | Control | Whether the game stands after this frame, and says why | Know Luau, or the scene   |
| Breakpoint                                                    | Control | Whether what it waits for has come                     | Stop anything itself      |
| [Script console](console.md#parts)                            | Engine  | What an expression is worth, and which scripts failed  | Know what it is asked for |
| [Engine](../../../src/Oxygen/Engine/IAsyncEngine.h)           | Engine  | When a pause and a step count                          | Know why it is paused     |
| [Dispatcher](../../../src/Oxygen/Control/CommandDispatcher.h) | Control | When a command starts, and who waits for it            | Know what a breakpoint is |

What they promise:

- **Debugger.** When a breakpoint meets, not one more frame of the game is made
  until somebody asks for it. While there is no breakpoint and nothing is
  recorded, it does nothing at all.
- **Breakpoint.** It is asked once at the end of each frame of the game, in the
  order in which the breakpoints were set. It answers yes or no, or that it
  cannot be asked. Asking changes nothing in the debugger. If the expression
  itself changes the game, this is what its author wanted.
- **The answer of `debug.continue`** comes once: when the game stands, when it
  has ended, or when it is called off.

### When it is asked

At `kFrameEnd`. All scripts have had their turn, the places of all nodes are
worked out, and the picture is drawn. So the condition is about the same state
that the picture shows, and that the program finds when it looks.

The code of `debug.each` runs in `kSceneMutation`, as in
[the console](console.md#where-code-runs), because it may change the scene. What
it records is asked at the end of the frame, like a condition. So a change and
its effect are in the same row.

### What it can wait for

| Kind    | It meets                                                                                                                                                        |
| ------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `after` | When so many frames of the game have been made. Then it is used up                                                                                              |
| `when`  | When the expression becomes true. If it is true the first time that it is asked, this counts. Afterwards it has to be false once before it can meet again (B10) |
| `on`    | When something happens. At first this is `error`: a script of the game [has failed](failures.md) in this frame                                                  |

Each kind is a small piece of code that answers one question for each frame. The
debugger does not know them apart. So an event, a node that is destroyed, or the
end of the universe can be added when somebody needs it.

### Continue

`debug.continue` is `ngin.resume` for somebody who waits. It lets the game go
on, and answers when it stands again:

```json
{ "jsonrpc": "2.0", "id": 21, "method": "debug.break",
  "params": { "when": "hook.open and crate.world_position.z > 1" } }
{ "jsonrpc": "2.0", "id": 22, "method": "debug.continue" }
```

```json
{ "jsonrpc": "2.0", "id": 21, "result": { "output": "breakpoint 1",
  "data": { "breakpoint": 1 } } }
{ "jsonrpc": "2.0", "id": 22, "result": { "output": "breakpoint 1, frame 48210",
  "data": { "stopped_by": "breakpoint", "breakpoints": [ 1 ],
            "frame": 48210, "frames": 1326 } } }
```

`stopped_by` is `breakpoint`, `request` when somebody has paused the game, or
`end` when the game has ended. A breakpoint that could not be asked, or that
waited for an error, adds the diagnostic. If there is no breakpoint, the answer
comes at once, since there is nothing to wait for.

### In each frame

`debug.each` takes `frames`, and `code`, `record` or both. The game runs at its
full speed, or stands if it stood and makes these frames as steps:

```json
{
  "jsonrpc": "2.0",
  "id": 23,
  "method": "debug.each",
  "params": { "frames": 300, "record": "crate.world_position.z, hook.open" }
}
```

The answer has one row for each frame, with its number and the values in the
order of the expression. With `file`, the rows go into a file in
[`captures`](../../runtime/workspace.md#a-plain-name) instead, and the answer
has the path. An error in the code ends it, and the answer has the rows until
then. A breakpoint that meets on the way stops the game and ends it too.

What it costs is the time of the code, in each frame. Who sends it decides what
is worth it.

### Who sees it

These are commands like all others, with one list, one way to be checked, and
one kind of answer. They are marked as made for programs. So the console and the
palette do not offer them, and `help` does not list them. `cmd.list` does, and
that is where an agent looks. Nothing is forbidden: who types the whole name can
use them.

### Walk through: the crate that falls

```mermaid
sequenceDiagram
  participant agent as Agent
  participant debugger as Debugger
  participant engine as Engine
  participant scripts as Script console
  agent->>debugger: 1. break when hook.open …
  agent->>debugger: 2. continue
  debugger->>engine: 3. go on
  loop each frame
    debugger->>scripts: 4. is it true?
  end
  scripts-->>debugger: 5. yes, frame 48210
  debugger->>engine: 6. pause
  debugger-->>agent: 7. breakpoint 1
  agent->>scripts: 8. dump hook
```

1. The agent says what it is looking for. The breakpoint gets the number 1.
2. It sends `debug.continue`, and waits.
3. The game runs at 100 frames a second. A person can play it meanwhile.
4. At the end of each frame, the debugger asks.
5. After three minutes, a gust of wind opens the hook.
6. The pause is asked for in the same frame, and counts before the next one
   begins.
7. The agent has its answer. The log tells the person why the game stands.
8. It finds that the wind is stronger than the hook can hold. It halves the wind
   with `run`, and makes ten steps to see that the crate stays.

**When it fails.** The agent wrote `hok.open`. At the end of the first frame the
game stands, and the answer says `attempt to index nil with 'open'`. The agent
corrects it. Had the debugger taken this as "not true", it would have waited for
ever.

## Decisions

| #    | Decision                                                    | Why                                                                                     | Rejected                                                                                                              |
| ---- | ----------------------------------------------------------- | --------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------- |
| B-D1 | The frame is the unit                                       | The whole world belongs to one moment there                                             | A line of a script, or a step of the physics. One half of the harbour would be older than the other                   |
| B-D2 | Breakpoints are set before, and the game runs at full speed | Nothing can outrun a question that is asked inside                                      | Make steps until it is true. The game would run in another rhythm than for a player, and the mistake may not show     |
| B-D3 | A condition meets when it becomes true                      | One can go on from it                                                                   | Whenever it is true. The game would stand again after each frame                                                      |
| B-D4 | A condition that cannot be asked stops the game             | A misspelled name is found at once                                                      | Take it as false. It is quiet, and wrong                                                                              |
| B-D5 | It is made for programs                                     | They need answers and many small questions. A person has the picture, a pause and steps | Words in the console as well. People would have to read past them, and nobody would type them                         |
| B-D6 | Its commands stand in the one list of commands              | One way to check, to answer and to follow. A person can repeat what an agent does       | An interface of its own in the control server, against [what it stands for](../../runtime/remote-control.md#the-idea) |
| B-D7 | Three kinds of breakpoints to begin with                    | They find most things, and more can be added without a change to the rest               | All that one can think of                                                                                             |
| B-D8 | Breakpoints end with the program that has set them          | A game must never stand for somebody who has left                                       | Keep them, as the variables of the console. A game would stop for no reason that anybody knows                        |

## Limits

- **A condition is asked once in each frame**, so whatever is true only within a
  frame is missed.
- **32 breakpoints at once.**
- **`debug.each` makes at most 100,000 frames**, and an answer has rows of at
  most 1 MiB. What is more ends it, and the answer says so. A file has no such
  limit.
- **Each expression has the time limit of [every call](console.md#limits)**, so
  one that never ends cannot hold the game.
- **While nothing is set, nothing is asked.** The debugger costs one look at an
  empty list in each frame.

## Proof

| Shows         | Given, when, then                                                                                                                                  | How                           |
| ------------- | -------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------- |
| B1, B10       | A counter that a script raises in each frame, back to 0 after 9. `when: n == 5` stands at 5, and after going on at the next 5, ten frames later    | Integration test, engine loop |
| B2            | `after: 500` makes 500 frames of the game, and not 501. Frames in a pause do not count                                                             | Integration test, engine loop |
| B3, B12       | A script that fails in its third frame, and a condition with a misspelled name. The game stands in that frame, and the answer has line and message | Integration test, engine loop |
| B4, B5        | A game that stands. After 100 pictures the counter is the same. A step raises it by one                                                            | Integration test, engine loop |
| B6, B7        | 300 frames with code that moves a node, and a recording of its place. 300 rows without a gap, each with the effect of the code in its frame        | Integration test, engine loop |
| B8, B9, B11   | Three breakpoints. Two meet in one frame, and are named. One is switched off, and no longer meets or stands in the list                            | Unit test, Control            |
| B13           | 100 steps, and a breakpoint in the 40th. The answer says 40 of 100                                                                                 | Integration test, engine loop |
| B14, B15, B17 | A call that waits. It is called off, the game is paused by somebody else, the game ends. Each time it is answered once, with its reason            | Unit test, Control            |
| B16           | The log has one line for each stop, with the breakpoint and the frame                                                                              | Unit test, Control            |
| B18           | A client whose connection breaks while the game stands at its breakpoint. The game goes on, and a pause that a person has asked for stays          | Integration test, server      |
| B19           | A picture of a game that stands. The pixel of the crane in it gives the crane                                                                      | By an agent, in the player    |
| B20           | An engine without the scripting module. `after` works, `when` is refused                                                                           | Unit test, Control            |

## Impact

- **[Remote control](../../runtime/remote-control.md)** gets the commands, and
  tells the debugger when a client leaves.
- **[Commands](../../runtime/commands.md)** gets the mark for commands that are
  made for programs.
- **[Pause and sessions](../../engine/pause-and-sessions.md)** stays as it is.
  `ngin.pause`, `ngin.step` and `ngin.resume` keep their names, and people have
  their buttons.

## Reference

| Command          | Parameters                                                  | Answer                                                  |
| ---------------- | ----------------------------------------------------------- | ------------------------------------------------------- |
| `debug.break`    | One of `when`, `after`, `on` and `off`, or none for a list  | The number of the breakpoint, or the list               |
| `debug.continue` | None                                                        | Why the game stands, in which frame, and after how many |
| `debug.each`     | `frames`, and `code`, `record` or both. `file` for the rows | One row for each frame                                  |
