# Cooking input

- **Purpose:** How a text about keys and actions becomes input assets.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

A designer writes one text about the input of the player: what the player can
want, and which keys say so in which situation. The cook makes an asset of each
action and of each mapping context in it. It checks what can be checked without
playing: that every key and every action exists, and that every mapping can do
something.

What the assets hold and how they become active is explained in
[input assets](../content/input-assets.md). How a cook runs and publishes in
general is [importing](importing/README.md). This page has only what is special
when input is cooked.

## Why

For the ship, the designer needs eleven actions and three contexts: walking,
steering and the menu. They belong together. Whoever changes `Jump` wants to see
all keys that jump. As fourteen files, this would be a search through a folder.

But the game does not need them together. The menu is there from the start, and
the ship comes later. The hatch belongs to a scene that another team makes, and
that team wants to use `Interact` too, without copying it.

And a mistake in input is hard to see. A wrong key name, or a combination that
can never be completed, gives no picture that looks wrong. It gives nothing at
all, and somebody presses the key again and again.

## What happens

| #   | Situation                                     | What the author sees                                                                                                     |
| --- | --------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------ |
| S1  | The input of the player is cooked             | One text gives eleven actions and three contexts, each with a path of its own                                            |
| S2  | The team of the hatch uses `Interact`         | Names it by its path. It is the same action                                                                              |
| S3  | A key is misspelt                             | The cook refuses, and an editor that knows the schema marks it while it is typed                                         |
| S4  | A mapping names an action that does not exist | The cook refuses, with the place                                                                                         |
| S5  | A mapping can never do anything               | The cook refuses, and says why                                                                                           |
| S6  | Two other teams both have a `Jump`            | Nothing collides: each has the path of its own text in it                                                                |
| S7  | `Jump` and `jump` stand in one text           | The cook refuses. Their files could not both exist everywhere                                                            |
| S8  | The text is moved to another folder           | Its assets have other paths. Who names them has to be changed, or [redirected](../content/portable-references/README.md) |
| S9  | Several things are wrong                      | All are reported at once, and none of the assets changes                                                                 |

## The idea

**One text is a container. What it declares are assets of their own.**

- People work with the text, the game with the assets.
- The path of the text is a part of the path of each asset. So a name must be
  unique in its text only.
- The text is cooked whole or not at all, since its parts mean something only
  together.

```mermaid
flowchart LR
  text(["Player<br/>.input.json"]) --> check["Check"]
  others[("Actions of<br/>other texts")] --> find["Find<br/>actions"]
  check --> find
  find --> actions[("Player.input/<br/>Jump.oiact")]
  find --> contexts[("Player.input/<br/>Walking.oimap")]
```

## Terms

_Action_, _mapping_, _trigger_, _mapping context_ and _slot_ are explained in
[input assets](../content/input-assets.md#terms). This page adds:

- **Input source**: the text, `*.input.json`.
- **Container**: something with a path that holds other assets below it. A
  [model](importing/model-imports.md) is another example.

## Design

### Parts

| Part                                                                                | It decides                                                  | It refuses to                    |
| ----------------------------------------------------------------------------------- | ----------------------------------------------------------- | -------------------------------- |
| [Schema](../../src/Oxygen/Cooker/Import/Schemas/oxygen.input.schema.json)           | Which words exist, and which field belongs to which trigger | Know the other parts of the text |
| [Reader](../../src/Oxygen/Cooker/Import/Internal/InputSource.h)                     | Whether the text holds together                             | Open another file                |
| [Pipeline](../../src/Oxygen/Cooker/Import/Internal/Pipelines/InputImportPipeline.h) | Which asset each name means, and what is stored             | Read the source file             |
| [Job](../../src/Oxygen/Cooker/Import/Internal/Jobs/InputImportJob.h)                | When the text is read, and when all is published            | Know what is in it               |
| [Encoders](../../src/Oxygen/Data/InputMappingContextEncoder.h)                      | The order of the bytes                                      | Judge a value                    |

What they promise:

- **The reader** needs the text only. A tool can ask it about a text that was
  never saved, and gets the faults that the cook would report, with the same
  codes at the same places.
- **The pipeline** builds everything first, and hands out the first asset when
  the last one is right.

### Paths of the assets

The path of the text in the project is its identity, without the last `.json`:

```text
/Content/Input/Player.input.json     the text
/Content/Input/Player.input          its identity
/Content/Input/Player.input/Jump.oiact
/Content/Input/Player.input/Walking.oimap
```

Two texts can never give the same path, even in one folder (S6). Renaming an
action gives it another path, and moving the text gives one to all (S8).

An action and a context may have the same name, because their endings differ.
Two actions may not, also not if only the case differs (S7).

### Naming an action

| Written                                | Means                                             |
| -------------------------------------- | ------------------------------------------------- |
| `Jump`                                 | The action `Jump` of this text                    |
| `Common.input/Interact.oiact`          | The action `Interact` of the text beside this one |
| `/Library/Input/Menu.input/Back.oiact` | An action in another mount                        |

The ending decides which it is. Everything with an ending is a
[reference](../content/portable-references/reference-resolution.md) as in any
other file. It is looked up in the indexes of the folders that the job may read,
and must be an action. This holds for the action of a mapping, for the one that
a chord or a chain waits for, and for the steps of a combo.

So the other text must be cooked before this one, and a manifest
[states this](importing/import-jobs.md#order-between-jobs). Inside one text, the
order does not matter: a context may use an action that is declared below it.

### Triggers

A trigger that needs no numbers can be written as one word:

```json
{ "action": "Jump", "slot": "Space", "trigger": "pressed" }
```

This works for `pressed`, `released` and `down`. All others are written in the
list `triggers`, with their fields:

| Trigger                    | Fields                                                                            |
| -------------------------- | --------------------------------------------------------------------------------- |
| `hold`, `hold_and_release` | `hold_time`                                                                       |
| `tap`                      | `tap_time`, the longest press that counts                                         |
| `pulse`                    | `interval`                                                                        |
| `chord`                    | `linked_action`, which must be active                                             |
| `action_chain`             | `linked_action`, which must come first; `max_delay`; `require_prerequisite_held`  |
| `combo`                    | `combo_actions`: the steps, each with its action, what completes it, and its time |

A field that belongs to another trigger is refused. Somebody who writes
`interval` for a `hold` expects something that will not happen.

What each trigger does, and how several work together, is explained by the
[input module](../../src/Oxygen/Input/Docs/Triggers).

### What is checked

1. **The schema:** words, fields, and the names of slots. The list of slots in
   the schema is the one of the platform; a test compares them. An editor that
   reads the schema offers them while the author types (S3).
2. **The text as a whole:** no name twice, also in another case. Each local name
   is declared. Each number can be stored.
3. **Whether a mapping can do something** (S5):
   - It has at least one trigger.
   - A time that a trigger waits for is more than zero.
   - Each step of a combo says what completes it, and each step after the first
     has time for it.
4. **The references:** each leads to an action.

Each step reports all its faults (S9). If one is found, the next step does not
begin, because it would report the consequences as well.

The third step exists because nothing else would notice. The game accepts such a
mapping, and it is silent for ever.

### Walk through: the input of the player

```mermaid
sequenceDiagram
  participant reader as Reader
  participant pipeline as Pipeline
  participant folders as Cooked folders
  Note over pipeline: 1. Gets the text
  pipeline->>reader: 2. Is it right?
  reader-->>pipeline: 11 actions,<br/>3 contexts
  pipeline->>folders: 3. Interact.oiact
  folders-->>pipeline: Its key
  Note over pipeline: 4. Builds all<br/>contexts
  Note over pipeline: 5. Hands out<br/>14 assets
```

1. The job reads `Player.input.json` and gives the text to the pipeline.
2. The reader checks it, and gives back what it declares.
3. `Walking` maps E to `Common.input/Interact.oiact`. The pipeline finds the
   action in the folder, where the job of the other text has published it.
4. It builds the three contexts, with the keys of all actions in them.
5. It hands out the actions and the contexts. The job publishes them together
   (S1).

**When it fails (S5).** The designer added a combo: `Jump`, then `Kick`. They
gave the second step no time. Step 2 refuses it, at
`/contexts/0/mappings/6/triggers/0/combo_actions/1`: after `Jump`, no frame is
left in which `Kick` would count. The old input stays as it is. Without this
check, the cook would succeed, and somebody would spend an afternoon with the
two keys.

### What is not so yet

The code departs from this design in these places:

- **A mapping that can never do anything is cooked without a word** (S5): one
  without a trigger, or a combo whose steps have no time. What completes a step
  must be written as well: the usual value of the schema is 0, which nothing
  fulfils.
- **A `tap` takes its time from `hold_time`**, and may be written without one,
  also as a single word. It then counts only if the key is pressed and released
  within one frame, which a player can hardly do.
- **A time of 0 is accepted** for `hold` and `pulse`. A pulse then takes one
  second.
- **`Jump` and `jump` in one text** are found when the folder is published (S7).
  The other jobs that were running
  [fail with this one](importing/publishing-results.md#when-one-job-of-a-cohort-ends-badly)
  ([#220](https://github.com/abdes/DroidNet/issues/220)).
- **Only the first missing action of another text** is reported (S9), and only
  the first wrong number of a context
  ([#221](https://github.com/abdes/DroidNet/issues/221)).
- **An action or a context cannot have a `description`.** The schema refuses it,
  so an author has no place to say what an action is for.

## Decisions

| #   | Decision                                                  | Why                                                             | Rejected                                                                                                     |
| --- | --------------------------------------------------------- | --------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------ |
| D1  | One text for many actions and contexts                    | They are thought of together                                    | A file for each. Changing one key would mean to open three                                                   |
| D2  | Each of them is an asset                                  | A scene starts one context, and another team uses one action    | One asset for the whole text. Who needs an action would load all of it                                       |
| D3  | The path of the text is in the path of its assets         | Two texts can use the same names, in one folder too             | One folder for all actions. The second `Jump` would replace the first                                        |
| D4  | A local name for what is in the text, a path for the rest | Within a text a name is enough, and it survives moving the text | Always a path. Each mapping would be a long line, and wrong after a move                                     |
| D5  | Keys, triggers and scales stand in the mapping            | The same action is pressed here and held there                  | In the action. It would then need one version for each situation                                             |
| D6  | One-word triggers for the simple cases                    | Nearly all mappings are of this kind                            | Only the long form                                                                                           |
| D7  | What can never happen is refused                          | The author expects something, and the game stays silent         | A warning. The [`batch` command](textures.md#what-is-not-so-yet) hides those of a job that succeeds, for one |
| D8  | The names of slots are in the schema                      | An editor can offer them                                        | Check them in the cook only. The author would learn of a wrong name much later                               |

## Limits

- **Any number** of actions, contexts and mappings. A text of some thousand
  mappings is still a small file.
- **Input is cooked on the import thread**, since there is nothing to compute.

## Reference

The [schema](../../src/Oxygen/Cooker/Import/Schemas/oxygen.input.schema.json)
has every field. A part of the player's input:

```json
{
  "actions": [
    { "name": "Move", "type": "axis2d", "accumulation": "cumulative" },
    { "name": "Jump", "type": "bool", "consumes_input": true }
  ],
  "contexts": [
    {
      "name": "Walking",
      "priority": 100,
      "mappings": [
        { "action": "Move", "slot": "W", "trigger": "down", "scale": [0, 1] },
        { "action": "Move", "slot": "S", "trigger": "down", "scale": [0, -1] },
        { "action": "Move", "slot": "A", "trigger": "down", "scale": [-1, 0] },
        { "action": "Move", "slot": "D", "trigger": "down", "scale": [1, 0] },
        { "action": "Jump", "slot": "Space", "trigger": "pressed" },
        {
          "action": "Common.input/Interact.oiact",
          "slot": "E",
          "triggers": [{ "type": "hold", "hold_time": 0.4 }]
        }
      ]
    }
  ]
}
```

What a field has when it is not written:

| Field                                    | Usual value                                |
| ---------------------------------------- | ------------------------------------------ |
| `consumes_input`                         | No                                         |
| `accumulation`                           | `highest_absolute`: the strongest one wins |
| `priority`                               | 0                                          |
| `scale`, `bias`                          | `[1, 1]`, `[0, 0]`                         |
| `behavior`, `actuation_threshold`        | `implicit`, 0.5                            |
| `max_delay`, `require_prerequisite_held` | 0, which waits without limit; no           |
| What completes a step of a `combo`       | That its action triggers                   |

Its job in a manifest:

```json
{
  "id": "player-input",
  "type": "input",
  "source": "/Content/Input/Player.input.json",
  "virtual_path": "/Content/Input/Player.input",
  "depends_on": ["common-input"]
}
```

The [`input` command](../../src/Oxygen/Cooker/Tools/ImportTool/README.md) cooks
a single text.
