# VX-VIS-01: what is seen and what gives light

- **Purpose:** Deliver
  [hidden objects in a view](../design/vortex/editor-rendering.md#6-editor-representation-mask)
  and
  [light by resolved visibility](../design/vortex/editor-rendering.md#2-scene-flags-light-contribution-and-mutation).
- **Status:** Active. The code of S1 is in the engine, its tests are not
  complete. The branch of the rest is not decided yet.
- **Reviewed:** Not yet

At the end, a light that is shown gives light even when its parent is hidden,
and a view can be told not to draw some nodes. Today the first is in the code,
tested for directional lights only. Hiding an object in the editor's viewport
saves the choice and draws the object all the same.

## Not included

- The editor's side of hiding: the command, the port and the eye. They are items
  35 to 37 of
  [ED-M09](../../Oxygen.Editor/plan/ED-M09-v01-gaps-and-blocking-issues.md), and
  need S2.

## Slices

Both change how a scene is prepared for a frame, so they come in this order:
lights first read the visibility that each node resolves, then the hidden set
skips whole branches. Each change is then tested against the final rules. The
slicing is final.

| Slice             | Result                                            | Needs | Size      | State       | Proof |
| ----------------- | ------------------------------------------------- | ----- | --------- | ----------- | ----- |
| S1                | A shown light works under a hidden parent         | -     | Not sized | In progress | -     |
| S2                | A view does not draw the nodes it is told to hide | S1    | Not sized | Not started | -     |
| Full verification | Once, for the whole feature                       | S2    | -         | Not started | -     |

## S1: light by resolved visibility

`DirectionalLightResolver` and `SceneRenderer::BuildFrameLightSelection` walk
the scene with `VisibleFilter`, which skips a hidden node and still visits its
children, so each light counts by its own resolved visibility. One test shows
it, `DirectionalLightResolverTest.LocallyShownChildSurvivesHiddenParent`. A
light that inherits is tested in `EnvironmentLightingService_test.cpp`,
directional too. What is left is the tests for point and spot lights.

**Done when:**

- A light set to Shown under a Hidden parent lights the scene, for directional,
  point and spot lights.
- A light that inherits from a hidden parent gives none.
- Native tests cover both.

## S2: hidden nodes of a view

- The view gets a set of hidden root nodes with a revision, through
  `ScenePrepContext`. Before you add it, read `Vortex/Upload` and `Nexus`: one
  of them may already publish versioned data.
- `ScenePrepPipeline::PrepareView` skips these nodes and everything below them.
  They give the view no geometry, no depth and no cast shadow.
- It affects the views it is given to and no others. It has nothing to do with
  the lock or with the visibility of the node in the game.

**Done when:**

- A hidden mesh has no draw and casts no shadow in the view, and is drawn in a
  view without the set. A native test shows it.
