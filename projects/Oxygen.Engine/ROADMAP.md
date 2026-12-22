# Oxygen.Engine roadmap

The engine's projects and their milestones. The plan of each milestone has the
details, and small work stays in the issues.

## Version 0.1

### VX: Vortex

The new renderer replaces the old ones, and is precise in large worlds.

| Milestone                                                           | What it brings                                                       | State |
| ------------------------------------------------------------------- | -------------------------------------------------------------------- | ----- |
| [VTX-M00 to VTX-M08](plan/vortex/PLAN.md#desktop-renderer-baseline) | The desktop renderer: deferred lighting, shadows, fog, several views | Done  |
| [VX-IBL-01](plan/vortex/VX-IBL-01/README.md)                        | The sky lights the scene                                             | Done  |
| [VX-OCC-04](plan/vortex/VX-OCC-04/README.md)                        | The GPU skips what is hidden, in the same frame                      | Done  |
| [VX-GPU-01](plan/vortex/VX-GPU-01/README.md)                        | The GPU only reads data that can no longer change                    | Done  |
| [VX-VIEW-03](plan/vortex/VX-VIEW-03/README.md)                      | Precise far from the origin, with a double-precision scene           | Later |

### EX: exposure and lighting

Light in physical units, and exposure that behaves like a camera.

| Milestone                                      | What it brings                                    | State |
| ---------------------------------------------- | ------------------------------------------------- | ----- |
| [EX01 to EX10](plan/vortex/exposure/README.md) | Exposure, its precision and speed, and LightBench | Done  |

### R: content pipeline

Every part that imports, cooks, packs and loads content is reviewed and
corrected.

| Milestone                                         | What it brings                                          | State |
| ------------------------------------------------- | ------------------------------------------------------- | ----- |
| [R1 to R17](design/content/engine-review-sets.md) | From file reading to paks, textures, models and scripts | Done  |

### Portable references

Projects can be shared, moved and used by other projects, and still cook.

| Milestone                                                           | What it brings                                                                                               | State       |
| ------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------ | ----------- |
| [Portable references](design/proposals/portable-references/plan.md) | New references, libraries and paks are done. Asset packages come next, then an example with several projects | In progress |

## After version 0.1

| Milestone                                          | What it brings                        |
| -------------------------------------------------- | ------------------------------------- |
| [VX-POST-02](plan/vortex/VX-POST-02/README.md)     | Temporal super resolution             |
| [VX-SHADOW-01](plan/vortex/VX-SHADOW-01/README.md) | Virtual shadow maps, after VX-POST-02 |
