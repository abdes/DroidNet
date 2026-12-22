# Crash recovery

| Status   | Last updated | Checked against the code            | Tracked by |
| -------- | ------------ | ----------------------------------- | ---------- |
| Proposed | 2026-12-22   | Section 3: 2026-12-22, at 0bf0de990 | -          |

When the editor crashes, the author restarts it, opens the project and finds the
work there: the same documents, with the changes they had, still unsaved. The
editor keeps a _recovery copy_ of each document that has unsaved changes. It
writes the copy two seconds after the last edit, away from the project, and
never touches the author's file. Opening a document that has a recovery copy
gives the unsaved work instead of the file; everything after that is what the
editor already does with an unsaved document. If the project crashes the editor
again as soon as it opens, the author can open it without the engine and repair
it. A crash costs a few seconds of work and the undo history. This comes after
V0.1.

[Why](#1-why) · [What happens](#2-what-happens) · [Today](#3-today) ·
[The idea](#4-the-idea) · [Terms](#5-terms) · [Design](#6-design) ·
[Decisions](#7-decisions) · [Limits](#8-limits) · [Proof](#9-proof) ·
[Impact](#10-impact) · [Reference](#11-reference) ·
[Known faults](#known-faults)

## 1. Why

A level designer lights the quay of the Harbor scene. The scene was saved with
three lamps. Over half an hour they place nine more and turn the Wet stone
material glossy. Then the renderer, which runs inside the editor, crashes and
takes the editor with it. The nine lamps and the material are gone, and nobody
remembers where the lamps stood.

They want to start the editor again and carry on. They do not want to feel that
something is protecting them: no pause while they edit, even in a big scene. And
if the last lamp is what crashes the renderer, they must not be locked out of
their own project.

**In scope:** unsaved changes to scenes, materials and model import settings,
after any sudden end of the editor: a crash, a power cut, Task Manager.

**Not in scope:**

- The undo history, the selection, the camera and the window layout from before
  the crash.
- Earlier versions of saved work: source control owns those.
- Making the engine crash less, which is the engine's work.

## 2. What happens

[The interactive mockup](mockups/crash-recovery.html) shows every situation that
has something to see. Its panel at the bottom shows what is on disk, and **Crash
the editor** works at any moment.

| #   | Situation                                                   | What the author does and sees                                                                                                                                                                                                                           |
| --- | ----------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| S1  | The editor crashed; they start it again                     | The Project Explorer opens, as always. Harbor town says _Unsaved work from 14:32_. It keeps saying so until they open it, today or next month.                                                                                                          |
| S2  | They open Harbor town                                       | Harbor opens with 12 lamps and Wet stone with its gloss. Both have the unsaved dot. A bar on each says _Recovered. These are your unsaved changes from 14:32. The file changes when you save._                                                          |
| S3  | They keep the work                                          | They go on editing, or Save. Saving removes the bar and the dot. Closing the bar only hides it.                                                                                                                                                         |
| S4  | They do not want the work                                   | **Go Back to Saved** on the bar asks _Discard your changes to Harbor and reload?_, then shows the saved file.                                                                                                                                           |
| S5  | The editor crashed with nothing unsaved                     | Nothing is said and the project opens as always.                                                                                                                                                                                                        |
| S6  | They save, undo back to the saved state, or close normally  | Closing asks today's question. Whatever they answer, nothing is recovered next time: Don't Save means it.                                                                                                                                               |
| S7  | The crash comes in the middle of an edit                    | The lamp being dragged is back where it was before the drag. An edit made in the last two seconds may be missing; during uninterrupted editing, the last ten.                                                                                           |
| S8  | They edit a scene of 10,000 nodes                           | They feel nothing: no dropped frame, no delayed key.                                                                                                                                                                                                    |
| S9  | The editor crashes again right after the project opened     | Opening it the next time first asks: _Harbor town crashed right after it opened. Your unsaved work from 14:32 is safe._ **Open with Preview Off**, **Open as Usual** or **Cancel**. The same question comes when saved work is what crashes the editor. |
| S10 | They choose Open with Preview Off                           | All the work is there and can be edited and saved; the viewport says _The preview is off_. They delete the last lamp, save, and press **Turn On**. If it crashes once more, the question returns.                                                       |
| S11 | The file changed since the crash, for example by a git pull | Their work is in the editor, with today's bar _File changed on disk_: **Reload**, **Keep Mine**, **Save a Copy**.                                                                                                                                       |
| S12 | The file was deleted or moved since the crash               | Their work is in the editor, with today's bar _File missing on disk_: **Save** writes it again, **Close** discards it.                                                                                                                                  |
| S13 | A recovery copy cannot be written, for example a full disk  | A bar says _Your unsaved work is not protected_ and why. Editing and saving go on. The bar goes away with the next copy that works.                                                                                                                     |
| S14 | A recovery copy cannot be opened                            | A bar names the document and the reason. The document opens as it was saved. **Show Copy** opens the folder of the copy, **Discard Copy** deletes it; until then the project keeps its mark.                                                            |
| S15 | Two scenes had unsaved work                                 | A window shows one scene. The one changed last opens; a bar offers the other: **Open Lighthouse**. If they do not open it, it waits, and the project keeps its mark.                                                                                    |
| S16 | The project is open in two editors and one crashes          | The other editor is not affected. The crashed one, started again, gets its own work back, never that of the editor still running.                                                                                                                       |
| S17 | The crash comes just after a save, before the clean-up      | The file already holds the work. The document opens as saved, without a bar.                                                                                                                                                                            |

## 3. Today

### Reused as it is

- One class, [`Document`][document], is every open document. It is dirty while
  its history is away from the position of its last save. It holds the version
  of the file it read, and a save writes only over that version.
- The bars for a file that changed or disappeared, and their actions, are in the
  Shell's [document area][banner]. Reload asks before it [discards the
  changes][confirm].
- [`OpenDocuments`][opendocs] is the one place where a file becomes a document.
- Authoring works without the engine. The workspace opens the start scene [even
  when the preview fails][workspace], and the [preview session][preview] can
  start the engine later.

### In the way

- The engine runs in the editor's process
  ([`NativeEngineSession`][nativesession]). A native crash ends the process
  before any of our code runs. An unhandled managed exception is logged, then
  the process [kills itself][app]. So the work must already be on disk.
- Taking a scene for saving also encodes it, on the thread that edits
  ([`SceneContent.Capture`][scenecontent]), and the [encoder][serializer] builds
  the whole JSON tree in memory. Section 8 has the measurements: this cannot run
  behind an author's back.
- A capture may [refuse a save][materialcontent], and a model's capture [writes
  the import record itself][modelcontent]. Neither gives a recovery copy its
  content.

### Missing

- Nothing about unsaved documents is on disk.
- Nothing knows that the last run crashed.

## 4. The idea

**A recovery copy is an unsaved document on disk: its content, and the version
of the file it was changed from.**

- **Restoring is not a feature.** Opening the document from its copy gives an
  ordinary unsaved document. Save, Don't Save, Play, Cook and the conflict bar
  work on it with no new rule.
- **Conflicts solve themselves.** The document comes back holding the file
  version it had. If the file is another version now, that is the case the
  editor already handles (S11, S12).
- **A copy lives exactly as long as the unsaved changes.** Saved, undone or
  discarded: no copy. So a copy that nobody is keeping is proof of a crash, and
  S5 and S6 need no code of their own.

```mermaid
flowchart LR
  author([Author]) -- edits --> doc[Open document]
  doc -- "Save, when the author says so" --> file[(Author's file)]
  doc -- "two seconds after an edit" --> copy[(Recovery copy)]
  copy -- "opening it after a crash" --> doc
  file -- "opening it otherwise" --> doc
```

## 5. Terms

- **Unsaved changes**: what a document holds and its file does not. The document
  is dirty.
- **Recovery copy**: the unsaved changes of one document, on disk, outside the
  project. There is at most one per open document, always the latest. It is
  _kept_ while an editor has the document open, _left behind_ when that editor
  ended without closing it, and _gone_ once the changes are saved, undone or
  discarded.
- **Session**: a project open in an editor, from opening to closing. Each has
  one folder for its recovery copies. The folder is left behind when the editor
  ends without closing the project.
- **Recovered document**: a document opened from a recovery copy and not saved
  since.
- **Early crash**: the editor ends before the project has been open with its
  preview running for one minute.
- **Preview off**: the project is open and the engine does not run, because the
  author chose so.

A recovery copy, from its first write to its end:

```mermaid
stateDiagram-v2
  [*] --> Kept: an edit, then two quiet seconds
  Kept --> Kept: another edit
  Kept --> [*]: saved, undone or discarded
  Kept --> LeftBehind: the editor ends suddenly
  LeftBehind --> Kept: the project opens again
```

## 6. Design

| Part                            | Module                          | Decides                                                          | Refuses                                                |
| ------------------------------- | ------------------------------- | ---------------------------------------------------------------- | ------------------------------------------------------ |
| `RecoveryCopies`, new           | `Oxygen.Editor.Documents`       | When a document's copy is written and when it goes               | To know what a scene or a material is; to show a thing |
| `RecoveryStore`, new            | `Oxygen.Editor.Documents`       | Where copies are, and whether a folder is left behind            | To interpret a copy                                    |
| `Document`, `OpenDocuments`     | `Oxygen.Editor.Documents`       | Whether a file opens from disk or from its copy                  | To open a tab or ask a question                        |
| The document kinds and contents | Scenes, Materials, Models       | What is in a copy, and how it is read back                       | To decide when                                         |
| `PreviewSession`                | `Oxygen.Editor.LivePreview`     | Whether the engine runs for this project                         | To know why it is off                                  |
| `ProjectActivationCoordinator`  | `Oxygen.Editor.Composition`     | Whether to ask before opening (S9)                               | To read copies                                         |
| `WorkspaceViewModel`            | `Oxygen.Editor.Composition`     | Which documents open, and the workspace's bars (S10, S13 to S15) | To restore content                                     |
| `DocumentAreaViewModel`         | `Oxygen.Editor.Shell`           | Which bar a document shows (S2, S4, S11, S12)                    | To know about crashes                                  |
| `RecentProjectsListViewModel`   | `Oxygen.Editor.ProjectExplorer` | The mark on a project (S1)                                       | To open documents                                      |

`Oxygen.Editor.Documents` is a foundation module without windows; everything
else depends on it, never the other way round.

### Writing a copy: `RecoveryCopies`

One per session. It lives on the thread that edits documents; only encoding and
writing leave that thread.

**Promise.** Two seconds after the last edit, the document's unsaved changes are
on disk. While edits keep coming, they are there every ten seconds. The author's
thread is never held for more than two milliseconds at a time. A failed write
keeps the previous copy, says so once, and is tried again after the next edit or
ten seconds later. When a document becomes clean, or is closed by the author,
its copy goes. Disposing the documents without that decision, as a failing host
does, deletes nothing.

How it takes a copy:

1. `Document` tells it that the history moved, or that a save finished while
   newer edits exist.
2. After the wait, if no edit is in progress, it asks the content to begin a
   copy. It then calls it in steps of at most two milliseconds and gives the
   thread back for a frame between steps.
3. If the history moved or an edit began between two steps, it drops what it
   took and waits for the next quiet moment. So a copy is always one state the
   document really was in.
4. With the last step it reads the document's file version. The rest runs on a
   background thread: the content encodes into the store's stream.
5. Writes and deletes of one document run one after the other. A document saved
   during a write ends without a copy.

**What a kind puts in a copy** is its own business, and only the kind reads it:

| Kind     | In the copy                                          | Reading it back                                                                                                            |
| -------- | ---------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------- |
| Scene    | The scene and its explorer layout, straight to JSON  | The checks a scene file gets, without resolving references: they are already absolute                                      |
| Material | The material file                                    | As a material file                                                                                                         |
| Model    | The edited import record and the one it started from | If the import record on disk is newer, the edits go over it with today's [`TakeRecord`][modelcontent], as after a reimport |

The scene takes its nodes one by one, so a step can stop at any node. It copies
the explorer layout too, because the layout's entries go on changing. It does
not use the encoder of Save (D6).

A kind also answers for S17: when the file on disk is not the version the copy
started from, it compares the copy with the file. If they hold the same work,
the save had finished; the copy goes and the file opens.

### Keeping copies: `RecoveryStore`

One per editor. It keeps a folder per session under the editor's own state
folder, beside its [state database][paths]; the layout is in
[section 11](#11-reference).

**Promise.** A copy on disk is complete or absent: it is written to a temporary
file, flushed, then renamed. A folder in use is never handed to anyone else: its
session holds a lock file open, and Windows releases it when the process ends,
however it ends. A copy is deleted only by the session that has its folder.

- **Whose folder is it?** The one with the project's id and the same project
  path. If the recorded path no longer holds the project, the id is enough: the
  project was moved.
- **Taking over.** Opening a project takes its latest left-behind folder and
  goes on using it. Nothing is moved or rewritten, so a crash in the middle of
  recovery loses nothing. With two left behind, two editors get one each, and
  the project keeps its mark until both are dealt with (S16).
- **Closing.** A session that closes with no copies deletes its folder. If a
  copy is still waiting (S14, S15), the folder stays, left behind on purpose,
  with its count at zero.
- **Counting.** The folder counts early crashes in a row. Taking it over adds
  one, before the engine starts. A minute with the preview running sets it back
  to zero. If it is already one or more when the project is opened, the editor
  asks (S9).

### Opening from a copy: `Document` and `OpenDocuments`

**Promise.** Opening a file that has a recovery copy gives a dirty document with
the copy's content, an empty history, the file version of the copy, and the time
it was taken. This holds for every way to open it. If the file is now another
version, the document says _changed on disk_; if it is gone, _missing on disk_.
If the copy cannot be read, the file opens as saved and the copy stays.

The document is dirty from the start because its saved position is one its
history can never return to. Undo therefore never claims to reach the saved
file. Reload does, and it is what **Go Back to Saved** calls.

The workspace opens the documents that have copies, in place of the start scene
when one of them is a scene, and shows the one changed last. A second scene
stays closed (S15). It needs no special treatment: whenever the author opens it,
it opens from its copy.

### What the author sees

- **The mark** (S1). The recent-projects list asks the store for the time of the
  latest left-behind copy of each project. A folder in use does not count.
- **The document's bar** shows one state, the most serious first: missing,
  changed on disk, recovered. It goes when the document is saved or reloaded.
- **The workspace's bars** are for what no open document can say: preview off,
  not protected, not recovered, another scene waiting. They use the bar that
  [reports a failed preview][workspacexaml] today.
- **The question** (S9) is asked in the window where the author opened the
  project, before a session exists. Cancel changes nothing.

### Preview off: `PreviewSession`

**Promise.** After `StayOff()`, the engine does not run and nothing starts it
until the author presses **Turn On**, which is today's start. If an earlier
project left the engine running in this editor, it is shut down first. Editing,
saving and the panels work, as they do today when the engine cannot start.

With the engine off, the code that crashed does not run, and all of the work is
open. The author can change or delete anything, or go back to the saved version
of one document and keep the others. We never have to guess which edit was
guilty.

### One that works: nine lamps

```mermaid
sequenceDiagram
  actor A as Author
  participant D as Document
  participant C as RecoveryCopies
  participant S as RecoveryStore
  participant W as Workspace
  A->>D: 1. places lamp 12
  D->>C: 2. the history moved
  Note over C: 3. two quiet seconds
  C->>D: 4. take the content, 2 ms at a time
  C->>S: 5. write the copy (background)
  Note over D,W: 6. the engine crashes, the process ends
  A->>W: 7. opens Harbor town
  W->>S: 8. take over the folder left behind
  W->>D: 9. open Harbor
  D->>S: 10. is there a copy?
  S-->>D: 11. the copy and its file version
  D-->>A: 12. 12 lamps, unsaved, "Recovered"
  A->>D: 13. Save
  D->>C: 14. clean
  C->>S: 15. delete the copy
```

At 9 the document compares the file with the version in the copy. They are
equal, so 13 writes without a question. Had a git pull replaced the file, 12
would show the bar of S11 instead.

### One that fails: lamp 12 crashes the engine

```mermaid
sequenceDiagram
  actor A as Author
  participant O as Project activation
  participant S as RecoveryStore
  participant P as PreviewSession
  Note over S: 1. first crash, folder left behind, count 0
  A->>O: 2. opens Harbor town
  O->>S: 3. take over, count 1
  O->>P: 4. start the engine
  Note over P: 5. lamp 12 crashes it again
  A->>O: 6. opens Harbor town
  O->>S: 7. the count is 1
  O->>A: 8. asks
  A->>O: 9. Open with Preview Off
  O->>S: 10. take over, count 2
  O->>P: 11. stay off
  A->>A: 12. deletes lamp 12, saves
  A->>P: 13. Turn On
  Note over S: 14. one minute with the preview: count 0
```

The copy with 12 lamps survives 5 untouched, because the takeover changed only
the count. If the author presses **Turn On** at 13 without removing the lamp,
the editor crashes, the count is still 2, and 8 returns.

If lamp 12 was already saved, there is no copy, and the count still works: a
folder exists for every open project, with or without copies.

## 7. Decisions

| #   | Decision                                                                 | Reason                                                                                                                                 | Rejected                                                                                                                                                                                                                  |
| --- | ------------------------------------------------------------------------ | -------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | Never write the author's file without Save                               | A half-finished idea stays the author's to throw away.                                                                                 | **Save every few minutes**, the simplest answer. Every save also triggers a cook and shows in source control, Don't Save would have nothing to go back to, and minutes of work would still be lost.                       |
| D2  | Write before a crash, never during it                                    | After a native fault our code may not run, and what is in memory may be damaged.                                                       | Saving from a crash handler.                                                                                                                                                                                              |
| D3  | Copy the whole document                                                  | One small contract for each kind, and a copy is readable on its own.                                                                   | A log of edits to replay. Every edit of every kind would need a stored form, for ever, and replaying could crash as the edits did.                                                                                        |
| D4  | Keep copies in the editor's state folder on this computer                | Cleaning the project or git cannot delete them, nobody commits them, and the project's file watcher never sees them.                   | The project's `.build` folder, which people delete to start clean. Beside each file, where they would show up in shared folders and source control.                                                                       |
| D5  | Opening a file looks for its copy                                        | One place covers the restart, a scene opened later, and a second window. The author never sees the old scene flash before the new one. | A separate restore step that opens the file and then replaces its content.                                                                                                                                                |
| D6  | A scene's copy does not go through Save's encoder                        | Measured: even in the background it stops the other threads for 30 ms, again and again ([section 8](#8-limits)).                       | One encoder for both. Changing Save's encoder is worth doing for its own sake, and nothing here depends on it.                                                                                                            |
| D7  | After repeated early crashes, offer to open without the engine           | It keeps all of the work, and it also gets the author out when saved work is the cause.                                                | Dropping the last edit or keeping older copies: a guess, which can be wrong and loses work. Running the engine in its own process: it would cure the cause, and it is a redesign of the viewport and of all live editing. |
| D8  | Reopening is automatic the first time and asks only after an early crash | The maintainer decided: the work is just there.                                                                                        | A list to pick from at every restart.                                                                                                                                                                                     |
| D9  | The Project Explorer stays the first page and marks the project          | The maintainer decided. It also leaves a way to open another project when one keeps crashing.                                          | Reopening the last project by itself.                                                                                                                                                                                     |
| D10 | The undo history does not come back                                      | Its entries are functions in memory. The maintainer agreed.                                                                            | Storing it, which is the log of D3.                                                                                                                                                                                       |

## 8. Limits

**The author feels nothing (S8).** This is the limit that shapes the design. A
frame at 60 Hz lasts 16.7 ms. These are measurements on the maintainer's
machine, outside the editor, with the editor's current Debug scene code and a
flat scene of nodes that each have a mesh. The last two columns run on a
low-priority background thread and show how long they stopped a busy thread
beside them.

| Nodes  | Taking the scene, all at once | Save's encoder, in the background  | Straight to a file, in the background |
| ------ | ----------------------------- | ---------------------------------- | ------------------------------------- |
| 1,000  | 1.3 ms, at most 1.9           | 66 ms; stops others up to 8 ms     | 9 ms; no stop over 1 ms               |
| 10,000 | 7 ms, at most 18              | 477 ms; stops others up to 30 ms   | 24 ms; stops others up to 1.7 ms      |
| 20,000 | 20 ms, at most 37             | 1,022 ms; stops others up to 37 ms | 46 ms; stops others up to 2.2 ms      |

- Taking 10,000 nodes at once can drop a frame, so it goes in steps of 2 ms.
- Save's encoder makes so much garbage that collecting it stops every thread. A
  background thread does not help, hence D6.
- Taking the scene in steps was not measured: the step is a time limit, so a
  slower machine takes more steps, not longer ones. The proof of S8 measures the
  whole in the editor.

**What a crash costs.** The changes since the last copy: two seconds, or ten
while edits keep coming. In a scene of 10,000 nodes a copy needs a gap of
roughly 0.2 s between two edits. If edits come faster than that without a pause,
the copy waits for the first gap.

**Disk.** One copy per unsaved document: 14 MB for 10,000 nodes. No copies pile
up over time, except those the author has not dealt with, which are never
deleted for them.

**Stopping the editor from a debugger is a crash** to this design. A developer
who does so twice within a minute of opening a project gets the question of S9.

**Versions.** A copy from an editor with another copy format, or with content
the current code does not accept, is S14. There are no compatibility readers.

## 9. Proof

A _killed_ editor is ended with `TerminateProcess`, which leaves our code as
little chance as a native crash.

| #   | Given, when, then                                                                                                                                                                                       | Checked by                                                     |
| --- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------- |
| S1  | Given a project with a copy left behind at 14:32, when the recent projects load, then its row says _Unsaved work from 14:32_.                                                                           | UI test                                                        |
| S2  | Given 3 saved lamps and 12 in the editor for over two seconds, when the editor is killed and the project opened, then Harbor has 12 lamps, is unsaved and shows the bar, and the file still has 3.      | Integration test for each kind; by hand with the real editor   |
| S3  | Given the recovered Harbor, when it is saved, then the file has 12 lamps, and the copy and the bar are gone.                                                                                            | Integration test                                               |
| S4  | Given the recovered Harbor, when Go Back to Saved is confirmed, then it has 3 lamps, is clean, and its copy is gone.                                                                                    | Integration test                                               |
| S5  | Given no unsaved changes, when the editor is killed, then the project has no mark and opens its start scene.                                                                                            | Integration test                                               |
| S6  | Given a copy, when the author undoes to the saved state, or closes with Don't Save, then the copy is gone. When the documents are disposed without a decision, it is still there.                       | Unit test                                                      |
| S7  | Given a copy and a drag in progress, when the editor is killed, then the document opens as it was before the drag. Given edits every 100 ms for 30 s in a small scene, then no copy is older than 11 s. | Unit test with a fake clock                                    |
| S8  | Given 10,000 nodes and an edit every three seconds for a minute, then the UI thread is never held for over 4 ms by a copy, and frame times match a run with copies turned off in the test.              | Performance test in the editor, Release build                  |
| S9  | Given an early crash after a takeover, when the project is opened, then it asks. Given a minute with the preview before that crash, then it does not. Both with and without copies.                     | Unit test                                                      |
| S10 | Given Open with Preview Off, then the engine is never initialized, the scene can be edited and saved, and Turn On starts it.                                                                            | Integration test; by hand with a scene that crashes the engine |
| S11 | Given a copy, when the file is replaced before opening, then the document shows its own work and _changed on disk_, and Save does not overwrite the file.                                               | Unit test                                                      |
| S12 | The same with the file deleted: _missing on disk_, and Save writes it.                                                                                                                                  | Unit test                                                      |
| S13 | Given a store that fails to write, then the bar shows, the previous copy is intact, and the next write that works removes the bar.                                                                      | Unit test; UI test for the bar                                 |
| S14 | Given a damaged copy, then the file opens as saved, the bar gives the reason, and the copy stays until discarded.                                                                                       | Unit test; UI test for the bar                                 |
| S15 | Given copies of two scenes, then the later one opens, and opening the other one gives its unsaved work.                                                                                                 | Integration test                                               |
| S16 | Given two editors on one project and one is killed, when it restarts, then it gets its own copies and the running editor keeps its own.                                                                 | Integration test with two processes                            |
| S17 | Given a file that already holds the copy's work, then the document opens clean and the copy is gone.                                                                                                    | Unit test for each kind                                        |

## 10. Impact

**Contract lines that change when this lands.** They say there is no crash
recovery in V0.1. That stays true until then, so nothing changes now.

- [PRD](../../PRD.md): the non-goal "autosave or crash recovery of changes after
  the last explicit successful Save" (section 4), the last sentence of
  `REQ-038`, and "No autosave/recovery of unsaved edits is promised" (section
  9).
- [Architecture](../../ARCHITECTURE.md): "Crash recovery is limited to explicit
  Save", in the rules on saving.
- [Documents and commands](../../lld/documents-and-commands.md): "Crash recovery
  is explicitly limited to the last successful Save".

"There is no autosave" in
[content cooking](../../lld/content-cooking-workflows.md) stays true: a recovery
copy is not a save and never cooks. The
[V0.1 qualification](../../plan/ED-M11-v01-release-qualification.md) keeps its
non-scope line, because this is not in V0.1.

**Designs that gain a part:** [document kinds](../../lld/document-kinds.md)
(what a kind puts in a copy, opening from one),
[live preview](../../lld/live-preview.md) (preview off), and
[the workspace shell](../../lld/project-workspace-shell.md) (which documents
open).

**Code.** Every document content and kind implements the two new members, the
test ones included. The Project Explorer gains a reference to
`Oxygen.Editor.Documents`. No file format of a project changes, the engine does
not change, and nothing is deleted.

## 11. Reference

```text
<editor state folder>/Recovery/
└── <project id>/
    └── <session id>/
        ├── session.lock          held open by the editor that has the folder
        ├── session.json          the project's path, early crashes in a row
        ├── <document id>.copy
        └── <document id>.copy
```

A `.copy` file is one line of JSON, a line break, then the bytes of the kind.
The Project Explorer reads only the first line.

| Field           | Meaning                                               |
| --------------- | ----------------------------------------------------- |
| `format`        | The version of this layout                            |
| `asset`, `file` | The document's asset path and its file                |
| `kind`          | The name of its kind                                  |
| `base`          | The version of the file the changes started from      |
| `taken`         | When the copy was taken; the time shown to the author |

New members of the contracts in `Oxygen.Editor.Documents`:

```csharp
// IDocumentContent: starts taking everything the document holds, valid to save or not.
IRecoveryCapture BeginRecoveryCopy();

public interface IRecoveryCapture
{
    // Takes more on the editing thread, for at most the budget. True once all is taken.
    bool Advance(TimeSpan budget);

    // Encodes what was taken. Runs on any thread and reads nothing of the live document.
    Task WriteAsync(Stream destination, CancellationToken cancellationToken);
}

// IDocumentKind: the content of a copy, or that the file already holds it, or why it cannot be read.
Task<RecoveryDecodeResult> DecodeRecoveryCopyAsync(
    DocumentFile file, FileSnapshot current, RecoveryCopy copy,
    DocumentDecodeContext context, CancellationToken cancellationToken);
```

| Value                      | Setting    | Kind                 |
| -------------------------- | ---------- | -------------------- |
| Wait after the last edit   | 2 s        | Constant, no setting |
| Longest wait while editing | 10 s       | Constant, no setting |
| Step on the editing thread | 2 ms       | Constant, no setting |
| End of an early crash      | One minute | Constant, no setting |

## Known faults

Found by planning this design against the code. They are settled here before the
design is accepted.

- **The name of a copy.** A copy is named after its asset. The document's id
  cannot name it: a document gets a new one each time it opens.
- **A stale copy after Save** (S17). When the crash comes between the save and
  the clean-up, the copy looks like unsaved work. Each kind has to recognize a
  save that had finished.
- **Models** (S11, S12, S17). Saving a model writes its import record, not the
  source file. A copy is compared with the record too, also when the source file
  has not changed.
- **Keep Mine.** It changes the file version that the document holds, without
  changing its history. A new copy must be written then.
- **Rename, move and retarget** while a copy waits for a document that is not
  open. The design does not say what happens. A situation and a decision are
  missing.
- **A document that never got a tab**, because the tab failed or a newer request
  replaced it. Today it closes like a document the author closed, so its copy
  would be deleted. It must be kept.
- **"Every ten seconds"** is promised while edits keep coming. A copy is dropped
  when an edit begins during it, so the promise does not always hold.
- **Preview off** helps when the engine crashes. It does nothing for an
  unhandled exception in the editor's own code.
- **Taking a scene in steps.** A step cannot stop inside a large group today,
  because a node is always taken with everything below it. The limit of two
  milliseconds was not measured in steps.
- **Two missing parts.** Nothing in the table of parts watches the minute with
  the preview running, and nothing shows _The preview is off_ in the viewport.
- **No session folder.** The design does not say what happens when it cannot be
  created.
- **Two editors on one project** (S16).
  [Editor documents](../../lld/editor-documents.md) allows it, and
  [documents and commands](../../lld/documents-and-commands.md) refuses it.

[app]: ../../../../projects/Oxygen.Editor/src/App.xaml.cs
[banner]:
  ../../../../projects/Oxygen.Editor.Shell/src/Documents/DocumentAreaViewModel.Banner.cs
[confirm]:
  ../../../../projects/Oxygen.Editor.Shell/src/Documents/DocumentConfirmations.cs
[document]: ../../../../projects/Oxygen.Editor.Documents/src/Document.cs
[materialcontent]:
  ../../../../projects/Oxygen.Editor.Materials/src/Documents/MaterialContent.cs
[modelcontent]:
  ../../../../projects/Oxygen.Editor.Models/src/Documents/ModelContent.cs
[nativesession]:
  ../../../../projects/Oxygen.Editor.Runtime/src/Engine/NativeEngineSession.cs
[opendocs]: ../../../../projects/Oxygen.Editor.Documents/src/OpenDocuments.cs
[paths]:
  ../../../../projects/Oxygen.Managed.Core/src/Services/OxygenPathFinder.cs
[preview]:
  ../../../../projects/Oxygen.Editor.LivePreview/src/Session/PreviewSession.cs
[scenecontent]:
  ../../../../projects/Oxygen.Editor.Scenes/src/Documents/SceneContent.cs
[serializer]:
  ../../../../projects/Oxygen.Editor.World/src/Serialization/SceneSerializer.cs
[workspace]:
  ../../../../projects/Oxygen.Editor.Composition/src/Workspace/WorkspaceViewModel.cs
[workspacexaml]:
  ../../../../projects/Oxygen.Editor.Composition/src/Workspace/WorkspaceView.xaml
