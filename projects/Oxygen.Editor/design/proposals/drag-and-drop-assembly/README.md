# Assembling a scene by drag and drop

- **Purpose:** Put geometry, materials and models into a scene by dragging them
  from the Content Browser.
- **Status:** Proposed. It holds what was decided while ED-M08 was planned, and
  is not a complete design yet. Nothing is built:
  [ED-M08](../../../plan/ED-M08-runtime-parity-and-standalone-validation.md).
- **Reviewed:** Not yet

- **Geometry into the scene.** Dragging a geometry asset over the viewport shows
  a placement preview at the surface under the cursor (pick depth, falling back
  to the ground plane, with snapping) and drops a new node in one undo entry;
  Escape cancels. Dropping on a Scene Explorer row creates the node under,
  before or after that row.
- **Materials onto objects.** Dragging a material highlights the object and
  surface under the cursor and assigns that surface on drop, in one undo entry.
  Dropping on an Inspector surface assigns that surface.
- **Locate.** Inspector asset slots gain Locate, which reveals the asset in the
  Content Browser.
- **Models into the scene.** Dragging a model source or its scene output creates
  a model instance node
  ([scene composition §6](../../../../Oxygen.Engine/design/runtime/scene-composition.md#6-editor));
  the Scene Explorer shows the model's tree under it read-only, and a reimport
  refreshes open scenes.
