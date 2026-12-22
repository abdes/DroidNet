# Vortex renderer

Start with the question you need to answer:

| Question                                                | Document                                                                                          |
| ------------------------------------------------------- | ------------------------------------------------------------------------------------------------- |
| What does Vortex deliver?                               | [Product requirements](PRD.md)                                                                    |
| How is the renderer organized?                          | [Architecture](ARCHITECTURE.md), [design overview](DESIGN.md), [source layout](PROJECT-LAYOUT.md) |
| What is a subsystem's contract?                         | [The designs](#the-designs)                                                                       |
| What was planned, delivered or deferred?                | [Milestone roadmap](../../plan/vortex/PLAN.md)                                                    |
| What are the engineering and documentation conventions? | [Engine rules](../../AGENTS.md)                                                                   |

**Current progress:** [Milestone status](../../plan/vortex/STATUS.md).
**Unfinished work:** [Open items](../../plan/vortex/OPEN_ITEMS.md).

Each milestone has a permanent directory under `plan/vortex/`. Its `README.md`
owns scope, task status, acceptance and outcome. Large validation records and
captured evidence live beside it. Technical contracts belong to the designs.

A milestone's `README.md` begins with `Status:` and a table of outcome,
remaining work and evidence. Its status is `planned`, `in_progress`,
`landed_needs_validation`, `blocked`, `validated`, `future`, `superseded` or
`removed`; the last three never mean delivered. Unfinished items link to the
open items, and identifiers never change. After an edit, run this from
`projects/Oxygen.Engine`; `--write-status` also updates the milestone status:

```powershell
python tools/vortex/CheckDocumentation.py
```

The exposure package starts at
[Exposure and LightBench](../../plan/vortex/exposure/README.md). The
[roadmap](../../ROADMAP.md) says what comes next.
[Capability boundaries](../../plan/vortex/capabilities.md) distinguish the
delivered baseline from future rendering families. Use the milestone index for
current validation details.

## The designs

These documents own the renderer's technical contracts. The
[milestones](../../plan/vortex/PLAN.md) have their delivery and results. What
was replaced is in [`replaced/`](replaced).

| Topic                                 | Design                                                                                               |
| ------------------------------------- | ---------------------------------------------------------------------------------------------------- |
| Base pass and GBuffer                 | [base-pass.md](base-pass.md)                                                                         |
| Camera-relative rendering             | [camera-relative-rendering.md](../proposals/camera-relative-rendering/README.md)                     |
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
| Skybox and static SkyLight            | [skybox-static-skylight.md](skybox-static-skylight.md)                                               |
| Temporal resolve (TSR)                | [temporal-resolve.md](../proposals/temporal-resolve/README.md)                                       |
| Translucency                          | [translucency.md](translucency.md)                                                                   |
| Virtual shadow maps                   | [virtual-shadow-maps.md](virtual-shadow-maps.md)                                                     |

The completed [substrate migration](../../plan/vortex/VTX-M01/implementation.md)
and [legacy retirement](../../plan/vortex/VTX-M07/migration.md) belong to their
milestone records.
