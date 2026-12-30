# Vortex renderer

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

- [Architecture](architecture.md)
- [Atmosphere and fog](environment-service.md)
- [Base pass and GBuffer](base-pass.md)
- [Bindless rendering](bindless-rendering.md)
- [Bindless resources](bindless-resources.md)
- [Captured-sky IBL](captured-sky-ibl.md)
- [Conventional shadow sharing](conventional-shadow-sharing.md)
- [Cubemap processing](cubemap-processing.md)
- [Debug views](debug-views.md)
- [Deferred lighting](deferred-lighting.md)
- [Depth prepass](depth-prepass.md)
- [Diagnostics](diagnostics-service.md)
- [Editor rendering extension](editor-rendering.md)
- [Effects of one object](object-effects/README.md)
- [Exposure model and integration](exposure.md)
- [GPU scene](gpu-scene/README.md)
- [GPU work summary](gpu-work-summary.md)
- [Hierarchical depth](hzb.md)
- [Indirect lighting](indirect-lighting-service.md)
- [Light properties and ingress](lighting-properties.md)
- [Lighting GPU ABI](lighting-gpu-abi.md)
- [Lighting model and capacity decisions](lighting-decisions.md)
- [Lighting service](lighting-service.md)
- [Local-light shadows](shadow-local-lights.md)
- [Managed resource/view construction](../../src/Oxygen/Graphics/Common/README.md#managed-resources-and-views)
- [Multi-view composition](multi-view-composition.md)
- [Nexus slot retirement](../../src/Oxygen/Nexus/Docs/slot-retirement.md)
- [Occlusion](occlusion.md)
- [Offscreen rendering](offscreen-rendering.md)
- [Physically based rendering](physically-based-rendering.md)
- [Placement of files](file-placement.md)
- [Point-shadow filtering](point-shadow-filtering.md)
- [Post-processing runtime](post-process-service.md)
- [Renderer GPU feedback](gpu-feedback.md)
- [Renderer upload](upload.md)
- [Requirements](requirements.md)
- [Runtime motion producers](runtime-motion-producers.md)

- [Scene renderer](scene-renderer-shell.md)
- [Scene textures and resource lifetime](scene-textures.md)
- [Shader contracts](shader-contracts.md)
- [Shadow memory](shadow-memory.md)
- [Shadow service](shadow-service.md)
- [Skybox and static SkyLight](skybox-static-skylight.md)
- [Stages and services](stages-and-services.md)
- [Translucency](translucency.md)
- [View initialization](init-views.md)
