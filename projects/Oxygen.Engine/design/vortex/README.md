# Vortex renderer

Start with the question you need to answer:

| Question                                                | Document                                                                                          |
| ------------------------------------------------------- | ------------------------------------------------------------------------------------------------- |
| What does Vortex deliver?                               | [Product requirements](PRD.md)                                                                    |
| How is the renderer organized?                          | [Architecture](ARCHITECTURE.md), [design overview](DESIGN.md), [source layout](PROJECT-LAYOUT.md) |
| What is a subsystem's contract?                         | [The designs](#the-designs)                                                                       |
| What was planned, delivered or deferred?                | [Roadmap](../../ROADMAP.md#-vortex)                                                               |
| What are the engineering and documentation conventions? | [Engine rules](../../AGENTS.md)                                                                   |

The [roadmap](../../ROADMAP.md) has the milestones, their state, and what is
still to decide.

The plans of open milestones are in [`plan/`](../../plan). A finished plan is
deleted once the designs hold what it taught.

After an edit, check the links from `projects/Oxygen.Engine`:

```powershell
python tools/vortex/CheckDocumentation.py
```

## The designs

These documents own the renderer's technical contracts. The
[milestones](../../ROADMAP.md#-vortex) have their delivery and results. What was
replaced is in [`replaced/`](replaced). Decided and not built:
[camera-relative rendering](../proposals/camera-relative-rendering/README.md),
[temporal resolve](../proposals/temporal-resolve/README.md) and
[virtual shadow maps](../proposals/virtual-shadow-maps/README.md).

| Topic                                 | Design                                                                                               |
| ------------------------------------- | ---------------------------------------------------------------------------------------------------- |
| Base pass and GBuffer                 | [base-pass.md](base-pass.md)                                                                         |
| Renderer upload                       | [upload.md](upload.md)                                                                               |
| Renderer GPU feedback                 | [gpu-feedback.md](gpu-feedback.md)                                                                   |
| Managed resource/view construction    | [Graphics registry contract](../../src/Oxygen/Graphics/Common/README.md#managed-resources-and-views) |
| Nexus slot retirement                 | [Nexus owner contract](../../src/Oxygen/Nexus/Docs/slot-retirement.md)                               |
| Captured-sky IBL                      | [captured-sky-ibl.md](captured-sky-ibl.md)                                                           |
| Conventional shadow sharing           | [conventional-shadow-sharing.md](conventional-shadow-sharing.md)                                     |
| Cubemap processing                    | [cubemap-processing.md](cubemap-processing.md)                                                       |
| Deferred lighting                     | [deferred-lighting.md](deferred-lighting.md)                                                         |
| Depth prepass                         | [depth-prepass.md](depth-prepass.md)                                                                 |
| Diagnostics                           | [diagnostics-service.md](diagnostics-service.md)                                                     |
| Editor rendering extension            | [editor-rendering.md](editor-rendering.md)                                                           |
| Atmosphere and fog                    | [environment-service.md](environment-service.md)                                                     |
| GPU work summary                      | [gpu-work-summary.md](gpu-work-summary.md)                                                           |
| Exposure model and integration        | [exposure.md](exposure.md)                                                                           |
| Hierarchical depth                    | [hzb.md](hzb.md)                                                                                     |
| Indirect lighting                     | [indirect-lighting-service.md](indirect-lighting-service.md)                                         |
| View initialization                   | [init-views.md](init-views.md)                                                                       |
| Lighting model and capacity decisions | [lighting-decisions.md](lighting-decisions.md)                                                       |
| Lighting GPU ABI                      | [lighting-gpu-abi.md](lighting-gpu-abi.md)                                                           |
| Light properties and ingress          | [lighting-properties.md](lighting-properties.md)                                                     |
| Lighting service                      | [lighting-service.md](lighting-service.md)                                                           |
| Multi-view composition                | [multi-view-composition.md](multi-view-composition.md)                                               |
| Occlusion                             | [occlusion.md](occlusion.md)                                                                         |
| Offscreen rendering                   | [offscreen-rendering.md](offscreen-rendering.md)                                                     |
| Point-shadow filtering                | [point-shadow-filtering.md](point-shadow-filtering.md)                                               |
| Post-processing runtime               | [post-process-service.md](post-process-service.md)                                                   |
| Runtime motion producers              | [runtime-motion-producers.md](runtime-motion-producers.md)                                           |
| Scene renderer                        | [scene-renderer-shell.md](scene-renderer-shell.md)                                                   |
| Scene textures and resource lifetime  | [scene-textures.md](scene-textures.md)                                                               |
| Scene preparation                     | [sceneprep-refactor.md](sceneprep-refactor.md)                                                       |
| Shader contracts                      | [shader-contracts.md](shader-contracts.md)                                                           |
| Local-light shadows                   | [shadow-local-lights.md](shadow-local-lights.md)                                                     |
| Shadow service                        | [shadow-service.md](shadow-service.md)                                                               |
| Shadow memory                         | [shadow-memory.md](shadow-memory.md)                                                                 |
| Skybox and static SkyLight            | [skybox-static-skylight.md](skybox-static-skylight.md)                                               |
| Translucency                          | [translucency.md](translucency.md)                                                                   |
