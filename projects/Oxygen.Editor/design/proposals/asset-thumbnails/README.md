# Asset thumbnails

- **Purpose:** Show what a material, a geometry, a texture or a scene looks
  like, wherever the editor lists it.
- **Status:** Proposed. It holds what was decided while ED-M08 was planned, and
  is not a complete design yet. Nothing is built:
  [ED-M08](../../../plan/ED-M08-runtime-parity-and-standalone-validation.md).
- **Reviewed:** Not yet

**Thumbnails are a derived local cache.** The production renderer draws them
offscreen; they are keyed by asset identity and content revision, stored in the
project's local cache, and never authored, cooked or required for browsing. The
default size is 256² at 100% scaling.

- **Native preview renderer.** Interop renders through Vortex into an offscreen
  target with a private preview scene: neutral studio lighting and sky, a
  material on a sphere, a geometry asset auto-framed at a three-quarter view, at
  256² scaled for DPI. Production readback returns BGRA8 pixels. At most one
  preview renders per frame alongside the viewports, cancellable, and nothing
  runs while idle.
- **Other kinds.** Textures render on a quad from cooked data; unimported images
  decode from source. Scene thumbnails are a downscaled capture of the focused
  pane when the scene is saved, with no extra render.
- **Thumbnail service.** Asynchronous and prioritized by visible items; keyed by
  asset identity and content revision; stored in the project's local cache
  folder, ignored by cooking and version control; invalidated by save, reimport
  and cook. Pending or failed items show the type glyph and never block
  browsing.
- **Consumers.** Content Browser tiles, rows and details pane; the Inspector's
  geometry and material pickers, replacing flat colour swatches; and the
  Material Editor preview, re-rendered after edits, replacing the CPU swatch
  ball.
