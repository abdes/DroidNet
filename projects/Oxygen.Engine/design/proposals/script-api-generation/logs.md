# The logs of scripts

- **Purpose:** Where the lines go that scripts log, and how the author of a
  script gets their own, and only those.
- **Status:** Proposed. Scripts can log. Everything goes into one stream.
- **Reviewed:** 2026-12-29

[Why](#why) · [What happens](#what-happens) · [Today](#today) ·
[The idea](#the-idea) · [Terms](#terms) · [Design](#design) ·
[Decisions](#decisions) · [Limits](#limits) · [Proof](#proof) ·
[Impact](#impact) · [Reference](#reference)

A script cannot write to the disk. It can ask the game for a log of its own,
with a name in its declaration. The game opens the file, and is the only one
that writes into it. From then on, all that the script logs stands in a file
with this name, and also what the engine has to say about it when it fails.
Several scripts can share a log, so an addon has one. Nobody else's lines are in
it. If the game does not give it one, its lines are in the log that all scripts
share. The engine keeps one log with everything in order, for the cases in which
that is what one needs.

## Why

Somebody writes an addon for the harbour game that shows the tides. It has three
scripts. Now and then the water is an hour late, and they want to know why. So
they log each hour that they have worked out.

Then they look for their lines. There are forty in an evening. Between them
stand those of the crane, of the ships, of twelve other addons, and a thousand
about the renderer. They search for "tide". The ships log that word too.

They also log what is needed for a hard case, as `debug`. It never appears. The
players have a release of the game, and there such lines do not exist.

**In scope:** where a line of a script goes, what it looks like, which lines are
written, and how one finds them.

**Not in scope:**

- What the engine logs about itself.
- What has to be told to [whoever plays](failures.md), and messages of a game to
  its player.
- Files that a script writes for other purposes. It has none.

## What happens

| #   | Situation                                         | What the person does and sees                                                                                           |
| --- | ------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------- |
| O1  | An author wants a log of their own                | They write `log = "tides"` into the declaration. `tides.log` has all that this script logs, and nothing else            |
| O2  | An addon has three scripts                        | Each of them says `log = "tides"`. Their lines stand in one file, in the order in which they came, each with its script |
| O3  | A script says nothing about a log                 | Its lines are in `scripts.log`, together with those of all others that say nothing                                      |
| O4  | One of the scripts fails                          | [The failure](failures.md) is in `tides.log` too, with place and reason, among the lines that lead to it                |
| O5  | The author wants to see what comes in             | They have the file open in their editor. It has the same place in each run                                              |
| O6  | It happened yesterday                             | The logs of the last ten runs are there, each in a folder with its time                                                 |
| O7  | They need the `debug` lines, in a release         | `log.tides debug` in the console, or `--cvar log.tides=debug` when the game is started. Only this log gets more lines   |
| O8  | An addon of somebody else logs too much           | `log.ships off`                                                                                                         |
| O9  | A player shall send a log                         | They send `tides.log`. It has what the author needs, and nothing about anything else                                    |
| O10 | The tide depends on the order of all things       | `engine.log` has every line of everybody, with its log                                                                  |
| O11 | The name is no good: `"../../tides"`, `"engine"`  | The script is refused when it is cooked, and when it is read, with the reason. It is a name, and not a path             |
| O12 | A script logs in each frame                       | The file does not grow for ever. When it is full, the oldest half goes, and a line says so                              |
| O13 | The disk is full, or the folder cannot be written | The game goes on. The terminal has one line about it                                                                    |
| O14 | Two players run on one computer                   | The second one writes beside the first, in a folder with its number                                                     |
| O15 | A program wants the lines of one log              | It gets them with the topic `log`, and each line has its log                                                            |
| O16 | Somebody types `run oxygen.log.info("here")`      | It stands under the answer, in [the console](console.md)                                                                |
| O17 | The game does not give the script a log           | The script does not notice. Its lines are in `scripts.log`, and one line there says why                                 |

## Today

What can be used as it is:

- **Scripts log** with `oxygen.log.trace`, `debug`, `info`, `warn` and `error`.
- **A script
  [declares itself](../../scripting/script-parameters.md#the-declaration)**
  once, with `oxygen.script { … }`. The cook reads this without running it. A
  field that it does not know is
  [refused](../../../src/Oxygen/Scripting/Analysis/DeclarationExtractor.cpp).
- **The engine knows whose code runs**: a listener belongs to the script that
  [has made it](../../../src/Oxygen/Scripting/Bindings/EventRuntime.h).
- **A line has a channel** when it goes to
  [another program](../../../src/Oxygen/Control/EventLog.h).

What is in the way:

- **All lines go into one stream**, that of the engine. It goes to the terminal,
  and no program writes it into a file.
- **`trace` and `debug` are
  [not there](../../../src/Oxygen/Scripting/Api/Core/Log.cpp) in a release.**
  Nothing can switch them on.
- **A line says nothing about where it comes from**, neither script nor node.
- **Each line is also written into the console**, with a hidden command.

## The idea

**A script asks for a log by name. The game keeps it, and puts there all that
belongs to the script.**

```mermaid
flowchart LR
  moon["moon.lua<br/>log = tides"] --> tides[("tides.log")]
  water["water.lua<br/>log = tides"] --> tides
  crane["crane.lua"] --> scripts[("scripts.log")]
  engine["Engine"] --> all[("engine.log")]
  tides -.-> all
  scripts -.-> all
```

- **A script gets no file.** It has a name, and no path, no handle and no
  function that opens, reads or deletes anything.
- **Nothing in the code changes.** `oxygen.log.info` is the same as before, also
  in a function that is called later.
- **The engine can write there too**, because it knows the name. So a failure
  stands where its author looks.
- **A log has a switch of its own**, because it is a thing with a name.

## Terms

- **Log**: lines that belong together, with a name, such as `tides`. One file in
  each run.
- **Line**: a time, a frame, a level, a place, a node and a text.
- **Level**: `trace`, `debug`, `info`, `warn`, `error`. A log writes the lines
  from its level on. `off` writes none.
- **Run**: from the start of a program to its end.

## Design

### Parts

| Part                                                                                 | Module    | It decides                                          | It refuses to            |
| ------------------------------------------------------------------------------------ | --------- | --------------------------------------------------- | ------------------------ |
| [Declaration check](../../../src/Oxygen/Scripting/Analysis/DeclarationExtractor.cpp) | Scripting | If a name is good                                   | Know if the log is there |
| Script log                                                                           | Scripting | To which log a line belongs, and if it is written   | Open a file              |
| Log files                                                                            | Host      | Where a log is on the disk, how large, and how long | Know what a script is    |
| [Event log](../../../src/Oxygen/Control/EventLog.h)                                  | Control   | Which programs get a line                           | Filter for the files     |

What they promise:

- **Script log.** A line that is not written costs next to nothing: its text is
  not even made. Lines of one log stand in the order in which they were logged.
- **Log files.** A line is handed over, and the game does not wait for the disk.
  When a script fails, or the program ends, all that was handed over is written.
  When the disk fails, the game does not.

### Asking for a log

```lua
local Tides = oxygen.script {
  log = "tides",
  params = { harbour = oxygen.param.string { default = "Tarbert" } },
}
```

This is a request, and the game answers it. Usually it says yes. If it cannot,
because there are [too many](#limits), the script runs as before, and its lines
are in `scripts.log`, with the reason once. A script need not ask whether it has
got one: nothing that it does depends on it.

The name has small letters, digits, `-` and `_`, and at most 40 of them. It is
written down as it is, like all of a declaration, so the cook can check it.
`engine` and `scripts` are taken.

A function that several scripts use logs for the one that is running. What it
says while it works for the tides stands with the tides.

A log belongs to its name. Whoever says the same name writes into the same file.
This is how the scripts of an addon share one. Two addons with the same name for
a log would share it too, and only the script in each line would tell them
apart. This ends when the engine knows addons: each then has a folder of its own
in the work area, for all that it asks the game to write:

```text
└── addons/
    └── tides/
        ├── tides.log
        └── settings.json
```

What a script does before its declaration, and a script that cannot be read at
all, has no log yet. This is in `scripts.log`.

### Where the files are

In the [work area](../../runtime/workspace.md) of the game:

```text
logs/
├── engine.log                everything, in order
├── scripts.log               scripts that have not named a log
├── tides.log
└── 2026-12-27 21-40-03/      an earlier run
    ├── engine.log
    └── tides.log
```

The present run always has the same place, so an editor can keep a file open
(O5). When the program starts, what is there goes into a folder with its time.
The last ten are kept.

A log without a line has no file.

### A line

```text
21:44:10.312  48210  info   water.lua:31  Quay   high tide in 42 minutes
21:44:10.329  48212  debug  moon.lua:12   Moon   phase 0.482
21:44:11.050  48255  FAIL   water.lua:33  Quay   attempt to perform arithmetic on nil
```

Time, number of the frame, level, place, node, text. In `engine.log`, the name
of the log stands before the place. The number of the frame is the one that
[pictures](../../runtime/remote-control.md#following) and
[breakpoints](debugger.md) have, so one can lay them side by side.

### Which lines are written

Each log has a [variable](../../runtime/commands.md#terms), `log.<name>`, with
its level. It is `info` if nobody says anything. It is there as soon as a script
has named the log, and Tab in the console finds it. A level that is given
earlier, with [`--cvar`](../../runtime/player.md) at the start, waits for the
log. So the first lines of a script are not lost.

`trace` and `debug` are there in a release too. They are not written, unless
somebody asks for them. The one who needs them is the author of an addon, and
they have nothing but a release.

The level counts for the file of the log and for `engine.log`. A failure is
written whatever the level is, also when it is `off`.

### Walk through: the late tide

```mermaid
sequenceDiagram
  participant water as water.lua
  participant log as Script log
  participant files as Log files
  participant author as Author
  water->>log: 1. debug, "phase"
  Note over log: 2. whose code runs?<br/>log = tides
  Note over log: 3. log.tides is debug
  log->>files: 4. tides, engine
  water->>log: 5. fails
  log->>files: 6. FAIL, tides, engine
  author->>files: 7. open tides.log
```

1. A listener of `water.lua` works out the next tide.
2. It was made by this script, so the line belongs to the log that the script
   has named.
3. The author has asked for `debug`. Otherwise it would end here, before the
   text was made.
4. The line goes to both files, and the game goes on.
5. There is no harbour of this name, and the script counts with nothing.
6. The engine stops it, and writes this into the same log.
7. The author sees forty lines, and the last one is the reason.

**When it fails.** The player has sent `engine.log`, since it was the largest.
Each line in it has the name of its log, so the author keeps those with `tides`,
and has the same forty.

## Decisions

| #    | Decision                                        | Why                                                                                                                                     | Rejected                                                                                                                                |
| ---- | ----------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------- |
| O-D1 | The script names its log in its declaration     | It is said once, counts for all that the script does, and the engine knows it. So failures get there too                                | `local log = oxygen.log.open("tides")`. Each script carries it around, one line is soon logged without it, and the engine cannot use it |
| O-D2 | A script asks for a log, and the game writes it | Scripts have no access to the disk, and a log is no reason to begin with it. An addon comes from somebody whom the player does not know | A path, or a file that the script opens itself. It would be the only way for a script to reach the disk                                 |
| O-D3 | The same name is the same log                   | An addon with ten scripts has one log, and nothing has to be set up                                                                     | A log for each script. Ten files, and the order between them is lost                                                                    |
| O-D4 | `engine.log` has everything as well             | Sometimes the order of all things is the question                                                                                       | Only in one place. Somebody would have to put many files together by their times                                                        |
| O-D5 | `trace` and `debug` are there in a release      | Authors of addons have nothing else                                                                                                     | Leave them out, as today. They would be there only for those who build the engine                                                       |
| O-D6 | Scripts without a name share `scripts.log`      | A small game needs no names, and still does not have to look between the lines of the renderer                                          | Into `engine.log` only. Or refuse a script without a log                                                                                |
| O-D7 | Not in the console                              | [It is a conversation](console.md#the-words). A log is read afterwards, and searched                                                    | Show them there, as today. The more scripts a game has, the less one can use the console                                                |

## Limits

- **16 MiB for each log in each run.** When it is full, the older half goes
  (O12). `engine.log` has 64 MiB.
- **The last ten runs**, and no more than 1 GiB in all.
- **What was logged in the last moment before a crash of the engine** can be
  lost, except for failures of scripts.
- **A line has at most 4 KiB.** What is longer is cut, with a mark.
- **128 logs at once.** The next ones share `scripts.log`, and it says so.
- **A line that is not written** costs a look at the level. One that is written
  costs making the text and handing it over.

## Proof

| Shows       | Given, when, then                                                                                                                                                                                                | How                  |
| ----------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------- |
| O1 to O3    | Two scripts with the same log, one with another, and one without. Each file has its own lines, in order. `engine.log` has all of them                                                                            | Unit test, Scripting |
| O4          | A script that logs, and fails in a listener. The failure is the last line of its log                                                                                                                             | Unit test, Scripting |
| O5, O6, O14 | Twelve runs. The present one has its fixed place, and ten older ones are there. A second program at the same time has its own folder                                                                             | Unit test, Host      |
| O7, O8      | A release. `debug` lines are not there, then there after the variable is set, and only in this log. Given with `--cvar`, they are there from the first line of the script. With `off`, only a failure is written | Unit test, Scripting |
| O9, O10     | A line has time, frame, level, place, node and text, and in `engine.log` the name of its log                                                                                                                     | Unit test, Scripting |
| O11         | `"../../tides"`, `"Tides"`, `"engine"`, an empty name, and a name that is worked out. Each is refused with its place, by the cook and by the engine                                                              | Unit test, Analysis  |
| O12, O13    | A log that gets more than it can hold. A folder that cannot be written. The game goes on, and says it once                                                                                                       | Unit test, Host      |
| O15         | A client gets a line with its log                                                                                                                                                                                | Unit test, Control   |
| O16         | The line stands under the answer, and in no log of a script                                                                                                                                                      | Unit test, Scripting |
| O17         | 129 scripts, each with a log of its own. All of them run. The lines of the last one are in `scripts.log`, with the reason once                                                                                   | Unit test, Host      |

## Impact

- **[Script parameters](../../scripting/script-parameters.md)**: the declaration
  gets the field `log`, with its own mistakes among the
  [codes](../../scripting/script-diagnostics.md#the-codes).
- **[Script API](../../scripting/script-api.md)**: `oxygen.log` no longer writes
  into the console, and all its levels are there in a release.
- **[Host](../../runtime/host.md)** writes the files.
- **[Remote control](../../runtime/remote-control.md)**: a line of the topic
  `log` has the name of its log.
- **[Player](../../runtime/player.md)**: `--cvar` for a log that nobody has
  named yet is no mistake. If nobody names it until the end, the warning comes
  then.
- **The hidden command** that wrote each line into the console goes.

## Reference

| What             | Values                                                                 |
| ---------------- | ---------------------------------------------------------------------- |
| `log = "<name>"` | In `oxygen.script { … }`. `a` to `z`, `0` to `9`, `-`, `_`; at most 40 |
| `log.<name>`     | `trace`, `debug`, `info`, `warn`, `error`, `off`. Usually `info`       |
| `log.scripts`    | The same, for scripts that have not named a log                        |
