# Script diagnostics

- **Purpose:** How a problem of a script is told to the person who can correct
  it.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** 2026-12-29

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

A script can be wrong in many ways: a missing `end`, a parameter that is
computed, a node that nobody has chosen. Each is found by another part of the
engine. All of them are told in the same way: a code, one sentence, the place in
the text, and what can be done. A log shows it as text, a tool in its own way,
and both say the same.

## Why

`attempt to index nil with 'set_position'`. This is all that Lua says when the
crane fails. It is true, and helps nobody. Which crane? What is `nil`? The
engine knows that the script has a parameter `target`, and that this crane in
this scene has none chosen. This one sentence would have saved an hour.

And each part has its own way to complain. The parser counts lines from zero.
The type checker writes three lines. A scene has a message without a line. If a
tool had to understand all of these, it would read texts and guess, until
somebody improves a text.

## What happens

| #   | Situation                                          | What the person sees                                                            |
| --- | -------------------------------------------------- | ------------------------------------------------------------------------------- |
| G1  | A script cannot be read or compiled                | The line, with the place marked under it                                        |
| G2  | A parameter is declared wrongly                    | The same, and how to write it                                                   |
| G3  | A crane fails while it runs                        | The line, and which node, which slot and which hook. Also who called it         |
| G4  | It failed because a node or an asset is not chosen | The message says so, and names the parameter                                    |
| G5  | A listener of the crane fails                      | As G3                                                                           |
| G6  | The crane fails in each frame                      | One message, since the crane [stops](script-instances.md#when-a-script-fails)   |
| G7  | A script or a value of a scene cannot be used      | Which node, which slot, and why                                                 |
| G8  | The text of the script is not on this machine      | The same message without the line of text                                       |
| G9  | A tool shows the game that runs in another program | The same problem, in the words and colours of the tool. It can jump to the line |

This is what a log shows for G2 and G4:

```text
error[S0302]: parameter default must be a literal value
 --> /Content/Scripts/Orbit.lua:4:44
  |
4 |     speed = oxygen.param.float { default = base * 2 },
  |                                            ^^^^^^^^ computed here
  |
  = note: declarations are read without running the script
  = help: write the value, for example `default = 3.2`
```

```text
error[S0701]: attempt to index nil with 'set_position'
  --> /Content/Scripts/Follow.lua:18:5
   |
18 |     self.params.target:set_position(p)
   |     ^^^^^^^^^^^^^^^^^^ this is nil
   |
   = note: in on_gameplay, node "Camera Rig", slot 1
   = note: parameter `target` is not set on this slot
   = help: set `target` on this slot
```

In the second one, Lua knew that something is `nil`. The rest comes from the
engine, which knows what `self.params.target` is.

## The idea

**Whoever finds a problem says what it is, and never how it looks.**

- There is one form for all problems. Each finder only fills it in.
- How it looks is decided where it is shown.

```mermaid
flowchart LR
  parse(["Parser,<br/>compiler"]) --> form["Diagnostic"]
  analyse(["Analyser"]) --> form
  attach(["Attachment"]) --> form
  run(["Running<br/>instance"]) --> form
  form --> text["Text: log"]
  form --> json["JSON: tools"]
```

## Terms

- **Diagnostic**: one problem, in the form that all share.
- **Span**: a place in a text, from here to there.
- **Label**: a span with a few words under it. The one where the problem is, is
  the **primary** label.
- **Note**: something more to know. **Help**: something to do.
- **Family**: the kind of finder. It is the first digit of the code after the
  zero.

## Design

### Parts

| Part                                                                    | It decides                                      | It refuses to             |
| ----------------------------------------------------------------------- | ----------------------------------------------- | ------------------------- |
| Finders                                                                 | That there is a problem, its code and its place | Write a text for a screen |
| [Diagnostic](../../src/Oxygen/Scripting/Analysis/ScriptDiagnostic.h)    | What can be said about a problem                | Know who found it         |
| [Catalogue](../../src/Oxygen/Scripting/Analysis/DiagnosticCatalog.h)    | Which codes there are, and what they mean       | Give a code twice         |
| [Text](../../src/Oxygen/Scripting/Analysis/DiagnosticRenderer.h)        | How it looks in a log                           | Read a file by itself     |
| [JSON](../../src/Oxygen/Scripting/Analysis/DiagnosticJson.h)            | How it goes to another program                  | Leave something out       |
| [Scripting module](../../src/Oxygen/Scripting/Module/ScriptingModule.h) | Who is told while the game runs                 | Tell the same fault twice |

### What a diagnostic says

| Part     | What it is                                                        |
| -------- | ----------------------------------------------------------------- |
| Severity | Error, warning or note                                            |
| Code     | Such as `S0302`. It stays the same when the sentence is improved  |
| Message  | One line, that can stand alone                                    |
| Labels   | Places in texts. If there are any, one is primary                 |
| Notes    | What else is known                                                |
| Help     | What to do. It can carry the exact text to put in place of a span |
| Slot     | Node, slot and hook, if it happened in a scene                    |

A place names its script by the [mount path](../content/source-mounts.md), such
as `/Content/Scripts/Orbit.lua`, whoever has found the problem. So it is the
same script for everybody, on every machine. Lines and columns count from 1.

### The codes

| Codes | Family               | Who finds it                                                                                                                                                       |
| ----- | -------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| S01xx | Syntax               | The Luau parser                                                                                                                                                    |
| S02xx | Compiling            | The Luau compiler, and the [service](starting-scripts.md#compiling)                                                                                                |
| S03xx | Declarations         | The [rules for parameters](script-parameters.md#the-declaration), and for [what else a script declares](script-declarations.md#the-declaration) and how it uses it |
| S04xx | Advice               | The Luau linter. The last two digits are those of Luau                                                                                                             |
| S05xx | Types                | The Luau [type checker](checking-scripts.md)                                                                                                                       |
| S06xx | Putting it on a node | [Attachment](starting-scripts.md), a [reload](reloading-scripts.md), and the start of an instance                                                                  |
| S07xx | Running              | A hook, a listener or the file itself                                                                                                                              |

Every code has a title and a short explanation in the catalogue. A tool can show
it when somebody asks "what does this mean?". A code that is not needed any more
is never used for something else.

What Luau says is kept as it is, apart from its form: one line, and the rest as
notes. Where its sentence does not help enough, the finder adds a help or a
second place, such as the word that a missing `end` belongs to.

### Understanding an error of a running script

Lua gives a sentence with a line. The module adds what it knows:

1. While the error is raised, it writes down which functions of scripts were
   called, before Lua forgets them.
2. The place in the sentence becomes the primary label. The callers become
   notes, up to the hook.
3. Node, slot and hook are added.
4. If something was `nil`, it looks at the line. If the line has
   `self.params.<name>`, and this parameter is a node or an asset that nobody
   has chosen, this is the reason, and the message says so (G4).

For the fourth step, the line itself is needed. So the engine must be able to
read the text of the script. Where it has none, it says nothing about the
reason, and does not guess (G8).

### Who gets it

- **The log**, as text.
- **The host**, as a diagnostic. It adds a function to the module, and gets
  every problem of a running script and of a reload. For the start of a scene,
  they are in the [result](starting-scripts.md#design).
- **Another program**, as JSON. The player sends them as
  [events](../runtime/remote-control.md#following). The form is fixed in a
  [schema](../../src/Oxygen/Scripting/Analysis/Schemas/oxygen.script-diagnostic.schema.json),
  and a diagnostic that is written and read again is the same.
- **The cook**, as [its own diagnostics](../cooking/scripts.md), with the code
  in them.

### Walk through: a camera that follows nothing

```mermaid
sequenceDiagram
  participant script as Follow.lua
  participant module as Scripting module
  participant host as Player
  participant tool as Tool
  script->>module: 1. nil with set_position
  Note over module: 2. Line 18, on_gameplay,<br/>Camera Rig, slot 1
  Note over module: 3. target is a node<br/>that nobody has chosen
  module->>host: 4. Diagnostic S0701
  host->>tool: 5. As JSON
```

1. The camera's script moves its target. There is none.
2. The module knows the line, and which instance it was.
3. It looks at line 18, finds `self.params.target`, and sees that this slot has
   no value for it.
4. The instance stops. The log shows the text above, and the player gets the
   diagnostic.
5. A tool that watches the player shows it, and can lead to the node and to the
   line.

**When it fails (G8).** The game runs from a pak, without files. Step 3 is left
out: there is no line to look at. The person still sees the line number, the
node, the slot and the hook.

### What is not so yet

The code departs from this design in these places:

- **No program of the engine gives the module the texts of the scripts.** So
  neither the player nor the examples show the line, or say that a parameter was
  not chosen (G4) ([#245](https://github.com/abdes/DroidNet/issues/245)).
- **Two messages speak of one tool.** The help for a parameter that is not
  chosen names a section of its window, and the help for an unknown name a
  folder of its projects. Other hosts have neither
  ([#247](https://github.com/abdes/DroidNet/issues/247)).
- **A script has two names.** While it runs, it is `/Content/Scripts/crane.lua`.
  If it cannot be compiled or reloaded, it is the full path on the disk
  ([#246](https://github.com/abdes/DroidNet/issues/246)).

## Decisions

| #   | Decision                                    | Why                                                                      | Rejected                                                   |
| --- | ------------------------------------------- | ------------------------------------------------------------------------ | ---------------------------------------------------------- |
| D1  | One form for all problems                   | A tool learns it once                                                    | Each finder keeps its own                                  |
| D2  | Finders do not write texts for a screen     | The same problem looks right in a log and in a window                    | Send the finished text. A tool would have to take it apart |
| D3  | The layout is that of the Rust compiler     | It has shown that people correct errors with it, and do not look them up | One line for each error                                    |
| D4  | Codes stay for ever                         | People search for them                                                   | Recognise an error by its text                             |
| D5  | The reason is only named when it is certain | A wrong reason costs more than none                                      | Guess from the sentence of Lua                             |
| D6  | A failing instance is reported once         | It stops, so there is nothing new to say                                 | Report each frame                                          |
| D7  | The text has no colours                     | It goes to files as well. Whoever shows it can colour it                 | Colours in the text                                        |

## Limits

- **A script that was compiled as `optimized`** has no names of variables. Its
  errors still name the line, and it is not told that a phase is wrong.
- **Only the first line** of several under one another is marked, except for one
  span in each text, which is drawn along the margin.

- **A trace and the counts of a profile** know only the functions that
  [ScriptApiCodeGen](../../src/Oxygen/Scripting/Tools/ScriptApiCodeGen/README.md)
  binds. The time of the others is in the line that calls them.

## Reference

### Looking into a running game

A name can be a part of the name of a node or of its script.

| Command or setting           | What it does                                                                                                     |
| ---------------------------- | ---------------------------------------------------------------------------------------------------------------- |
| `scripting.list [frames]`    | Shows the scripts, their state, and the time that each takes in a frame                                          |
| `scripting.inspect <name>`   | Shows the parameters, the fields of `self`, and the variables of the file                                        |
| `scripting.restart <name>`   | Ends an instance and starts it anew, also after an error                                                         |
| `scripting.run <luau>`       | Runs a text in the next gameplay phase and shows its value. What it defines stays for the next time              |
| `scripting.api <text>`       | Finds what scripts can use, by its name or its description                                                       |
| `scripting.events [name]`    | Shows who listens to an event, and how often it was heard                                                        |
| `scripting.trace [function]` | Writes to the log who calls a function, and with what. `seconds=` and `lines=` say when it ends                  |
| `scripting.profile [frames]` | Shows the lines that take the most time, and the functions that are called most                                  |
| `scripting.memory [collect]` | Shows the memory of each script                                                                                  |
| `scripting.time_limit_ms`    | How long one call into a script may take, until it is stopped with an error. 5000 at first; 0 is without a limit |

Whatever a script does, these commands end, and write only so much. While none
of them measures, scripts run as fast as without them.

### A diagnostic in JSON

```json
{
  "schema_version": 2,
  "severity": "error",
  "code": "S0701",
  "family": "runtime",
  "message": "attempt to index nil with 'set_position'",
  "labels": [
    {
      "span": {
        "source": "/Content/Scripts/Follow.lua",
        "begin": { "line": 18, "column": 5 },
        "end": { "line": 18, "column": 23 }
      },
      "message": "this is nil",
      "primary": true
    }
  ],
  "notes": ["parameter `target` is not set on this slot"],
  "slot": { "node": "Camera Rig", "slot_index": 0, "hook": "on_gameplay" }
}
```

A column counts bytes of UTF-8. `slot_index` counts from 0, and the text shows
it from 1. All codes are in
[DiagnosticCatalog.cpp](../../src/Oxygen/Scripting/Analysis/DiagnosticCatalog.cpp).
