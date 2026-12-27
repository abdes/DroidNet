# MultiView

Several views of one scene at once, in scenarios. Each scenario shows one thing
that views do together, and says on the screen what is right.

[Run it](#run-it) · [Scenarios](#scenarios) · [Look closer](#look-closer) ·
[Shadows of local lights](#shadows-of-local-lights) ·
[Fog on each path](#fog-on-each-path) · [Write a scenario](#write-a-scenario)

## Run it

From the engine's folder. This builds it, too:

```powershell
./tools/cli/oxyrun.ps1 oxygen-examples-multiview -BuildTree build-ninja -Config Release -- --scenario local-shadows
```

Without `--scenario`, it begins with `picture-in-picture`. The title of the
window has the name of the scenario. `--list-scenarios` lists all of them. The
**Scenarios** panel changes to another one while the example runs. This changes
the scene, too.

The panel is your guide. It says what the scenario shows, what you can try and
what is right then. It has the steps, the keys of the camera and the views, and
while it is open these keys work:

| Key                | What it does                             |
| ------------------ | ---------------------------------------- |
| Page Up, Page Down | Changes to another scenario              |
| Left, Right        | Holds the previous or the next step      |
| P                  | Holds this step, or lets the story go on |

## Scenarios

| Scenario             | What one sees                                                                                          |
| -------------------- | ------------------------------------------------------------------------------------------------------ |
| `picture-in-picture` | A small view over a large one                                                                          |
| `view-modes`         | One camera, drawn lit, as wires, as normals, and as the shadow of the sun                              |
| `view-from-view`     | A large view with the picture of a small one in its corner, both of the same frame                     |
| `offscreen`          | Two images that no view draws, a deferred and a forward one, in a scene with three directional lights  |
| `view-features`      | One camera, with everything and without some of it. Views that make no picture are black               |
| `own-exposure`       | Something happens to the exposure of the right view, and the left one does not change                  |
| `shared-exposure`    | The right view borrows the exposure of the left one, and goes on by itself when the left one goes away |
| `view-lifetime`      | A small view is drawn in another order, cut, hidden, and made anew. The large one does not change      |
| `sky-and-fog`        | Solid, shining, clear and masked shapes in clear air, in fog, and beside a patch of fog                |
| `fog-on-each-path`   | [Cards, half opaque and half translucent](#fog-on-each-path), that show whether each fog is drawn once |
| `local-shadows`      | [Ten booths](#shadows-of-local-lights) in which a light or a shape changes, and the shadow follows     |

The camera controls move the first view.

## Look closer

Some scenarios are stories, with steps that follow each other. The name of the
step is at the bottom.

| Command                     | What it does                                                                                         |
| --------------------------- | ---------------------------------------------------------------------------------------------------- |
| `multiview.scenario <name>` | Changes to another scenario                                                                          |
| `multiview.step <number>`   | Holds the story at a step, from 1. With 0 it goes on                                                 |
| `multiview.only <view>`     | Draws one view alone, with those that it reads from. An empty name draws all, and they are as before |

The panel, the console and a
[remote client](../../design/runtime/remote-control.md) all use these commands.
So a client can hold a step, and take pictures of a view alone and beside the
others with `host.snapshot`. It can also do what this example has no option for:
change the size of the window, the view mode, the exposure and every other
setting of the renderer. A view has the name of its scenario and its own, such
as `LocalShadows.Front`.

## Shadows of local lights

`local-shadows` has ten booths, each with one local light. Yellow lights are
point lights, and blue ones are spot lights. The dim light over all of them
casts no shadow, so each shadow has one reason. In all views, a shadow follows
its shape or its light in the same frame. It never flickers, lags, or stays
where nothing is.

| Booth                | What happens                                             | What is right                                                                          |
| -------------------- | -------------------------------------------------------- | -------------------------------------------------------------------------------------- |
| 1 Nothing moves      | Nothing                                                  | The shadow stands still                                                                |
| 2 Leaves the light   | The crate leaves the range of its light and comes back   | Nothing is left when it has gone                                                       |
| 3 Turns              | The crate turns on the spot                              | The shadow turns with it                                                               |
| 4 Light moves        | The light circles over the crate                         | The shadow gets longer and shorter                                                     |
| 5 Moves in the dark  | The light goes out, and the crate goes to a new corner   | When the light is back, there is no shadow at the old corner                           |
| 6 and 7 Jumps        | One crate jumps between two lights every 2 s             | The shadow goes and comes with it                                                      |
| 8 LOD of the view    | The shape is a sphere near by, and a cube from far       | Each view shows the shadow of what it shows: round ones, and that of a cube in the far |
| 9 Casts now and then | The crate stays, but casts a shadow only every other 2 s | Only the shadow goes                                                                   |
| 10 Vertices move     | The node rests, and the material moves its vertices      | The shadow goes with what is drawn                                                     |

The front and the back view are equally far away, and can share shadow maps. The
far one has smaller maps of its own. It is away for 2 s in every 12 s, and its
shadows are right at once when it is back.

## Fog on each path

Haze, height fog, volumetric fog and local fog are drawn by different parts of
the renderer, and at different places for deferred, forward and translucent
surfaces. So it is easy to draw one twice, or not at all.

`fog-on-each-path` has cards at 5 m, 35 m and 2 km. The left half of each card
is opaque and the right half is translucent. The left view is deferred and the
right one is forward. The cards shine by themselves, so no light tells the
halves apart. In each step, with one kind of fog and at last with all of them,
**no card has a seam, and the two views look the same**.

Today, the cards do have a seam: translucent surfaces get the haze of the
atmosphere, but no height fog, no volumetric fog and no local fog
([VX-TRANS-01](../../ROADMAP.md#vx-trans-01)).

## Write a scenario

A scenario is one class in a pair of files in `Scenarios/`. It has all that it
needs: the scene, the cameras, the views, what happens, what is written over it,
and what a person can try. To add one, derive from [`Scenario`](Scenario.h), and
put the class into the list in [`ScenarioCatalog.cpp`](ScenarioCatalog.cpp).
`MainModule` knows none of them.

These help:

| File          | What it does                                                                                                             |
| ------------- | ------------------------------------------------------------------------------------------------------------------------ |
| `SampleScene` | Four shapes on the ground in daylight, with a spot light and a point light                                               |
| `Weather`     | Sun and sky, and each kind of fog                                                                                        |
| `Shapes`      | Shapes and plain materials                                                                                               |
| `Cameras`     | Cameras, and where a place is on the screen                                                                              |
| `Panes`       | Divides the window, with a gap, a frame and a title for each view                                                        |
| `Exposures`   | Fixed exposure. The automatic one is only for scenarios that are about it, and settles at once unless one is to watch it |
| `Story`       | Named steps that last some seconds. What a step shows depends on no step before                                          |

A title says what is right, not only what it is. A picture that somebody has to
explain is no proof.
