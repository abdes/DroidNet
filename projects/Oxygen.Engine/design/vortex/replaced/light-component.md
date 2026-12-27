# Light component

- **Purpose:** The first sketch of a light on a scene node.
- **Status:** Replaced by [the light properties](../lighting-properties.md).
- **Reviewed:** Not yet

## Tasks

- [ ] Types: `DirectionalLight { direction_ws, color_rgb, intensity, enabled }`,
      `PointLight { position_ws, radius, color_rgb, intensity, enabled }`.

- [ ] Scene: `LightComponent` attachable to `SceneNode` (Directional or Point;
      Spot [d]). Defaults documented; units clarified (cd or unitless).

## Light Component

Defines light data attached to a SceneNode.

Types

- DirectionalLight
  - direction_ws: float3 (normalized)
  - color_rgb: float3 (linear)
  - intensity: float (unitless initially)
  - enabled: bool
- PointLight
  - position_ws: float3
  - radius: float (influence radius)
  - color_rgb: float3
  - intensity: float
  - enabled: bool
- SpotLight [deferred]

Defaults

- Directional: direction (0,-1,0), white color, intensity 1.0, enabled true
- Point: position (0,0,0), radius 5.0, white, intensity 1.0, enabled true

Integration

- Attached via `SceneNode::AddComponent(LightComponent)`.
- Extraction collects enabled lights per frame into Renderer.
- Do not mutate during extraction; treat data as read-only snapshots.

Notes

- Units are provisional; we’ll refine when tone mapping is in place.
- Layers/masks for filtering are deferred.
