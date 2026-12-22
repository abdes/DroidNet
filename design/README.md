# Where the designs are

Each project keeps its own designs. This folder holds only this page and
[the rules for writing them](../rules/designs.md).

| Project           | Start here                                                                | Plans                                                                                        |
| ----------------- | ------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------- |
| **Oxygen.Engine** | [Engine designs](../projects/Oxygen.Engine/design/README.md)              | [Vortex](../projects/Oxygen.Engine/design/vortex/PLAN.md)                                    |
| **Oxygen.Editor** | [Editor designs](editor/README.md)                                        | [Roadmap](editor/PLAN.md), and [the order of work to V0.1](editor/plan/v01-recovery-plan.md) |
| Any other project | Its own `README.md`, then its `docs/` or `design/` folder when it has one | [`plan/`](../plan) at the repository root                                                    |

A new design goes in the project it belongs to. When a feature needs both the
engine and the editor, the engine's part is an engine design, and the editor's
design links to it. Never the other way round.

The editor's documents are still in `design/editor/`. They will move to
`projects/Oxygen.Editor/`, which already holds the editor's rules.
