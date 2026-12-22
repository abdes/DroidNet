# Roadmap

The projects that take Oxygen, the engine and its editor, from one version to
the next. A project is a large piece of work with one goal and a code name. Its
milestones are in the roadmap of the [engine](projects/Oxygen.Engine/ROADMAP.md)
or of the [editor](projects/Oxygen.Editor/ROADMAP.md).

## Version 0.1

Author a scene in the editor, see it as the engine renders it, cook it, and load
it in a game, without ever repairing a file by hand.

| Code | Project                           | What it brings                                                                  | State       | Home                                                                 |
| ---- | --------------------------------- | ------------------------------------------------------------------------------- | ----------- | -------------------------------------------------------------------- |
| VX   | Vortex, the new renderer          | One modern desktop renderer in place of the old ones, precise in large worlds   | In progress | [Engine](projects/Oxygen.Engine/ROADMAP.md#vx-vortex)                |
| EX   | Exposure and lighting             | Light in physical units, and exposure that behaves like a camera                | Done        | [Engine](projects/Oxygen.Engine/ROADMAP.md#ex-exposure-and-lighting) |
| R    | A content pipeline to rely on     | Every part that imports, cooks, packs and loads content, reviewed and corrected | Done        | [Engine](projects/Oxygen.Engine/ROADMAP.md#r-content-pipeline)       |
| -    | Portable references               | Projects that can be shared, moved and used by other projects, and still cook   | In progress | [Engine](projects/Oxygen.Engine/ROADMAP.md#portable-references)      |
| ED   | The editor, level with the engine | Everything the engine can do, authored in the editor                            | In progress | [Editor](projects/Oxygen.Editor/ROADMAP.md)                          |

## After version 0.1

| Code | Project               | What it brings                                      | Home                                                         |
| ---- | --------------------- | --------------------------------------------------- | ------------------------------------------------------------ |
| VX   | Vortex, the next step | Temporal super resolution, then virtual shadow maps | [Engine](projects/Oxygen.Engine/ROADMAP.md#after-version-01) |
