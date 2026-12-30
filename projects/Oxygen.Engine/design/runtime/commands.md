# Commands

- **Purpose:** Why everything that somebody does to a running program is a
  command, and what follows from this for buttons, keys, the console and other
  programs.
- **Status:** Built.
- **Reviewed:** 2026-12-28

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

A button that is clicked, a key that is pressed, a line in the console, a window
that is closed and a request from another program all do the same thing: they
run a command. A command has a name, says what it takes, and gives an answer
when it is done, also when this takes many frames. So whatever a person can do
in the window, a program can do too, and gets a real answer. And whoever watches
sees what the others have done.

## Why

Somebody looks for the reason why a crate falls through the quay. They press
"pause", then "step", forty times, and look at the shadows in between. Tomorrow
they have to do it again, and on the other computer too. They would like to let
a program do it: a script, a test, or an agent that they simply tell what they
want to know.

In most engines this is a second engine beside the first. The buttons call one
function, the console another, and for programs there is an interface that
somebody has added later. It can do a tenth of what the buttons can. "Play" in
the toolbar loads the new files, "play" from outside does not. And whoever sends
"step" is told "yes" at once, and has to guess when the frame is over.

It gets even harder when something has gone wrong. What did the tester click
before the crash? Nobody knows, because a click leaves no trace.

## What happens

| #   | Situation                                              | What happens                                                                             |
| --- | ------------------------------------------------------ | ---------------------------------------------------------------------------------------- |
| X1  | Somebody clicks "step"                                 | The command `ngin.step` runs in the next frame                                           |
| X2  | Somebody types `ngin.step 3`                           | The same, with three frames. The console shows the answer when they are over             |
| X3  | A program sends `ngin.step` with `frames: 3`           | The same. It gets its answer when the three frames have been made                        |
| X4  | Somebody asks what can be done                         | A list of all commands, with what each takes, what it gives, and if it can run now       |
| X5  | A value is wrong: a window 5 pixels wide               | The command does not run. The answer says "width: 5 is below the minimum 64"             |
| X6  | The third command of a line is misspelled              | Nothing of the line runs                                                                 |
| X7  | A command cannot run now, because the window is closed | It says so, with the reason. A button is grey, and shows the same reason                 |
| X8  | "Play" takes two seconds                               | The picture goes on. The answer comes when the scene is there, or has failed             |
| X9  | Whoever waits for a command gives up                   | It is called off                                                                         |
| X10 | Two commands are sent at once: "5 steps", then "go on" | They take effect in this order                                                           |
| X11 | A module adds a command                                | It is in the console, in the palette and there for programs. Nothing else has to be done |
| X12 | The module goes                                        | [Its commands go too](../engine/modules.md#when-a-module-fails)                          |
| X13 | A command never ends                                   | The log names it, once. It can be listed, and called off                                 |

## The idea

**Whatever changes a running program from outside is a command, whoever does
it.**

```mermaid
flowchart LR
  button(["Button"]) --> dispatcher["Dispatcher"]
  key(["Key"]) --> dispatcher
  console(["Console"]) --> dispatcher
  program(["Program,<br/>agent"]) --> dispatcher
  dispatcher -->|next frame| command["Command"]
  command -->|answer| dispatcher
  dispatcher --> events["Events:<br/>who did what"]
```

Four things follow, and none of them needs work of its own:

- **Nobody can do less.** There is no interface for programs that somebody has
  to keep up with the buttons. The buttons use it.
- **Everybody gets the same answer.** The same limits, the same reasons, the
  same result.
- **Everything describes itself.** The declaration of a command is its help, its
  completion in the console, and the schema that a program reads.
- **Everything leaves a trace.** A command says who has started it, so a click
  of a person and a request of an agent stand in the same list.

## Terms

- **Command**: something that can be done, with a name such as `ngin.step`, a
  label for people, a help text and its parameters.
- **Source**: who has started it: the console, a button, a key, a program, a
  file of settings, or the program itself.
- **Answer**: what a command gives back. A status, a text for people, and data
  for programs.
- **Job**: a command while it runs. It has a number.
- **Variable**: a named value that can be changed while the program runs, such
  as `gfx.vsync`. To set one is a command too.
- **Line**: what somebody types in the console. It can hold several commands.

## Design

### Parts

| Part                                                       | It decides                                         | It refuses to                     |
| ---------------------------------------------------------- | -------------------------------------------------- | --------------------------------- |
| [Commands](../../src/Oxygen/Commands/README.md)            | Which commands there are, and if a call is right   | Know what a frame is, or a button |
| [Console](../../src/Oxygen/Console/README.md)              | What a line means, and the values of the variables | Keep commands of its own          |
| [Dispatcher](../../src/Oxygen/Control/CommandDispatcher.h) | When a command runs                                | Know who may do what              |
| [Engine](../../src/Oxygen/Engine/IAsyncEngine.h)           | Who can add a command: every module, and services  | Run one                           |
| Buttons, keys, [control server](remote-control.md)         | Which line or call they send                       | Change anything themselves        |

What they promise:

- A command that has started has valid arguments. Its code never has to look at
  a text.
- What the text of an answer tells, its data tells too, as values. No program
  has to read numbers out of a sentence.
- The answer comes when the effect is there, and not when the command was
  accepted.
- Commands take effect in the order in which they came, whoever has sent them.
- Every command that has run is told as an event, with its source and its
  outcome.

### What counts

An **interaction** is anything that changes the state of the engine, the scene
or the window: play and pause, view modes, what is shown, variables, content,
the end of the program. All of it is a command. This holds for the toolbar of
the host, for the panels of the examples, and for a tool that somebody writes
next year.

Two things are not:

- **What happens inside a control**: typing in the input line, moving the cursor
  in a list, opening a menu. It changes nothing outside of it.
- **A person who plays.** The keys that steer the ship go straight to the
  [actions](../content/input-assets.md) of the game. A command for each would
  only cost time. A program has no keyboard, so for it there are commands that
  [press the keys](host.md#keys-and-mouse-for-a-program).

### Saying what a command is

```cpp
registry.Register(CommandDefinition {
  .name = "host.window.size",
  .label = "Window Size",
  .help = "Resize the window's framebuffer, in physical pixels",
  .params = {
    CommandParam { .name = "width", .type = ParamType::kInt,
      .required = true, .min_value = 64.0, .max_value = 16384.0 },
    CommandParam { .name = "height", .type = ParamType::kInt,
      .required = true, .min_value = 64.0, .max_value = 16384.0 },
  },
  .availability = [this](const CommandContext&) { return CanResize(); },
  .handler = [this](const CommandArgs& args, const CommandContext&) {
    return Resize(args.GetInt("width"), args.GetInt("height"));
  },
});
```

From this one piece of code come:

- in the console: `host.window.size 1280 720`, or `height=720 width=1280`, with
  completion and `help`;
- in the [palette](debug-ui.md#console-and-palette): "Window Size";
- for a program: a call with `{"width": 1280, "height": 720}`, and a JSON Schema
  that says what is allowed;
- the check of the values, which is the same for both, down to the wording of
  the message (X5);
- the reason why it cannot run now (X7).

A module adds its commands when it [joins](../engine/modules.md#joining).

### When it runs

A command that somebody sends waits for the start of the next
[frame](../engine/frame.md). There, all that are waiting begin, in the order in
which they came. This is the one place in a frame where the world may be changed
from outside, and it is the same for all. A click takes effect at most one frame
later, and never in the middle of something.

**A command can take its time** (X8). It is then a
[coroutine](../engine/coroutines.md), and can wait for a frame, for a file or
for another command. `ngin.step` waits until its frames have been made. "Play"
waits until the scene is there. The answer comes at the end.

**Order holds nevertheless** (X10). Each command runs until it first waits, and
only then the next one begins. "5 steps" has asked for its steps before "go on"
cancels them. Then both go on side by side.

**A job can be called off** (X9): by whoever waits for it, by going away, or by
anybody with `cmd.cancel`. The command decides what this undoes. A job that
still runs after 600 frames is named in the log (X13).

### Lines

A line is read whole before any of it runs. So a mistake at its end leaves
nothing half done (X6). Then its commands run one after the other, and stop at
the first that fails. Only what a person has typed goes into the history of the
console.

A file that `exec` runs is a list of lines. They run in the same way, one after
the other, and each is a command of its own: it can wait for frames, and leaves
its event. The first that fails ends the file, and the answer says which line it
was. Who calls the file off calls off the line that is running.

A program in which people type sends the line as it is, with `cmd.run`. It does
not have to know what `;` or a quote means, and the commands do what they do in
the console. Each is a command of its own, as in a file. The answer has what
each of them has said.

`gfx.vsync false` is short for `cvar.set gfx.vsync false`. So a variable is
changed by a command, with everything that this brings: limits, answer, trace.

### Who may do what

Each source can be forbidden to run commands, or those for developers or for
cheating. In a build that is given to players, the last two are never allowed,
are not listed, and cannot be run. No build is marked as such today.

A program that is connected may do all that a person at the console may. What
protects this door is said in
[remote control](remote-control.md#who-may-come-in).

### Walk through: forty steps

An agent looks for the frame in which the crate falls through.

```mermaid
sequenceDiagram
  participant agent as Agent
  participant server as Control server
  participant dispatcher as Dispatcher
  participant step as ngin.step
  agent->>server: 1. step, frames 1
  server->>dispatcher: 2. run and wait
  Note over dispatcher: 3. next frame
  dispatcher->>step: 4. start
  Note over step: 5. waits for<br/>its frame
  step-->>dispatcher: 6. 1 of 1 ran
  dispatcher-->>server: 7. answer, event
  server-->>agent: 8. done
```

1. The agent has read in the list that the command takes `frames`.
2. The server checks the call as the console would. It waits, and the picture
   goes on.
3. At the start of the next frame, the dispatcher takes what has come.
4. The command asks the engine for one step.
5. It waits until the frame has been made. How long that takes is not its
   affair.
6. It says how many frames were asked for, and how many ran.
7. The dispatcher tells everybody who listens that `ngin.step` has run, for
   whom, and how it ended.
8. Only now does the agent have its answer. The frame is over, and it can look.

**When it fails.** The person at the window loses patience and clicks "go on"
while the agent has 60 steps running. The engine forgets the steps that are
left. The agent does not wait for ever: it is told that 23 of 60 ran before they
were called off. In the events it finds the click.

## Decisions

| #     | Decision                                                     | Why                                                                                                     | Rejected                                                                                                                  |
| ----- | ------------------------------------------------------------ | ------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------- |
| RC-D2 | Commands start at the start of a frame, whoever sends them   | One order and one place for all                                                                         | Run a click at once and a request later. The same action would behave in two ways                                         |
| RC-D5 | Commands are a module of their own. The console uses them    | Buttons, games and programs need commands without a console, and a console that ships must stay small   | The console holds the commands, and gives them a text. Everybody would have to write texts, and read texts                |
| RC-D7 | The engine only holds the list. Running them is another part | Every module adds commands, so the list must be the engine's. Nothing else must                         | The engine runs them too. It would have to know jobs, events and programs                                                 |
| RC-D8 | Buttons and keys call the dispatcher directly                | A click needs no socket and no JSON                                                                     | Everything through the server. A program without a server could then not be used                                          |
| RC-D9 | They take effect in the order in which they came             | Who sends "step" and then "go on" gets what was meant                                                   | Start all at once. Which one came first would depend on how often each waits inside                                       |
| X-D1  | The answer comes with the effect                             | Whoever drives the program never has to guess or to wait a second to be sure                            | "Accepted", the simplest. Each script would be full of pauses                                                             |
| X-D2  | A command says what it takes, and gets it checked            | One place for limits, and one text for each mistake                                                     | A list of words that each command reads itself. This is what most consoles do, and no program can find out what they want |
| X-D4  | A program can send a line                                    | Only the console knows what a line means. A second reader would differ from it, and nobody would notice | The program takes the line apart. A command whose text is code, such as a script, would be cut at its first `;`           |
| X-D3  | A line is read whole before it runs                          | A mistake at the end does not leave half of it done                                                     | Read and run one after the other                                                                                          |

## Limits

- **For what somebody does, not for each frame.** A click, a request, a hundred
  in a second.
- **At most one frame of delay.** When the program makes 10 pictures a second,
  this is a tenth of a second.
- **What a command undoes when it is called off is its own affair.** Whoever
  stops to wait for "play" has not stopped the game.

## Reference

How a command is written, and all kinds of parameters and statuses, is in the
README of [Commands](../../src/Oxygen/Commands/README.md). These are always
there:

| Command                                     | What it does                                                                                                                                       |
| ------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------- |
| `help`, `find`                              | For people: what there is                                                                                                                          |
| `cmd.list`                                  | The names of all commands, and what each does. Short, so that a program can read it whole                                                          |
| `cmd.describe`                              | For programs: everything of one command, with the schemas of what it takes and gives, the order of its parameters in a line, and if it can run now |
| `cvar.list`                                 | The names of all variables, and what each is for. As short                                                                                         |
| `cvar.get`, `cvar.set`                      | One variable: its value, with its type, unit, limits and allowed values, and setting it                                                            |
| `cmd.run`                                   | Runs a line as the console would                                                                                                                   |
| `exec`                                      | Runs a file of lines                                                                                                                               |
| `cmd.jobs`, `cmd.cancel`                    | What is running, and calling it off                                                                                                                |
| `ngin.pause`, `ngin.resume`, `ngin.step`    | [Pause and steps](../engine/pause-and-sessions.md). `ngin.step` answers when its frames have run                                                   |
| `ngin.session.end`                          | Ends the game, and answers when it has ended                                                                                                       |
| `ngin.quit`                                 | Ends the program                                                                                                                                   |
| `host.window.…`, `host.snapshot`, `input.…` | The window, pictures of a view, and the keys and the mouse: [host](host.md#reference)                                                              |
| `ui.console`, `ui.palette`                  | Shows and hides them                                                                                                                               |
| `gfx.capture.…`                             | Takes a [frame capture](host.md#command-line) for RenderDoc or PIX                                                                                 |

The names begin with the part that they belong to: `ngin`, `gfx`, `cntt` for
content, `scripting`, `host`, `ui`. `ngin.session.begin` comes from the
application, because it knows [what to play](player.md#playing).
