# The workspace of a game

- **Purpose:** The one folder on the disk in which a running game keeps its logs
  and settings, and a person keeps what they need to look into it.
- **Status:** Built.
- **Reviewed:** 2026-12-28

[Why](#why) · [What happens](#what-happens) · [Before](#before) ·
[The idea](#the-idea) · [Terms](#terms) · [Design](#design) ·
[Decisions](#decisions) · [Limits](#limits) · [Proof](#proof) ·
[Impact](#impact) · [Reference](#reference)

Each game has one folder, usually in the profile of the user: its workspace. The
logs are there, the settings, what somebody has captured of the running game,
and the scripts with which they look into the running game. A plain file name is
enough, because each command knows what kind of file it has. The game writes
there, and the person does. The scripts of the game do not. The engine never
deletes what a person has saved.

## Why

Somebody looks into the crane of the harbour. They take a picture, and it is in
the temporary folder, between the files of forty other programs. They write a
few lines for the console to try something, and have to think where to put them.
They land beside the scripts of the game, and are nearly committed. They change
the exposure, and the test that somebody runs next is too dark, because it reads
the same settings.

The next day they want to go on. The picture is gone.

**In scope:** where a game and the people who work on it put files while it
runs.

**Not in scope:**

- What is in the files, and the commands that read and write them. Each has its
  own design.
- Saves of a player. A game decides about these itself.
- Caches, such as compiled scripts. They can be made again, and programs share
  them.

## What happens

| #   | Situation                                                                             | What the person does and sees                                                                                                     |
| --- | ------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------- |
| W1  | They want to see what a game has left                                                 | They open one folder. A line in the terminal says at the start where it is                                                        |
| W2  | They write some console lines to try something                                        | They save them in `scripts`, and type `exec try.txt`                                                                              |
| W3  | They take a picture, with a name or without                                           | It is in `captures`, and the answer has the full path                                                                             |
| W4  | They want a file from somewhere else                                                  | They give a full path, such as `exec c:/projects/fightclub/dev-scripts/god-mode.txt`                                              |
| W5  | They work with RenderScene, and with MultiView                                        | Each is a game of its own, and has its own workspace                                                                              |
| W6  | A tool starts the player                                                              | It says which workspace to use, with `--workspace`. One for all projects, one for each, or a new one each time: the tool decides  |
| W7  | Somebody plays around with a scene in the player                                      | What they have changed is there the next time, as in every other program                                                          |
| W8  | A variable is changed while the player runs, in its console or through remote control | It counts at once, without a new start, and is there the next time                                                                |
| W9  | Somebody starts a benchmark or a test, in a workspace that does not exist yet         | They say what matters on the command line: `--cvar gfx.vsync=false`. It counts from the first frame. All else has its usual value |
| W10 | An agent starts the game while a person uses it                                       | It gives the game a folder of its own, with `--workspace`. What the person has stays as it is                                     |
| W11 | An agent comes to a running game                                                      | The [file that says where the game listens](remote-control.md#who-may-come-in) names the folder                                   |
| W12 | The same game runs twice                                                              | The second one reads the settings, and does not save them                                                                         |
| W13 | They clean up                                                                         | They delete the folder. The next start makes a new one, with the usual settings                                                   |
| W14 | The folder cannot be written                                                          | The game runs. It says so once, and a command that should save something says so in its answer                                    |
| W15 | A studio gives its game to players                                                    | It says where the workspace goes. The players find `Fight Club Studio/Harbour`, and not the name of the engine                    |
| W16 | They want the log of a run in a file                                                  | They add `-L crane.log`, and it is in `logs`. Unasked, no log is written                                                          |

## Before

What was there already:

- **Most programs had a folder**, though nobody had given it a name. The
  variables were there, and the history of the console beside them. RenderScene
  and each demo had their own. The player had none, and forgot everything when
  it ended.
- **[Two of the same program](host.md#settings-that-stay) did not get in each
  other's way.** The first one holds a
  [lock](../../src/Oxygen/Host/Internal/PersistenceLock.h) on the folder while
  it runs.
- **One place knew all paths** of a program, the
  [path configuration](../../src/Oxygen/Config/PathFinderConfig.h).
- **A script has no way to a file.** Luau has none, and the script API adds
  none.

What was in the way:

| What                   | Where it was                                             |
| ---------------------- | -------------------------------------------------------- |
| Variables and history  | `bin/Oxygen/<program>/`, below the sources of the engine |
| Settings of the demos  | Beside their sources                                     |
| Pictures               | The temporary folder                                     |
| Files to try something | No place at all                                          |

`--cvars-archive` of RenderScene moved the variables, and left its other
settings where they were. So two runs that should not touch each other still
did.

## The idea

**One folder for each game, and one folder in it for each kind of file.**

```text
Oxygen/games/harbour/
├── settings/     variables, history of the console, settings of the program
├── logs/         what the game logs, when somebody asks for it
├── scripts/      what somebody runs to look into the game
└── captures/     pictures and GPU captures, by time
```

- **Nobody has to say where.** The command knows the kind, and the kind has its
  folder.
- **It moves in one piece.** Who names a different folder has a run that touches
  nothing of the others.
- **It is there for people.** The files are ordinary ones, with names that one
  can read, and one opens them with any program.

## Terms

- **Workspace**: the folder of a game for what it writes while it runs, and for
  what people need to look into it.
- **Game**: a program that runs the engine, such as RenderScene, MultiView, or
  what a studio gives to its players. The player is one too, whatever it plays.
- **Plain name**: a file name without a folder.

## Design

### Parts

| Part                                                         | Module | It decides                                          | It refuses to                  |
| ------------------------------------------------------------ | ------ | --------------------------------------------------- | ------------------------------ |
| [Paths of the program](../../src/Oxygen/Config/PathFinder.h) | Config | Where the workspace is, and the files of the engine | Know what is in the workspace  |
| [Workspace](../../src/Oxygen/Config/Workspace.h)             | Config | Every path in it, and the name of a new file        | Know what is in the files      |
| [Lock](../../src/Oxygen/Host/Internal/PersistenceLock.h)     | Host   | Which copy of a program saves its settings          | Keep anybody from reading them |
| A command with a file                                        | Any    | Which kind of file it has                           | Put a path together itself     |

What they promise:

- **Paths of the program.** There is one set of them. The program makes it when
  it starts, before anything else runs, and gives it to all that need a path. It
  must name the workspace.
- **Workspace.** Whoever needs a path in it asks it, for a name that somebody
  has typed, for a new file, or for a whole folder. A folder is made when
  something is written into it. No two who ask for a new file get the same one,
  not even two copies of a program. Nothing that a person has saved is ever
  deleted.
- **A command with a file.** Its answer has the full path of what it has
  written.

### Which game it is

Each program names its workspace. Usually that is its own name, such as
`render-scene`, and the folder is then `%LOCALAPPDATA%/Oxygen/games/<name>` on
Windows. A game that is given to players can say something else, such as
`Fight Club Studio/Harbour`, and its workspace is then there, in the same
profile.

`--workspace <folder>` names any other folder, for this run. It is the same for
all programs, and the only way to say it.

The player is a program like the others. Without the option, it uses
`Oxygen/games/player`. It does not guess a folder from the scene or the project:
who starts it knows what should be shared, and says so. The
[launch file](player.md#launch-file) says only what to play. It is read again
with each "play", while the workspace holds from the start of the program to its
end.

### What stays from one run to the next

The folder `settings` says how a program is set up. The program reads it when it
starts, and the console saves its variables there, as it always has. This is the
same for the player.

**Who runs, holds the lock.** A program locks its `settings` while it runs, and
saves them when it ends. Until then nobody else writes there. The system opens
the lock again when the program ends, even if it is killed.

A program that does not have the lock saves nothing, also not when somebody asks
for it: `ngin.cvars.save` and `ngin.console.history.save` refuse, and say why.
Loading works, since it changes no file.

The lock is for the files, and not for the values. A variable of a running
program is changed in its console, or with a command through
[remote control](remote-control.md). It counts at once, and the program saves
it.

So the launch file sets no variables. It says what to play, and in which window.

To begin fresh is to begin in an empty workspace. A benchmark or a test names a
new one, and says on the command line what must not have its usual value:

```text
Oxygen.Player --launch bench.json --workspace out/run-17
  --cvar ngin.target_fps=0 --cvar gfx.vsync=false
```

`--cvar` is for all programs and all variables. It counts from the first frame,
and for this run. Two variables are typed so often that they have a short form,
which is only another way to write the same:

| Short                       | The same as                |
| --------------------------- | -------------------------- |
| `-r 0`, `--fps 0`           | `--cvar ngin.target_fps=0` |
| `-s false`, `--vsync false` | `--cvar gfx.vsync=false`   |

They have no value of their own. If nobody types them, nothing is set.

### A plain name

A parameter that is a file says which kind it is. Then a plain name means the
folder of this kind, and a full path means just that file, wherever it is. A
path that is neither, such as `../try.txt`, is refused, since nobody can see
where it begins. The answer names the folder that was meant.

Who saves with a name that is there already writes over it. This is what they
have asked for. Without a name, each file gets a new one, with the time in it. A
picture has its view and its frame there too.

### The log in a file

The log of a game is in the terminal. With `-L` or `--log-file` it is also in a
file, which has the same lines, from the command line to the exit code. A name
follows [the same rules](#a-plain-name) as all others: `-L crane.log` is a file
in `logs`. The file is written line by line, so after a crash it has what was
logged until then.

The option is the only way to ask for it. It belongs to the process, as the
verbosity of the log does, and not to the engine.

### Walk through: an agent beside a person

```mermaid
sequenceDiagram
  participant person as Person
  participant own as harbour
  participant agent as Agent
  participant other as its own folder
  person->>own: 1. exposure, saved
  agent->>other: 2. start, --workspace
  agent->>other: 3. exec probe.txt
  agent->>other: 4. snapshot
  Note over other: 5. thrown away
  person->>own: 6. start again
```

1. A person has the harbour open, with the exposure that they like.
2. An agent starts the same game, and names a folder of its own. It has the
   usual settings, whatever the person has changed.
3. It has put a file into `scripts` there, and runs it.
4. The picture is in `captures` there.
5. The agent is done, and deletes its folder.
6. The person starts again. Exposure, scripts and captures are as they were.

**When it fails.** The agent forgets `--workspace`. The person's copy owns the
settings, so nothing of them is lost. The file and the picture of the agent lie
between those of the person, who can delete them.

## Decisions

| #     | Decision                                                                                                                               | Why                                                                                                                     | Rejected                                                                                                                                                                                                                                 |
| ----- | -------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| W-D1  | One folder for all that belongs to a game                                                                                              | One place to look, to move and to delete                                                                                | A place for each kind, as before. Or a folder only for what somebody tries: the logs would need a second one beside it                                                                                                                   |
| W-D2  | It belongs to the game, and who starts the player says which one to use                                                                | The player plays all games, and cannot know what belongs together                                                       | The player works it out, from a name or from the scene: a rule that is wrong for somebody, and that they cannot change. Or a field in the launch file: a second way to say the same, in a file that is read again while the program runs |
| W-D3  | In the profile of the user                                                                                                             | It can always be written, also when the game is installed for all. It is not among the sources                          | Below the sources, as before. Or beside the program, where an installed one may not write                                                                                                                                                |
| W-D4  | The scripts of a game cannot write there                                                                                               | They come from people whom the player does not know                                                                     | Give them a folder in which they may do what they like. Then the engine has to guard paths, sizes and names, and a mistake there opens the disk                                                                                          |
| W-D5  | The engine does not delete what a person has saved. [Recordings](../../src/Oxygen/Replay/README.md) are its own: it deletes the oldest | What somebody has tried today, they may need tomorrow                                                                   | Clear up what is old. The one picture that was needed would be gone                                                                                                                                                                      |
| W-D6  | The name is "workspace"                                                                                                                | A game has one, and not many areas. The word says what it is for                                                        | "Work area", because "workspace" was the name of the folder of the engine in the paths. That one is now called the engine root                                                                                                           |
| W-D7  | A fresh start is an empty workspace                                                                                                    | One rule for all programs. What a person has set stays until they change it                                             | The player begins fresh each time, as before. Then it is no good for playing around, and nobody can set it up for a tool                                                                                                                 |
| W-D8  | Variables are kept only in the folder `settings`                                                                                       | One place, so nobody has to know which one wins                                                                         | Frame rate and vsync in the launch file too, as before. Then rules are needed for what counts, and for what is saved                                                                                                                     |
| W-D9  | At the start, a variable is set with `--cvar`. `--fps` and `--vsync` are short forms of it                                             | One way, for each variable and each program. A script that runs a benchmark twenty times changes a word, and not a file | A field in the launch file: only the player has one, and it says what to play. Or options with a value and a default of their own, as `--fps` and `--vsync` had before: then two things say what the frame rate is                       |
| W-D10 | The name of the engine is in the usual path                                                                                            | Who works with the engine finds all games in one place. A game for players says something else                          | Ask each program for a path. Every example would have to make one up                                                                                                                                                                     |
| W-D11 | The log is written to a file only when somebody asks                                                                                   | Most runs are never looked at again, and each line would wait for the disk                                              | Always, with the last ten runs kept. Files that nobody has asked for, and rules for when they go. Or a console variable: it would be saved, and stay on for good                                                                         |
| W-D12 | The workspace gives all paths in it, and the program makes its paths once                                                              | One rule without exceptions. Nobody has to know how a folder or a file in it is called                                  | Each part puts its paths together. The same name for a new file was then written in three places, and two pictures of one moment could get the same one                                                                                  |

## Limits

- **Two games with the same name share a workspace.** Whoever does not want that
  gives one of them another name.
- **What a person saves has no limit.** It grows until they delete something.
- **The second copy of a game does not save settings**, also when the first one
  ends before it.

## Proof

| Shows    | Given, when, then                                                                                                                            | How                                              |
| -------- | -------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------ |
| W1, W5   | Two names give two folders. Asking for a path makes none. Two who ask for a new file in the same second get two                              | Unit test, Config                                |
| W2, W4   | `exec` with a plain name runs the file in `scripts`, and with a full path that file. `../try.txt` is refused, and the answer names `scripts` | Unit test, Config, Control                       |
| W3       | `host.snapshot` with a name, with a full path, without either, and with `../`. The answer comes with the file, and has the full path         | Unit test, Host                                  |
| W6       | The command line with `--workspace`, and without. It changes the workspace, and no other path                                                | Unit test, Host                                  |
| W7, W8   | A variable is typed, another one is set through remote control. Both are there in the next session                                           | Unit test, Console                               |
| W7, W12  | A program is run twice, and has the value again. While it runs, the settings are locked. Another copy has the value too, and saves none      | Test of whole programs, Host                     |
| W9       | A variable that is set at the start counts for this run, also if its module comes later. The next run has the saved one                      | Unit test, Console; test of whole programs, Host |
| W9       | `-r 0 -s false` and the two `--cvar` give the same. Without any of them nothing is set. The launch file refuses variables                    | Unit test, Host, Player                          |
| W12      | A program that may not save is told to, by both commands. They refuse and say why, and the files are as before                               | Test of the engine loop, Engine                  |
| W10      | A run in another workspace starts with the usual values, and the usual workspace is as before                                                | Test of whole programs, Host                     |
| W11      | The file that says where a game listens has the path                                                                                         | Unit test, Control                               |
| W13, W14 | The workspace is deleted, and the next run has the usual values. It cannot be written: the program runs, and a save fails with an error      | Unit test, Console; test of whole programs, Host |
| W15      | A program names its workspace, and the engine that it starts has this one                                                                    | Test of whole programs, Host                     |
| W16      | Nobody asks, and there is no file. The log with a name, with a full path, twice without either, and with `../`. The folder cannot be written | Unit test, Host                                  |

## Impact

- **[Host](host.md)**: the settings that stay are in the workspace.
  `--workspace` and `--cvar` are for all programs. `--fps` and `--vsync` become
  short forms of it, and lose their own values. `host.snapshot` writes into
  `captures`. So does a GPU capture, unless `--capture-output` says something
  else. Each program names its workspace.
- **[Player](player.md)**: it keeps its variables and its history. `vsync` and
  `frame_cap` leave the launch file, which gets a new version, and the player no
  longer sets them by itself when it starts.
- **[Remote control](remote-control.md)**: the file that says where a game
  listens has the workspace.
- **Paths of the program**: they get the workspace. The path of the variables
  follows from it. A host that sets this path itself, as it can today, keeps it.
  The engine gets its paths when it is made, and no longer with its settings.
- **RenderScene**: `--cvars-archive` goes. `--workspace` does the same, for all
  settings.
- **The demos** keep their settings in the workspace, and no longer among their
  sources. What was there is moved once, by hand.

## Reference

| Folder            | Who writes  | Commands                  |
| ----------------- | ----------- | ------------------------- |
| `settings`        | The program | `ngin.cvars.save`, `load` |
| `logs`            | The game    | `--log-file`              |
| `scripts`         | People      | `exec`                    |
| `captures`        | Commands    | `host.snapshot`           |
| `recordings`      | The engine  | `replay.list`, `clean`    |
| `kept-recordings` | People      | `replay.keep`             |
