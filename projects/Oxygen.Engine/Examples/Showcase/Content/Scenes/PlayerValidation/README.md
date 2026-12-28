# Player validation

`PlayerValidation.scene.json` is the reference for checks of the player and its
remote control. One scene has all that such a check needs, so each check looks
at the same picture.

Two pictures of it can be compared to the pixel:

- The exposure is fixed.
- Nothing moves by itself, once the crate has landed.
- Whoever compares switches the grid of the view off:
  `--cvar host.show.grid=false`.
- The fog is a little different in each frame, unless
  `vtx.volumetric_fog.jitter` and `vtx.volumetric_fog.temporal_reprojection` are
  `false`.

## What is in it

| Part                     | What it is for                                                                                                                            |
| ------------------------ | ----------------------------------------------------------------------------------------------------------------------------------------- |
| Two cameras              | `C` goes from one to the other                                                                                                            |
| A menu                   | `Tab` opens and closes it. While it is open, `C` does nothing. Nothing uses its input context before, so it must stay loaded until then   |
| The cube that turns      | `T` starts and stops it. It turns by the same angle in each frame, and 120 frames are one round: the picture is then the one from before  |
| The blue cube            | Follows the mouse while the right button is held, 1 cm for each pixel. The wheel changes its size. The way back leads to the same picture |
| The crate                | A body that falls on the floor when the scene starts: the physics of the scene runs                                                       |
| The chest                | A model. Played on its own, it is refused: a model is no scene to play                                                                    |
| The lamp                 | A local light with a shadow, for the view modes that show such lights                                                                     |
| The glass cube           | Something translucent                                                                                                                     |
| Fog, and a cloud of mist | Something for each show flag of the view to take away                                                                                     |
| The script               | Logs one line for each key, button and movement, which begins with `[validation]`                                                         |

## Run

From `projects/Oxygen.Engine`, as in the [content workflow](../../../README.md):

```powershell
Examples/RenderScene/Tools/cook PlayerValidation
Examples/RenderScene/Tools/play PlayerValidation
```
