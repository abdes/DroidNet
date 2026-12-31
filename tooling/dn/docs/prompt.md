# The prompt of dn

- **Purpose:** What you type and what you see when you build, test and start the
  .NET projects of this repository.
- **Status:** Built.
- **Reviewed:** Not yet

[Why](#1-why) · [What happens](#2-what-happens) ·
[Every command](#every-command) · [Decisions](#3-decisions)

`dn` is a program with its own prompt. You open it once and type short commands:
`build docking`, `test shell`, `run editor`. It completes names as you type, and
no shell reads the line before it does. An agent has a smaller one-line form.
MSBuild still does all the compiling. The engine is outside: `dn` never builds,
configures or starts it.

## 1. Why

You changed Docking and want to try it in the editor. Today you look up project
paths, build one project at a time or everything, and look for the program to
start. PowerShell reads each line first, and can change it.

In scope: build, test and start every .NET project, Interop included, and open
one in Visual Studio to debug it. Out of scope: the engine, which has its own
tools, and MSIX packages, which stay with `traverse New-Package`.

## 2. What happens

The names are real. The times, counts and errors are invented.

### Opening it

`dn` has its own profile in Windows Terminal, so no PowerShell is running.

```text
>
Release · Visual Studio Community 18.13 · editor: Zed · feature/dock ↑2 ~3 ?1
```

The prompt starts at the bottom of the window, and results scroll up above it.
The line under it always says what the next build uses, which editor `open`
uses, and where Git stands: the branch, then only what is not zero. `↑` and `↓`
are commits ahead and behind, `+` added, `~` changed, `-` deleted, `?` untracked
files, and `!` conflicts. Git is read again before each prompt.

### Your terminal stays a terminal

`dn` never takes over the screen. It writes ordinary lines, as a shell does, and
redraws only the few at the bottom while you type: the list, your line and the
line under it. So the terminal does its own work:

- You scroll back as far as your terminal keeps lines, also during a build and
  after `dn` closes.
- You select, copy and search text the way you always do.
- What MSBuild prints scrolls by as MSBuild prints it.
- When a command starts, the list goes away. Your line and its results stay in
  the history, with nothing of the list between them.

### Typing

The list appears above the prompt while you type. The best match is at the
bottom, right above your line, with the letters that matched in colour:

```text
  editor.schemas                projects/Oxygen.Editor.Schemas
  editor.shell.unit.ui.tests    projects/Oxygen.Editor.Shell/tests/Unit.UI
  editor.shell.unit.tests       projects/Oxygen.Editor.Shell/tests/Unit
  editor.shell.testing          projects/Oxygen.Editor.Shell/testing
▸ editor.shell                  projects/Oxygen.Editor.Shell
> build esh
Release · Visual Studio Community 18.13 · editor: Zed
```

You choose with the keyboard:

| You do                  | What happens                                            |
| ----------------------- | ------------------------------------------------------- |
| Up, Down, PgUp, PgDn    | Moves the mark in the list                              |
| Tab, Space              | Takes the marked line, and you go on typing             |
| Enter                   | Takes it and runs the command                           |
| Esc                     | Closes the list                                         |
| Up, with no list        | Brings back earlier lines, also those of other sessions |
| Ctrl+R                  | Searches earlier lines, in the same list                |
| Home, End, Ctrl+Left, … | Moves in your line, as in any editor                    |
| Ctrl+C                  | Clears your line, or stops what runs                    |

Every question works the same way: arrows and Enter, or its letter. `dn` never
listens to the mouse: the wheel and the selection are always the terminal's.

The list always starts at the left edge, wherever the word is in your line. The
word it completes is underlined, so the tenth name of a long line works like the
first:

```text
  editor.sceneinspector.unit.ui.tests    projects/Oxygen.Editor.SceneInspector/tests/Unit.UI
  editor.sceneinspector.unit.tests       projects/Oxygen.Editor.SceneInspector/tests/Unit
▸ editor.sceneinspector                  projects/Oxygen.Editor.SceneInspector
> build docking aura.docking editor.shell editor.output editor.problems editor.console sins
                                                                                       ‾‾‾‾
Release · Visual Studio Community 18.13 · editor: Zed
```

A line longer than the window continues on the next row, and the list stays
above its first row. In a narrow window the paths are cut, then left out. The
names never are.

The list covers nothing: earlier results move up to make room, and stay in the
window's history. It shows sixteen lines at most, fewer in a small window, and
keeps its height while you type, so your line never jumps.

After a name, the list offers `release`, `debug` and the options of the command.

Spaces separate words, and double quotes keep words together. Every other
character means itself: `;`, `,`, `$`, `\` and `&` reach MSBuild or your program
as you typed them.

### Names

A name is a project's file name, in any case, without `Oxygen.` or `.App`.

You type any letters of it, in their order, and the list ranks what fits the way
`fzf` does. A letter counts more at the start of a word, after a dot or at a
capital, and when it follows the letter before it. Gaps count against a name,
and of two equal ones the shorter wins. An exact name is always the best match.

| You type | Best match               |
| -------- | ------------------------ |
| `dock`   | `docking`                |
| `dockt`  | `docking.tests`          |
| `esh`    | `editor.shell`           |
| `sins`   | `editor.sceneinspector`  |
| `cpip`   | `editor.contentpipeline` |

The same matching serves commands, options, test names after `--only`, and
Ctrl+R. Your line always shows the full name that was taken, so you see what
runs. When nothing fits, the word turns red and Enter does nothing. Benchmarks
appear only once you have typed `bench`.

Some words name a group:

| Word         | Means                                                              |
| ------------ | ------------------------------------------------------------------ |
| `all`        | Every project under `projects/`, without the benchmarks            |
| `apps`       | Every program you can start                                        |
| `tests`      | Every test project, without the benchmarks                         |
| `benchmarks` | Every benchmark project                                            |
| `affected`   | The projects you edited: those with changes that are not committed |

### Build

It builds the projects you name and what they use, in one MSBuild run, whichever
solution they belong to. It does not build their tests unless you ask.

```text
> build docking shell
Release · Community 18.13 · docking, editor.shell
  Determining projects to restore...
  All projects are up-to-date for restore.
  Docking -> H:\projects\DroidNet\artifacts\bin\Docking\Release_net11.0-…\DroidNet.Docking.dll
  Aura.Docking -> H:\projects\DroidNet\artifacts\bin\Aura.Docking\Release_net11.0-…
  …
Build succeeded.
    0 Warning(s)
    0 Error(s)
BUILT in 11 s
```

**MSBuild's output is MSBuild's own.** It writes straight to your terminal:
every line, in its order, its words and its colours. `dn` does not read,
shorten, count or rewrite any of it. It adds one line before and one after.
MSBuild also has a display that replaces lines as it goes; `dn` turns it off, so
everything scrolls.

```text
> build docking --tests           with the tests of docking
> build editor debug              this build only; the prompt stays on Release
> build all --clean               everything, from nothing
> build                           the same as your last build
```

#### While you work

You start with the smallest build that can fail, and widen it as each step
passes:

| Step | You type                | What it tells you                    |
| ---- | ----------------------- | ------------------------------------ |
| 1    | `build affected`        | Does what I edited compile?          |
| 2    | `test affected --build` | Does it still do what its tests say? |
| 3    | `run editor --build`    | Does it work in the editor?          |
| 4    | `build all`, `test all` | Did I break anything else?           |

`affected` means the projects that contain your edits, and nothing more.
Projects that use them wait for steps 3 and 4. `dn` asks Git which files have
changes that are not committed, and takes the project each file is in. It does
not work out what is out of date: MSBuild does that, as in every build.

```text
> build affected
Edited: docking, editor.shell
Their tests: docking.tests, docking.ui.tests, editor.shell.unit.tests,
             editor.shell.unit.ui.tests
Release · Community 18.13
… MSBuild's output …
BUILT in 6 s

Next: test affected --build
```

The last line is the next step. Press the up arrow and Enter to run it: it
builds those tests, then runs them. The tests of a project are those in its own
folder. Benchmarks are never among them.

A file that is in no project, such as `Common.props`, is named, because only
`build all` covers it. When no project has edits, it says so and builds nothing.

#### When a build goes wrong

**When it fails**, everything MSBuild said is there, and MSBuild repeats its
errors at the end:

```text
Build FAILED.

"H:\projects\DroidNet\projects\Docking\src\Docking.csproj" (default target) (2) ->
(CoreCompile target) ->
  H:\projects\DroidNet\projects\Docking\src\Docker.cs(118,17): error CS0103: The name 'activeDok' does not exist in the current context

    0 Warning(s)
    1 Error(s)
BUILD FAILED in 4 s
```

`show errors` prints the errors and warnings again, word for word, when they
have scrolled far away.

**Ctrl+C** goes to the program that runs, never to `dn`. MSBuild stops the build
in its own way and says so, a test program ends, and the prompt comes back:

```text
STOPPED after 6 s
```

It works the same for everything that runs in the terminal: builds, tests,
console programs and `!` commands. Ctrl+Break reaches the program too, but each
program decides what it does with it: PowerShell does not stop. When a build or
a test does not stop, a second Ctrl+C ends it at once, with every program it
started. Programs with windows, such as the editor, are not touched.

**When the program you build is running**, Windows does not let its files be
replaced, so it says so before it starts:

```text
> build editor
Oxygen.Editor is running from this Release build.
Close it, then press Enter. Esc cancels.
```

### Ahead-of-time, analysis and other builds

```text
> build editor --aot
The last Release build was without AOT. All the C# will be compiled again.
Release · AOT · Community 18.13
… MSBuild's output …
BUILT in 1 min 52 s
```

| Option                  | What it does                                                   |
| ----------------------- | -------------------------------------------------------------- |
| `--aot`                 | Prepares the code for ahead-of-time compilation                |
| `--analyze`             | Runs the C# analyzers                                          |
| `--tests`               | Builds the tests of the named projects too, without benchmarks |
| `--clean`               | First deletes the output of the named projects                 |
| `--property Name=Value` | Gives MSBuild one more property; you can repeat it             |
| `--vs community`        | Uses this Visual Studio, for this build                        |
| `--dry-run`             | Prints the exact MSBuild command and builds nothing            |

An option holds for one build. A build that you need often gets its own option,
like `--aot`, so nobody has to remember its properties.

### Verbosity and logs

| You type               | What it does                                                                     |
| ---------------------- | -------------------------------------------------------------------------------- |
| `--verbosity detailed` | What scrolls: `quiet`, `minimal`, `normal`, `detailed`, `diagnostic`             |
| `--log`                | Also writes a detailed log, with the time of each line and a performance summary |
| `--binlog`             | Also writes a binary log, for the MSBuild Structured Log Viewer                  |
| `-- <arguments>`       | Gives the rest to MSBuild as it is, such as `-- /t:Rebuild /graph`               |

Without an option, `minimal` scrolls: a line for each project, and every warning
and error. `use` keeps another verbosity, and the line under the prompt says so:

```text
> use normal
Release · Visual Studio Community 18.13 · editor: Zed · output: normal
```

A log is written only when you ask for it, for one build:

```text
> build editor --log
… MSBuild's output …
BUILT in 8 s
Log: artifacts\logs\2026-12-31_14-02-10_editor.log
```

Each has its own file, so you can compare two builds. `show log` opens the last
one. What scrolls and what goes to the log are separate: with `--log`, the
screen stays short and the file is complete.

### The toolchain

`dn` takes the first of these that exists:

1. what you typed: `--vs`, or your last `use`;
2. what made the last build of `dn`;
3. what the shell was opened for, when nothing was built yet;
4. what it finds on the machine, for you to choose.

```text
> build docking
Nothing was built yet, and no Visual Studio is set in this shell.
  1  Community 18.13    C:\Program Files\Microsoft Visual Studio\18\Community
  2  Insiders 18.14     C:\Program Files\Microsoft Visual Studio\18\Insiders
Which one? 1
```

If the one that made the last build was removed, it says so and shows this list.
It never picks another one silently. No project decides, Interop included. The
.NET SDK is the one `global.json` asks for.

```text
> use insiders
Release · Visual Studio Insiders 18.14 · editor: Zed
The last build used Community 18.13. The C++ of interop will be compiled again.

> use debug
Debug · Visual Studio Insiders 18.14 · editor: Zed
```

After `use`, the list has the most used first: configuration, Visual Studio,
editor, then verbosity.

`dn` remembers every `use`, for the next time too: configuration, Visual Studio,
verbosity and editor. They are yours, not the repository's: they are in
`%LOCALAPPDATA%\DroidNet\dn`, with the lines you typed. A word or an option on
one line, such as `debug` or `--vs insiders`, holds for that line only.

Builds that Visual Studio makes are not counted, because it is there for its
debugger, with its own building turned off.

### Test

It runs the build you made last of these tests, and says which. It does not
build unless you add `--build`. UI tests are left out unless you add
`--with-ui`, because they open windows and take your keyboard. A UI test that
you name runs.

```text
> test shell
Release, built today 14:02 · editor.shell.unit.tests
… the test program's output …
PASSED   editor.shell.unit.tests  177
LEFT OUT editor.shell.unit.ui.tests  a UI test: --with-ui

ALL 177 TESTS PASSED
```

**The output is the test program's own**, as with MSBuild: every line, also when
a test fails, and also of a program with windows. The programs run one after the
other, so their lines never mix.

**The answer comes last, in color**: what each program did, which tests failed,
and one line for all. Nothing is printed after it but the next step:

```text
PASSED   editor.shell.unit.tests       177
FAILED   editor.composition.ui.tests   1 of 91
          DelegateRegistrations_OfEveryScope_AreTheReviewedOnes

1 OF 268 TESTS FAILED

Next: test failed --build
```

```text
> test failed                       only the tests that failed last time
> test docking debug                the Debug build
> test docking --build              builds the tests it runs, then runs them
> test shell --only TopologyTests   the tests whose name contains this
> test all --with-ui                every test, UI tests included
```

| Option           | What it does                                              |
| ---------------- | --------------------------------------------------------- |
| `--build`        | Builds the tests it runs, and what they use, first        |
| `--only <text>`  | Runs the tests whose name contains the text               |
| `--with-ui`      | Runs the UI tests too                                     |
| `--timeout <s>`  | Stops a program that takes longer; 300 seconds without it |
| `-- <arguments>` | Gives the rest to the test program as it is               |

It never checks whether the code changed since: that is MSBuild's work, and
`--build` lets MSBuild do it. The time of the build is always shown.

**When there is nothing to run**, it asks:

```text
> test docking debug
docking.tests was never built in Debug. Build it now? [y/n]
```

**Benchmarks** are built and run only when you ask for them, with the word
`benchmarks` or the name of one. No other word, option or suggestion includes
them.

```text
> build benchmarks
> test editor.assets.benchmarks
```

A run that finds no test is a failure, and says so.

### Run

It starts what you built last, Release or Debug, and says which. The prompt
comes back at once.

```text
> run editor
Started Oxygen.Editor · Release, built today 14:02
```

```text
> run editor debug                  the Debug build
> run editor --build                builds it first
> run docking.demo                  any program in the repository
> run editor -- --mode prod         your own arguments
```

The usual arguments of each program come from its `launchSettings.json`, the
file Visual Studio uses: `--mode dev` for the editor. Arguments after `--`
replace them. A console program uses this window until it ends. When it was
never built, the question is the same as for `test`.

If a program ended badly, the next prompt says so first:

```text
Oxygen.Editor ended after 3 s with code 0xC0000409.
```

### Open in your editor

`use vs`, `use vscode` or `use zed` says which editor `open` uses. An editor
that is not installed is refused:

```text
> use zed
zed is not installed, or not on the PATH.
```

| You type       | Visual Studio                          | VS Code and Zed               |
| -------------- | -------------------------------------- | ----------------------------- |
| `open docking` | The solution of `projects/Docking`     | The folder `projects/Docking` |
| `open .`       | The solution of the project you are in | The current folder            |

For Visual Studio, SlnGen makes the solution, and the Visual Studio shown under
the prompt opens it. In the repository's own folder, `open .` opens
`Projects.sln`, with every project. Until you choose, `open` uses Visual Studio.

### A command of your shell

A line that starts with `!` goes to PowerShell, character for character:

```text
> !git status --short
 M projects/Docking/src/Docker.cs
> !rg -n activeDock projects/Docking
```

Its output scrolls with everything else, programs such as `vim` or `git log`
have the whole terminal, and Ctrl+C stops the command, not `dn`. No list opens
on such a line, and the up arrow and Ctrl+R find it again.

`!` alone opens your shell, with your profile. `exit` brings you back to `dn`,
where you left it.

A single command starts without your profile, so that it is quick, and your
aliases are not there. It runs in the [current folder](#the-current-folder); a
`!cd` changes nothing after it, because that PowerShell ends. Use `cd`.

### The current folder

`cd` goes to a folder and stays there, until the next `cd` or until you close
`dn`. The prompt shows where you are, except in the repository's own folder:

```text
> cd edasset
projects/Oxygen.Editor.Assets> !git log --oneline -3 .
projects/Oxygen.Editor.Assets> build docking
projects/Oxygen.Editor.Assets> cd dock
projects/Docking> cd
>
```

A few letters find any folder of the repository, wherever you are, with the list
above your line. The matching is the one for names, and each level down counts a
little against a folder: `edasset` is `projects/Oxygen.Editor.Assets`, not a
folder deep inside another project. `cd` alone goes back to the repository.

Paths work too, with `/` or `\`: `..`, a folder here, or one outside of the
repository. After Tab, the folders inside the one you took appear.

`!` commands and your shell start in this folder. Commands of `dn` do the same
thing from every folder: a project's name means the same project everywhere.

### As one line, for an agent

The prompt is for a person. An agent types one line, after the maintainer has
said that it may build or test. It can do less there, so that a small change
never costs a large build:

```text
dn build affected
dn test affected --build --only DockerTests
dn show errors
```

- **Only `build`, `test` and `show`.** An agent starts no program and opens
  nothing.
- **Never everything.** `all`, `apps`, `tests`, `benchmarks`, `--clean` and
  `--with-ui` work only in the prompt. The line stops and says so.
- **Never the same test run twice.** `dn` remembers what each test program last
  ran and how it ended. When that passed, and the program was not built
  differently since, it does not run again:

  ```text
  docking.tests passed today 14:05, and was not built since. Nothing to run.
  ```

- **The same configuration and Visual Studio as in the prompt.** It cannot
  change them, so it never makes the maintainer's next build start over.
- **No build only to read errors.** `show errors` prints the errors and warnings
  of the last build again, so nobody builds twice to read them.

It never asks, and never takes a best guess: nobody sees the list. A name must
be complete, or be the end of one name only: `shell` is `editor.shell`.
Otherwise it stops and prints the best matches:

```text
"assets" matches 2 projects: editor.assets, managed.assets. Use one of these names.
```

The result is 0 when everything worked, 1 when a build or a test failed, and 2
when it did not start.

### Every command

| Command                 | What it does                                                                            |
| ----------------------- | --------------------------------------------------------------------------------------- |
| `build [names]`         | Builds them and what they use                                                           |
| `test [names]`          | Runs their tests, from the last build                                                   |
| `run <name>`            | Starts a program, from the last build                                                   |
| `open <name>`, `open .` | Opens a project, or the current folder, in your editor                                  |
| `pack <names>`          | Makes the NuGet packages of libraries, in Release                                       |
| `use <what>`            | A configuration, a Visual Studio, a verbosity or an editor, until you use another       |
| `show builds [names]`   | When each project was last built, in Release and in Debug                               |
| `show errors`           | The errors and warnings of the last build, again                                        |
| `show log`              | Opens the log of the last build that wrote one                                          |
| `cd [folder]`           | Goes to a folder; alone, back to the repository                                         |
| `cat <files>`           | Prints them, found by a few letters of their names                                      |
| `cls`                   | Clears the terminal, what you could scroll back to included. Your earlier commands stay |
| `!<command>`            | Runs it in PowerShell                                                                   |
| `!`                     | Opens your shell; `exit` comes back to `dn`                                             |
| `help [command]`        | The commands, or one of them with examples                                              |
| `exit`                  | Closes `dn`; Ctrl+D does too. Programs you started keep running                         |

```text
> show builds apps
Last built                      Release         Debug
  aura.multiwindow              today 14:02     -
  aura.singlewindow             today 14:02     -
  config.example                yesterday       -
  controls.demo                 today 14:02     -
  coordinates.pointerdemo       today 14:02     -
  docking.demo                  today 14:02     -
  editor                        today 14:02     3 Dec
  hosting.demo                  today 14:02     -
  resources.generator.sample    yesterday       -
  routing.debugger              today 14:02     -
  routing.demo                  today 14:02     -
```

A command it does not know gets the nearest ones:

```text
> biuld docking
No command "biuld". Did you mean build?
```

## 3. Decisions

| #   | Decision                                                                        | Reason                                                                                              | Rejected                                                                                                                                              |
| --- | ------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | `build docking` builds the library, not its tests                               | You asked to build only what is needed                                                              | Always with tests: slower each time                                                                                                                   |
| D2  | `test` and `run` use the last build, and show its time; `--build` builds first  | They start at once, and only MSBuild decides what is out of date                                    | Warning about changed code: `dn` would compare file times beside MSBuild. Always building first: slower                                               |
| D3  | Every `use` is remembered, in the person's own folder                           | You choose once; the repository stays the same for everyone                                         | Until `dn` closes: choosing again each day. A file in the repository: one person's taste for all                                                      |
| D4  | Benchmarks are built and run only when you name them                            | They need a quiet machine, and nobody needs them in an ordinary build                               | Part of `all` and `tests`                                                                                                                             |
| D5  | `--clean` belongs to `build`; there is no `clean`                               | You clean in order to build again                                                                   | A separate command                                                                                                                                    |
| D6  | With and without AOT share the output folder                                    | It is so today; two folders would double the disk space and split the "last build"                  | An output folder for each, which would avoid compiling again when you switch                                                                          |
| D7  | `affected` is only the projects with edits, found with Git                      | The first check must be quick; `build editor` and `build all` cover the rest                        | Adding every project that uses them: a change in Docking would mean 20 projects and 24 test programs. Comparing file times: MSBuild does that already |
| D8  | The ranking follows `fzf`, written inside `dn` and checked against `fzf` itself | You know how it behaves; the names are few, so it is instant                                        | The matcher of `prompt_toolkit`: it ranks by position only. Starting `fzf` at each key: one more program to install                                   |
| D9  | Only the prompt takes the best match; one line needs a clear name               | You see the choice in the prompt, an agent does not                                                 | The best match everywhere: an agent could build another project without anyone noticing                                                               |
| D10 | The list is above the prompt, best match at the bottom                          | The prompt is at the bottom of the window, so there is no room below it; your eyes stay on one spot | Below: the prompt would jump up each time the list opens                                                                                              |
| D11 | The list is at the left edge                                                    | It has the full width, and does not move from word to word                                          | Under the word: near the right edge there is no room for the names                                                                                    |
| D12 | No full-screen interface                                                        | You keep the terminal's endless history, search and selection                                       | A full-screen program: it replaces the history with its own scrolling                                                                                 |
| D13 | `dn` never listens to the mouse                                                 | The keyboard is enough, and a terminal gives its mouse to one program at a time                     | Clicks in the list: the wheel and the selection would stop while it is open                                                                           |
| D14 | MSBuild writes straight to the terminal                                         | When something goes wrong, you see all of it, at once                                               | A progress line and a rewritten list of errors: they hide what `dn` did not expect                                                                    |
| D15 | One `!` command starts without the profile, `!` alone with it                   | A profile takes time at each command; an open shell pays it once                                    | The profile each time: `!git status` would wait for it. One hidden shell for all: `dn` would have to pass on its keys and its colours                 |
| D16 | The current folder changes nothing for `build`, `test` and `run`                | The same line does the same thing, also from the up arrow                                           | Building what the folder contains: a line of the history would mean something else in another folder                                                  |
| D17 | For folders, each level down lowers the score                                   | You mostly go to a project, not deep inside one                                                     | fzf's scores alone: whole words deep in a path win over the project you mean                                                                          |
| D18 | Test programs write straight to the terminal, one after the other               | You see all of it when something goes wrong                                                         | A table of results and several at once: their lines would have to be held back                                                                        |
| D19 | UI tests run only with `--with-ui` or by name                                   | They take the keyboard                                                                              | Always, or left out by an option: easy to forget                                                                                                      |
| D20 | An agent's line has no word for everything, and repeats no test that passed     | One changed line must not cost a build and all tests, several times                                 | A rule for agents alone: it was written, and not kept                                                                                                 |
