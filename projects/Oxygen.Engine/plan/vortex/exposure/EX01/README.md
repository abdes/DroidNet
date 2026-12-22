# EX01 — Exposure contracts

Status: `validated`

| Field     | Summary                                                     |
| --------- | ----------------------------------------------------------- |
| Outcome   | Exposure equations, units, layouts and numerical contracts. |
| Remaining | None in the recorded scope.                                 |
| Evidence  | [Validation record](validation.md)                          |

[Roadmap](../../PLAN.md) · [Design index](../../../../design/vortex/README.md)

## Delivery scope

- Update
  [PBR specification](../../../../design/vortex/physically-based-rendering.md)
  with equations, units, examples, numeric domain and the complete target
  behavior.
- Reconcile
  [physical-lighting roadmap](../../../../design/vortex/replaced/physical-lighting-roadmap.md),
  [panel design](../../../../design/vortex/post-process-panel-design.md), and
  repository-root
  [environment authoring](../../../../../Oxygen.Editor/design/scenes/environment-authoring.md).
- Expand
  [PostProcessService LLD](../../../../design/vortex/post-process-service.md)
  with the state layout, hybrid solve, lifecycle policies, masks/curve,
  numerical bootstrap and failure behavior in this plan. Include state and
  frame-sequence diagrams.
- Update [multiview](../../../../design/vortex/multi-view-composition.md),
  [InitViews](../../../../design/vortex/init-views.md),
  [shader contracts](../../../../design/vortex/shader-contracts.md),
  [scene textures](../../../../design/vortex/scene-textures.md), and
  environment/lighting LLDs for frame-pinned P, sharing and bootstrap format
  support.
- Fix the supported radiance envelope, operational FP32 bounds and validation
  error budgets against the compiler/format audit. Approve the GPU/asset layouts
  and exact list of dual-format HDR products. Document section 6's
  regularization and unit equations in the owning lighting LLD.
- Register this delivery order in PLAN/status. Create
  `design/vortex/lightbench.md` for experiments and instrument requirements.

**Gate:** public behavior is specified by sections 3-7, GPU/asset layouts have
owners, and every active HDR path appears in the domain migration checklist.

## Recorded qualification

| Slice | Status | Boundary | Evidence |
| ----- | ------ | -------- | -------- |

| 1 — Contracts | validated | Numeric domain, error budgets, layouts and HDR
inventory have designated owners. | [Contract checkpoint](validation.md) |

## Supporting records

- [validation](validation.md)
