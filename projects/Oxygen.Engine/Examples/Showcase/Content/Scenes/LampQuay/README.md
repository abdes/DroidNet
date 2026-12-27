# Lamp quay

`LampQuay.scene.json` is a quay at night, in metres (X east, Y north, Z up). 144
lamps cast shadows on still crates, and one crate circles each lamp.

It is there to watch and to measure the shadow maps of lamps: in every frame,
something moves in the range of each lamp, so all 144 maps have to be kept up to
date, on each side that something touches.

## Regenerate

`Tools/Generators/generate_lamp_quay.py` (in the examples project) writes the
scene, its geometries and materials, and the import manifest. Edit it, never the
generated JSON, then run from `projects/Oxygen.Engine`:

```powershell
python Examples/Showcase/Tools/Generators/generate_lamp_quay.py
```

## Run

From `projects/Oxygen.Engine`, as in the [content workflow](../../../README.md):

```powershell
Examples/RenderScene/Tools/cook LampQuay
Examples/RenderScene/Tools/play LampQuay
```

The menu **Stats**, **GPU Work** shows the time under "Shadow maps of lamps".
