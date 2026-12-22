# Findings, in code and in designs

Last updated: 2026-12-22

Part of [better designs for Oxygen](README.md), which says
[what happens to each finding](README.md#tracking-what-i-find).

**Except for the two that are filed, these are suspicions.** I noted them while
reading, before this ledger had to be exact. Each gets its file and line, what
each side says, and how it was confirmed, and only then an issue or a
correction.

## Engine: code that does not do what the design intends

| Finding                                                                                                      | State                                                       |
| ------------------------------------------------------------------------------------------------------------ | ----------------------------------------------------------- |
| Soft bodies are simulated but the mesh on screen does not deform.                                            | Filed, [#138](https://github.com/abdes/DroidNet/issues/138) |
| A soft body cannot be anchored to a rigid body.                                                              | Filed, [#139](https://github.com/abdes/DroidNet/issues/139) |
| A soft body's `self_collision` is cooked and never read, and its scale is fixed at 1 when a scene is loaded. | Suspected                                                   |
| A tap without a hold time gets a window of zero seconds, so it cannot fire.                                  | Suspected                                                   |
| A combo step without completion states can never complete.                                                   | Suspected                                                   |
| A combo step with a time limit of 0 resets at once. The schema says 0 means no limit.                        | Suspected                                                   |
| `hold_time` and `interval` accept 0.                                                                         | Suspected                                                   |
| Two actions whose names differ only by case, `Jump` and `jump`, are both accepted.                           | Suspected                                                   |
| About 25 Cooker tests wait on a latch with no time limit, so a failure hangs the run.                        | Suspected                                                   |

## Engine: designs that are wrong or disagree

| Finding                                                                                                                                   | State                           |
| ----------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------- |
| The input triggers say an input counts as pressed at or above the threshold. The code asks for above.                                     | Suspected, first set            |
| Pressed is described as ongoing while held. It never is. The README counts nine triggers; there are ten.                                  | Suspected, first set            |
| Input cooking says a mapping without triggers always fires. In the code it never fires.                                                   | Suspected, needs your intention |
| Input cooking describes a `description` field the schema refuses, and two rules for a broken context: skip it, or refuse all.             | Suspected                       |
| The soft body table in physics cooking is not today's schema.                                                                             | Suspected                       |
| The Cooker test README names a folder `Loose/`. It is `Cooked/`.                                                                          | Suspected                       |
| The first shadow design rejects casters lying wholly behind the visible receivers. Vortex uses the receiver mask without that depth test. | Suspected, needs your intention |
| The reasons behind receiver fitting and the receiver mask are only in the first shadow design. The shadow service does not link to it.    | Suspected                       |

## Editor

| Finding                                                                                                                                                    | State                              |
| ---------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------- |
| Deleting a folder in the Scene Explorer deletes the nodes in it, on purpose according to a comment in the code. The menu and the design say they are kept. | Suspected, needs your intention    |
| Input authoring still names the linked action `chord_action`, and predates the split into chord and chain. You decided on 2026-12-22 that both stay.       | Suspected                          |
| Viewport and tools says selection, picking and gizmos are planned. They are built.                                                                         | Suspected                          |
| The input plan lists six findings as open that were delivered: IF-1, 4, 6, 8, 9 and 12.                                                                    | Suspected                          |
| The README of Oxygen.Editor asked for .NET 9 and `dotnet build`. The application targets .NET 10 and needs MSBuild.                                        | Corrected on 2026-12-22            |
| Four editor projects have no README, which the layout requires: Assets, LivePreview, Materials and Scenes.                                                 | Confirmed: the files are not there |
| The README of the schemas project links two files that no longer exist.                                                                                    | Suspected                          |

## DroidNet, met along the way

| Finding                                                                                                               | State                                                           |
| --------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------- |
| Aura: two title bar options, `ShowTitle` and `DragBehavior`, are never read, and an example names a missing property. | Suspected                                                       |
| Aura: the forbidden cursor its README describes over pinned tabs does not appear.                                     | Suspected                                                       |
| Eight READMEs of DroidNet modules pointed to `copilot-instructions.md`, and more to a C# style file. Neither existed. | Corrected on 2026-12-22: they point to `AGENTS.md` and `rules/` |
