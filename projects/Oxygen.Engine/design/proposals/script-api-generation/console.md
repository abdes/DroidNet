# Talking to a running game

- **Purpose:** How a person asks a running game something in Luau, changes it,
  and sees what comes of it.
- **Status:** Proposed. None of it is on the branch.
- **Reviewed:** 2026-12-29

[Why](#why) · [What happens](#what-happens) · [Today](#today) ·
[The idea](#the-idea) · [Terms](#terms) · [Design](#design) ·
[Decisions](#decisions) · [Limits](#limits) · [Proof](#proof) ·
[Impact](#impact) · [Reference](#reference)

Who works on a game knows its script API already. So the console gets few words,
and Luau does the rest: `run` does something, `dump` shows it, `watch` keeps it
on the screen, and `runfile` takes what is longer than a line from the
[work area](../../runtime/workspace.md) of the game. What one sees can be
pointed at, and is then called `this`. A program from outside can use the same
words, and gets data. It is a tool for looking and trying: what is typed is gone
with the game, and there is no undo.

## Why

The crane on the quay stops half way. Nobody knows why. Its script has a number
for the load that it can lift, and perhaps the crate is heavier.

To find out, somebody writes a line into the script that prints the number,
saves, and starts the harbour again. Then a line for the crate. Then they would
like to try half the weight, and write that into the script too. After an hour,
the answer is there, and so are nine lines that have to come out again. One is
forgotten.

What they needed was one question, one change, and one look at what follows. The
game was running all the time, and it knew all the answers.

**In scope:** the words of the console for scripts, how code gets there, what
comes back, and the same for programs.

**Not in scope:**

- What a script may do: [the script API](../../scripting/script-api.md). The
  console gets nothing that a script does not have, except what
  [is said below](#the-console-and-the-scripts-of-the-game).
- How the scripts of a game are written, [cooked](../../cooking/scripts.md) and
  [started](../../scripting/starting-scripts.md). Nothing here replaces it.
- Stopping the game at a certain frame, and working in it frame by frame. That
  is [the debugger](debugger.md), which is made for programs.
- [Where files are](../../runtime/workspace.md) that one runs, or saves.
- [Where scripts log](logs.md), and how an author finds their own lines.
- What happens [when a script of the game fails](failures.md). The console only
  has a word to ask for it.
- Messages for the player: "The tide is coming in". A game and its addons need a
  place for the few that matter, and it is a part of the game. It is neither the
  console nor the log.
- An editor in the game, macros, recording. They can be written in Luau by
  whoever misses them.

## What happens

The [mockup](mockups/console.html) shows the situations with a mark. Its console
works.

| #   | Situation                                               | What the person or the program does and sees                                                                                                                                                                  |
| --- | ------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| L1  | They want to know something ◆                           | `run crane.light.range` shows `12`                                                                                                                                                                            |
| L2  | They want to change it ◆                                | `run crane.light.range = 20`. The lamp is brighter in the next picture                                                                                                                                        |
| L3  | They see something, and do not know its name ◆          | With the console open they click on it. It gets a frame, the console says `this = Crane`, and `run this.light.range = 20` works                                                                               |
| L4  | They want all of it ◆                                   | `dump this.light` shows every property with its value                                                                                                                                                         |
| L5  | They want to see how it changes ◆                       | `watch crate.world_position` puts it into the corner of the picture, where it goes on. The same line again takes it away                                                                                      |
| L6  | They ask themselves what goes on ◆                      | `events` puts a list on the picture: what scripts send and who hears it, as it happens, the newest first. They go on typing. `events` again takes it away                                                     |
| L7  | They want to know what a script holds ◆                 | `inspect Crane` shows the scripts of the node, with their parameters, fields and variables                                                                                                                    |
| L8  | They do not remember what it is called ◆                | They type `run crane.light.` and press Tab: the properties are there, with their types                                                                                                                        |
| L9  | They misspell it: `crane.light.rang` ◆                  | `Light: 'rang' is not a member of it. Did you mean 'range'?`. Nothing has changed                                                                                                                             |
| L10 | The code has quotes, `;` or `#` in it                   | It arrives as it was typed. Nothing has to be escaped                                                                                                                                                         |
| L11 | It takes more than one line ◆                           | They write `try.lua` in their own editor, in the folder `scripts` of the [work area](../../runtime/workspace.md), and `runfile try.lua`. Then again, after each change. A mistake names the file and the line |
| L12 | The game is paused ◆                                    | All words work. What is changed can be seen in the next picture, and nothing else moves                                                                                                                       |
| L13 | The code never ends: `while true do end` ◆              | After five seconds it is stopped, with an error that names the line. The game goes on                                                                                                                         |
| L14 | A listener that was made in the console fails later     | The [notice](failures.md#the-notice) on the picture says `The console` and its line, and the listeners of the console end. The scripts of the game are not affected                                           |
| L15 | A watched value is gone: the crane was destroyed ◆      | Its row says so, and stays. If it comes back, the value does too                                                                                                                                              |
| L16 | The scene is loaded again, or another one               | `this` and all that was defined are gone. The rows stay, as in L15                                                                                                                                            |
| L17 | They click on nothing, or on the sky ◆                  | `this` stays what it was, and the console says that nothing is there                                                                                                                                          |
| L18 | The program was started without scripts                 | The words are not there, and the console says so, as for each unknown command                                                                                                                                 |
| L19 | They do not know the name of the file, or where it is ◆ | `runfile` alone lists the files, the newest first, and says which folder it is. `runfile cr` and Tab offer those that fit                                                                                     |
| L20 | The file is not there ◆                                 | The answer names the full path at which it was looked for                                                                                                                                                     |
| L21 | They want to read what the scripts have logged          | It is in [files](logs.md), and each addon can have its own. The console has none of it, except what their own code has logged: that stands under its answer                                                   |
| L22 | Something in the game is broken ◆                       | `errors` lists the scripts that [have failed](failures.md), with place, reason and node                                                                                                                       |
| L23 | The studio has scripts that all of them use             | `scripts add c:/projects/fightclub/dev-scripts`, once. From then on, `runfile god-mode.lua` finds them too                                                                                                    |

## Today

What can be used as it is:

- **Every command is there for people and for programs.** It has one name, one
  check of its values, and one answer that holds
  [a text and data](../../runtime/commands.md#the-idea). It can take several
  frames.
- **The renderer knows which node is under the mouse.** It gives the nodes that
  have [visible pixels](../../../src/Oxygen/Vortex/Types/ViewPick.h) in a
  rectangle of a view, and the place in the world. The host does not ask it yet.
- **The scripting module can run a text**, and says whether it
  [has worked](../../../src/Oxygen/Scripting/Module/ScriptingModule.h). Only
  tests use this. It returns no values.
- **A program can take a picture** of a view, press keys, pause and step, and
  follow the log.
- **A changed script is [read again](../../scripting/reloading-scripts.md)**, by
  itself or with `scripting.reload_all`.

What is in the way:

- **The console takes a line apart before it knows which command it is for.** It
  [splits](../../../src/Oxygen/Console/Internal/Parser.cpp) at every `;`, drops
  what follows a `#`, and takes the quotes away. `find_one("Crane")` arrives as
  `find_one(Crane)`.
- **It completes only names of commands and variables**, compared with the
  [whole line](../../../src/Oxygen/Console/Internal/Registry.cpp). The
  [design of the debug UI](../../runtime/debug-ui.md#console-and-palette) says
  that values and parameters are completed too.
- **Gameplay
  [does not run in a pause](../../engine/pause-and-sessions.md#a-paused-frame).**
  Code that waits for it would wait until somebody goes on.
- **What scripts log is written into the console**, between the lines that
  somebody types. Each line runs a hidden
  [command](../../../src/Oxygen/Scripting/Api/Core/Log.cpp) for that.
- **No program writes its log into a file.** It goes to the terminal, and a
  program that was started without one loses it.
- **Nothing ends a script that does not end.**

## The idea

**Luau is the language of the console. A word only says what shall become of the
code.**

```mermaid
flowchart LR
  person(["Person"]) -->|types| word["run · dump · watch"]
  agent(["Agent, test"]) -->|sends| word
  mouse(["Click"]) -->|this| code
  word --> code["Luau in the<br/>running game"]
  code -->|text| person
  code -->|data| agent
```

- **There is little to learn.** Nine words, and the API that one uses anyway.

- **Nothing has to be added for each question.** Whatever the API can tell can
  be asked, by a person and by a program.
- **What the API lacks shows at once.** If a thing cannot be asked in the
  console, a script cannot ask it either. The place to repair it is the API.

## Terms

- **Code**: Luau that somebody types or sends. A kind of parameter of a command,
  such as a number or a text.
- **Console space**: the variables that code has defined. One space for all who
  talk to the game, so a person sees what an agent has made. It ends with the
  session of the game.
- **`this`**: the node that was last pointed at. An ordinary variable of the
  console space, which can also be set by hand.
- **Watch**: an expression that is worked out again and again, with its place on
  the screen.
- **Word**: one of the commands of this proposal.

## Design

### Parts

| Part                                                | Module    | It decides                                                    | It refuses to                         |
| --------------------------------------------------- | --------- | ------------------------------------------------------------- | ------------------------------------- |
| Code parameter                                      | Commands  | That a value is code, and who can complete it                 | Know Luau                             |
| Line reader                                         | Console   | Where the arguments of a command end                          | Look into code                        |
| Script console                                      | Engine    | What can be asked of the running scripts. It is an interface  | Know how it is done                   |
| Live code                                           | Scripting | How code runs, what it finds, and what comes back             | Keep anything longer than the session |
| Call monitor                                        | Scripting | When a call into a script has taken too long                  | Cost anything while all goes well     |
| Pointer                                             | Host      | Which click is meant for the console, and which node it meets | Know what a script does with the node |
| On the picture                                      | Host      | Where the watches and the events stand on the screen          | Work out a value                      |
| [Event log](../../../src/Oxygen/Control/EventLog.h) | Control   | Who hears of the events of scripts                            | Collect them while nobody has asked   |

The host does not depend on the scripting module. It finds the script console
through the engine, as it finds the
[compilation service](../../../src/Oxygen/Engine/Scripting/IScriptCompilationService.h).
A program without scripts has none, and then no words either (L18).

What they promise:

- **Code parameter.** A command with one gets, from a line, everything after its
  name, exactly as it was typed. Its other parameters can only be given by name,
  by a program. A command has at most one.
- **Line reader.** It reads a line once, from left to right: a name, then the
  arguments that this command takes, then the next name. The arguments end at
  the next `;`, or for code at the end of the line. So
  `gfx.vsync false; run a = 1; b = 2` sets the variable, and runs
  `a = 1; b = 2`. As before, nothing of a line runs when a name or a value in it
  is wrong. Whether code can be compiled is only known when it is its turn.
- **Live code.** Code runs on the main thread, in the frame in which the command
  starts, in the phase `kSceneMutation`. It is compiled as a whole first: a
  mistake in how it is written means that nothing of it has run. When it raises
  an error, what it has done before stays. It is always answered.
- **Call monitor.** No call into a script takes longer than the limit and about
  a quarter more, whether it comes from the console or from the game. A script
  cannot catch the error and go on.
- **Pointer.** Only while the console is open, a click into the main view is for
  the console, and the game does not get it. It changes `this` or leaves it, and
  never the scene.

### Where code runs

In a pause there is no gameplay, but `kSceneMutation` runs in every frame: tools
move things there too. Scripts may change the scene in it, and the places of all
nodes are worked out right after it. So the picture of the same frame shows what
the code has done, also in a pause (L12).

That is all that happens then. An event that code sends in a pause waits until
the game goes on. A body that was moved stands in its new place, and the physics
finds it there then.

### The console and the scripts of the game

Code in the console sees the same `oxygen` as every script, and the variables
that the scripts share. What it defines goes into the console space, and no
script finds it there by accident. Two names exist only here:

- **`this`**;
- **`dofile(path)`**, which runs a file and gives back what it returns, so that
  one file can use another. A script of the game does not have it: its files
  come from the content.

Listeners that code makes belong to the console. They end with the session, or
when one of them fails (L14).

If the code is an expression, its value is the answer. `run a, b` shows both.

### The words

| Word             | What it does                                                                                                             |
| ---------------- | ------------------------------------------------------------------------------------------------------------------------ |
| `run <code>`     | Runs it, and shows its values on one line                                                                                |
| `runfile [file]` | Runs a file, and shows the values that it returns. Alone, it lists what [can be run](#more-folders-with-scripts)         |
| `scripts`        | Shows the folders in which `runfile` looks. `scripts add` and `scripts remove` [change them](#more-folders-with-scripts) |
| `dump <code>`    | The same, with tables and objects opened, three deep                                                                     |
| `watch <code>`   | Shows the value of an expression on the screen. The same expression again takes it away                                  |
| `events [name]`  | Shows the events that have the name, or a part of it, on the screen, as they are heard. Again, and they are gone         |
| `inspect [node]` | The scripts of a node: `this`, if none is given. If the node has none, the scripts of the nearest node above it that has |
| `errors`         | Lists the scripts that have failed, with place, reason and node                                                          |
| `reload`         | Reads all scripts of the scene again                                                                                     |

**The console is a conversation.** One asks, and it answers. What goes on by
itself, the watches and the events, stands on the picture, and never writes into
the console. So an answer stays where it was, however much happens in the game.

**What goes on by itself is stopped by saying it again.** This holds for `watch`
and `events`, and there is no second word for it.

**A watch** is worked out ten times in a second, not in each frame. An error
stands in its row, and not in the log: a watched value may be gone for a while
(L15).

**The events** stand under the watches: the last ten, the newest first, each
with who has heard it. The same event again raises the number behind it, and
takes no new line. What nobody listens to is marked, because it is often a
misspelled name. What the engine sends in every frame, such as `frame.start`, is
left out, unless it is asked for by name. In a pause the list stands still, and
can be read.

### More folders with scripts

`scripts add <folder>` adds a folder in which `runfile` and `exec` look for a
plain name. `scripts remove <folder>` takes it away, and `scripts` alone shows
all of them, in their order.

The list is in `settings/scripts.json`, and can be changed by hand. It is read
when it is needed, so a change counts at once:

```json
{
  "folders": ["c:/projects/fightclub/dev-scripts", "d:/shared/oxygen-scripts"]
}
```

They are searched in this order. The folder `scripts` of the work area always
comes first. It is not in the list, so nobody can lose it. The first file with
the name is taken, and the answer has its full path. So whoever wants to change
a script of the studio for themselves puts a copy into their own folder.

A folder that is not there is passed over, and `scripts` says so. If the list
cannot be read, `runfile` names the place of the mistake, unless the file is in
`scripts`.

### Scripts for looking, and scripts of the game

What `runfile` runs belongs to the people who make the game. It has no
parameters, no node and no hooks, and nothing starts it but `runfile`. The
cooker does not know these folders, and no scene can name a file in them. When
an idea is good, its author writes a script of the game, and it goes the way of
[all scripts](../../cooking/scripts.md).

### Finding the names

Tab completes what stands before the cursor (L8). A parameter can say who knows
its values. For code, this is live code: it looks up the variables and the
fields that are named, and offers what the type at the end has, with the types
and comments of the API. It **never calls a function to find out**. So
`crane.light.` is completed, and `find_one("Crane").` is not. For a file, it
offers the files in all folders for scripts that have the letters in their name,
the newest first.

A wrong name in code is answered as in every script, with what may have been
meant (L9).

### Pointing at something

The console is open, and the mouse is over the harbour. The node under it gets a
thin frame. A click takes it (L3). Lamps, sounds and empty nodes have nothing
that can be seen, so they cannot be clicked. One clicks what hangs on them, and
goes up: `run this = this.parent`.

A click is a command like all others, `host.pick`, with the place in the view.
So a program can use it too, with a place in a picture that it has taken (L22).

### For a program

A program sends the same words, and gets data:

```json
{ "jsonrpc": "2.0", "id": 12, "method": "run",
  "params": { "node": "/Harbour/Crane", "code": "return this.crate.mass" } }
{ "jsonrpc": "2.0", "id": 12, "result": { "output": "400",
  "data": { "values": [ 400 ], "log": [] } } }
```

- **`code`** can have many lines.
- **`node`** is `this`, for this code only.
- **`log`** has what this code has logged. What the scripts of the game log
  stands in the [event log](../../runtime/remote-control.md#following), with the
  number of its frame.
- An error is a
  [diagnostic](../../scripting/script-diagnostics.md#what-a-diagnostic-says),
  with file, line and code.

The events of scripts are a topic, `script_event`. They are only collected when
somebody has subscribed.

A game that runs is faster than each program that asks it from outside. To catch
a moment, or to follow a value through the frames, there is
[the debugger](debugger.md).

### Values as data

| In Luau                       | In the answer                                               |
| ----------------------------- | ----------------------------------------------------------- |
| Number, text, `true`, `nil`   | The same in JSON                                            |
| Vector                        | `[1, 2, 3]`                                                 |
| List                          | An array                                                    |
| Other table                   | An object. Keys that are not texts become texts             |
| Node                          | `{ "node": "/Harbour/Crane" }`                              |
| Light, or another object      | `run`: its type and text. `dump`: its properties, by name   |
| Function, coroutine           | Its type                                                    |
| What is too deep or too large | `{ "cut": 1840 }`, with the number of entries that are left |

### Walk through: why does the crane stop?

```mermaid
sequenceDiagram
  participant person as Person
  participant host as Host
  participant renderer as Renderer
  participant code as Live code
  person->>host: 1. click on the crane
  host->>renderer: 2. what is here?
  renderer-->>host: 3. Crane
  host->>code: 4. this = Crane
  person->>code: 5. dump this.crate
  code-->>person: 6. mass = 400
  person->>code: 7. watch this.crate.world_position.z
  person->>code: 8. run this.crate.mass = 200
  Note over host: 9. the row climbs<br/>past 2.0
```

1. The console is open, so the click is for it.
2. The host asks for one pixel of the main view.
3. The next picture is drawn, and the answer comes with it.
4. The console says `this = Crane`.
5. `dump` waits for `kSceneMutation` of the frame.
6. The crate weighs 400. The script lifts 250.
7. The height stands in the corner now: 2.0, and it stays there.
8. The weight is halved. Nothing was written into a file.
9. The crane goes on. The person closes the console and corrects the crate in
   the scene.

### Walk through: code that never ends

```mermaid
sequenceDiagram
  participant agent as Agent
  participant code as Live code
  participant monitor as Call monitor
  agent->>code: 1. while not crate.landed do end
  Note over code: 2. the frame<br/>does not end
  monitor->>code: 3. five seconds
  code-->>agent: 4. error, console:1
  Note over code: 5. the game goes on
```

1. The agent wanted to wait for the crate. But while its code runs, the game
   stands still, and the crate can never land.
2. The call is the same as at the last look. The monitor looks from a thread of
   its own, about once a second.
3. After the limit, it makes Luau ask at the next turn of the loop, and raises
   the error there.
4. The agent reads that its code did not come back, and in which line.
5. It sets a [breakpoint](debugger.md) for `crate.landed` instead. Now the game
   makes its frames, and is asked after each one.

## Decisions

| #     | Decision                                                     | Why                                                                                                        | Rejected                                                                                                                                                                     |
| ----- | ------------------------------------------------------------ | ---------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| L-D1  | Luau, and few words                                          | Who works on a game knows it already. World of Warcraft has worked this way for twenty years               | A command for each question. There would be dozens, and always one too few                                                                                                   |
| L-D2  | `run` has to be said                                         | One always knows what happens. A misspelled command stays a misspelled command                             | Whatever is no command is Luau. `gfx.vsnc false` would become an error in a script                                                                                           |
| L-D3  | The words stand alone, without the name of a module          | They are typed all day, like `help` and `find`                                                             | `scripting.run`, as the names of [all other commands](../../runtime/commands.md#reference) are made. One would have to know where a word belongs                             |
| L-D4  | Code is a kind of parameter                                  | The console can leave it alone, and every command that takes code gets it right                            | Quote it. Code has quotes itself. Or a mark on a text parameter: two marks could then contradict each other                                                                  |
| L-D5  | Code runs in `kSceneMutation`                                | It runs in a pause, may change the scene, and the same picture shows it                                    | In gameplay, where most scripts run. In a pause, the answer would never come                                                                                                 |
| L-D6  | The same words for people and programs                       | [Nobody can do less](../../runtime/commands.md#the-idea). What an agent does, a person can repeat          | A second interface for agents. It would be behind the first one                                                                                                              |
| L-D7  | One console space for all                                    | An agent finds the crane, and the person beside it uses the same variable                                  | One for each client. More to explain, and nothing to hand over                                                                                                               |
| L-D8  | No undo                                                      | It is for people who know that they change a running game. Loading the scene again is the way back         | Remember what was changed. It cannot be done for everything, so nobody could rely on it                                                                                      |
| L-D9  | It is there wherever there is a console                      | Who wants to know how a game works finds out anyway. For all others it is useful                           | Leave it out of a game that is given to players. It would protect nothing                                                                                                    |
| L-D10 | What goes on by itself stands on the picture                 | One looks at the crane, and goes on typing. Answers and events do not get mixed up                         | Lines in the console. Ten events in a second, and one's own answer is gone. Or a window of their own: the debug UI [stays small](../../runtime/debug-ui.md#decisions) (U-D6) |
| L-D12 | `runfile` is a word of its own                               | It is typed again and again, without quotes, and its file name can be completed                            | `run try.lua`. This is Luau too, the field `lua` of `try`, and the console would have to guess. Or `run dofile("try.lua")`, which is right, and tedious                      |
| L-D13 | Logs go into files, and not into the console                 | A log is read afterwards, and searched. In the console it stands in the way, and is gone when it is needed | Show the logs of scripts in the console, as today. The more scripts a game has, the less one can use the console                                                             |
| L-D14 | Folders are added by name, and the order is that of the list | One sees where a script comes from. Nothing is searched that nobody has asked for                          | A fixed folder in each project. Or search below the project: the same name twice, and nobody knows which one runs                                                            |

## Limits

- **A call may take 5 seconds**, unless `scripting.time_limit_ms` says something
  else. It is long enough for each script that ends. Zero is without a limit,
  and a debugger that is attached stops the clock.
- **Memory has no such limit.** Code that fills it for five seconds can end the
  program.
- **While nobody uses it, it costs nothing that can be measured**: no watch, no
  list of events, and no look at a clock when a script is called.
- **Eight watches at once**, ten times in a second. They run inside the frame,
  so a slow expression makes the game slower. Its row then shows its time.
- **An answer has at most 1,000 entries, four deep, and texts of 64 KiB.** If
  `dump` in the console has more, the whole goes into a
  [file](../../runtime/workspace.md), of at most 16 MiB in `captures`, and the
  answer names it. On the screen it is one line for `run`, and 40 for `dump`.
  What is left out is counted.
- **`dump` and Tab know the properties of an object only where the API is
  [generated](../../scripting/script-api-generation.md)**. An object of an area
  that is written by hand shows its type and text.
- **An optimized script has no names of variables**, so `inspect` shows only its
  parameters and fields. `--optimize-scripts=false` keeps them.

## Proof

| Shows         | Given, when, then                                                                                                                                                                                                                    | How                           |
| ------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ | ----------------------------- |
| L1, L2, L4    | A lamp with range 12. Its range is asked, set to 20, and dumped: 12, then 20 in the engine, then every setting by name                                                                                                               | Unit test, Scripting          |
| L3, L17       | A cube before the sky. A pick on it makes `this` that node. A pick beside it changes nothing                                                                                                                                         | Test on the GPU; by hand      |
| L5, L15, L16  | A watched position. It follows the node, says that it is gone when the node is destroyed, and comes back with the scene                                                                                                              | Unit test; by hand            |
| L6            | Two scripts and an event. The event is in the list with its listeners, `frame.start` is not, and 100 of them are one line with 100. The console has not got a line                                                                   | Unit test                     |
| L7            | A node without a script below one with a script. `inspect` shows the script above                                                                                                                                                    | Unit test                     |
| L8, L9        | `crane.light.` offers `range` with its type, and calls nothing. `rang` is refused with `range`                                                                                                                                       | Unit test                     |
| L10           | A line with quotes, `;`, `#`, and `text=5` arrives unchanged, alone and after another command. A second code parameter is refused                                                                                                    | Unit test, Commands, Console  |
| L11, L19, L20 | A folder `scripts` with a file that returns 7 and one with a mistake in line 3. `runfile` gives 7, names the line, lists both with the newest first, and names the full path of a third. A script of the game has no `dofile`        | Unit test                     |
| L21           | A script and code in the console both log a line. The console has only its own. The files: see [logs](logs.md#proof)                                                                                                                 | Unit test, Scripting          |
| L23           | The same name in `scripts` and in two added folders. The one in `scripts` runs, then, without it, the one of the first folder. The list is changed by hand, and the order with it. One folder is missing, and the list has a mistake | Unit test                     |
| L22           | See [failures](failures.md#proof)                                                                                                                                                                                                    |                               |
| L12           | A paused game. A changed place is in the picture of the same frame, an event that was sent has not been heard, and no script has run                                                                                                 | Integration test, engine loop |
| L13           | A loop, a loop that catches errors, and a loop in a coroutine. Each ends with its line in the time that is promised, and the next `run` works                                                                                        | Unit test                     |
| L14           | A listener of the console and one of a script. The first fails. The second still hears                                                                                                                                               | Unit test                     |
| L18           | An engine without the scripting module. `run` is an unknown command                                                                                                                                                                  | Unit test                     |

## Impact

- **[Commands](../../runtime/commands.md)** gets the kind of parameter, and says
  that a few names stand alone. What it says about commands for developers does
  not hold for these words (L-D9).
- **The console** reads a line in one pass. `rest_of_line` stays for texts.
- **[Debug UI](../../runtime/debug-ui.md)** gets the rows and the click. Its
  sentence about completing values becomes true.
- **[Remote control](../../runtime/remote-control.md)** gets the topic
  `script_event`.
- **[Script API](../../scripting/script-api.md)**: the phases in which a
  function may be called hold for the console too. What may only be done in
  gameplay is refused, with that reason.
- **`oxygen.log`** no longer writes into the console, and the hidden command for
  it goes. The [script API](../../scripting/script-api.md) says so. A line that
  the log leaves out then costs next to nothing.
- **`scripting.reload_all` becomes `reload`.** `ExecuteScript` of the scripting
  module goes, and its tests use live code.

## Reference

```cpp
registry.Register(CommandDefinition {
  .name = "run",
  .label = "Run Script Code",
  .help = "Run Luau in the game, and show its values",
  .params = {
    CommandParam { .name = "code", .type = ParamType::kCode, .required = true },
        CommandParam { .name = "node", .type = ParamType::kString },
  },
  // …
});
```

| Setting or command        | What it is                                                       |
| ------------------------- | ---------------------------------------------------------------- |
| `scripting.time_limit_ms` | How long one call into a script may take. 5000; 0 is no limit    |
| `host.pick x y`           | The nodes at a place of the main view, the nearest first         |
| `script_event`            | The topic with the name, the phase and the listeners of an event |
