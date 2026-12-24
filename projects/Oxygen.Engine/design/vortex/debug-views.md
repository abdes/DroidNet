# Debug views

- **Purpose:** Which pictures the renderer can draw of its own work, what each
  one shows, and how it is drawn.
- **Status:** Built.
- **Reviewed:** 2026-12-24

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

A debug view replaces the picture of a view by one step on the way to it: the
roughness of the surfaces, the light of the sky alone, the number of lights that
each corner of the screen has to work through. It is drawn from the very data
that the lit picture is made from, with the same functions, in one pass over the
screen. There is one list of these views, and a view that is in it as possible
shows what its name says. They show opaque surfaces only.

## Why

The harbour at night has forty lamps. The quay is slow, and one corner of the
crane is blue although no blue lamp is near.

Is it slow because too many lamps reach the quay? Somebody has to see the number
of lamps for each part of the screen. Is the blue from the sky? Somebody has to
see the light of the sky without the lamps, and then what the renderer has
caught of the sky, because perhaps that is already too blue.

The finished picture answers none of this: everything is added up in it. And a
debug view that shows something else than its name says is worse than none.
Whoever looks for the blue in a picture "light of the sky", and finds it black,
looks for hours in the wrong place.

**Not in here:** who offers the views, and in which menu
([debug UI](../runtime/debug-ui.md#view-modes)), pictures of a view as files
([host](../runtime/host.md#pictures-of-a-view)), lines and markers drawn by
shaders ([diagnostics](diagnostics-service.md#12-gpu-debug-primitives)).

## What happens

| #   | Situation                                                | What the person sees                                                                                                                         |
| --- | -------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------- |
| V1  | They choose "Roughness"                                  | The roughness of each surface as gray, from black to white. It is the same at noon and at night                                              |
| V2  | They choose "Indirect Lighting" in the bright harbour    | The light of the sky alone, as bright as it is in the lit picture. The sides in shadow keep the colour they had there                        |
| V3  | They choose "Light Culling Heat Map"                     | Black where no lamp reaches, then green, yellow, and red from 16 lamps on. Blue where the renderer had no room and works through all of them |
| V4  | They choose "IBL Raw Sky"                                | The world as a mirror of what the sky light has caught, and behind it the same thing itself                                                  |
| V5  | The scene has no sky light, and they choose a sky view   | Magenta. This colour always means: what is to be shown does not exist                                                                        |
| V6  | They go back to "Lit"                                    | The picture as it was. The brightness does not have to settle again                                                                          |
| V7  | One view of a program shows depth, another the lit scene | Each has its own. They do not disturb each other                                                                                             |
| V8  | A program shades a view forward, and they choose a mode  | What the mode says, as in any other view                                                                                                     |
| V9  | Somebody adds a mode                                     | It is in the list, and with that in every menu and command. If it cannot be drawn yet, it is gray, and says why                              |

## The idea

**A debug view reads what the lit picture reads, with the functions the lit
picture uses, and only leaves out the rest.**

So it cannot show anything that the picture does not have. It needs no pass that
draws the world a second time, and no copy of the lighting that grows old beside
the real one.

```mermaid
flowchart LR
  subgraph made ["Made for every picture"]
    surfaces["Surfaces and depth<br/>(GBuffer)"]
    lights["Lights and light grid"]
    sky["Caught sky"]
  end
  list["List of modes"] --> choice{"What does<br/>the mode show?"}
  made --> choice
  choice -->|"a value"| value["One pass over the screen"]
  choice -->|"a part of the light"| part["The lighting passes,<br/>some left out"]
  choice -->|"the mesh itself"| mesh["The base pass,<br/>straight to the picture"]
```

## Terms

| Term           | What it is                                                                                                                                         |
| -------------- | -------------------------------------------------------------------------------------------------------------------------------------------------- |
| **Mode**       | One entry of the list. A view has none or exactly one                                                                                              |
| **Data mode**  | It shows a value or a code as a colour: roughness, depth, a cell of the grid. The colour is the message, so nothing may change it                  |
| **Light mode** | It shows a part of the light, in the units of the scene. It needs the exposure to be visible at all: a sunny quay is ten thousand times too bright |
| **Light grid** | The space before the camera, cut into cells of 64 × 64 pixels and 32 slices of depth. Each cell knows the lamps that reach it                      |
| **Caught sky** | What the sky light has recorded: a cube of pictures, a softened copy for each roughness, and a short formula for matt surfaces                     |

## Design

### Parts

| Part                                       | It decides                                                                              | It refuses to                                    |
| ------------------------------------------ | --------------------------------------------------------------------------------------- | ------------------------------------------------ |
| **List** (`ShaderDebugModeRegistry`)       | Names, family, how a mode is drawn, what it needs, whether it is a data or a light mode | Draw                                             |
| **Scene renderer**                         | Which passes run for the mode. It asks the list, and has no list of its own             | Know what a single mode means                    |
| **Debug view pass** (`BasePassDebugView`)  | The colour of each pixel for the modes that show a value                                | Light anything itself. It calls the lighting     |
| **Lighting and sky passes**                | Nothing new. They run, or they do not                                                   | Have a second version of themselves for the eyes |
| **Geometry view** (`BasePassGeometryView`) | What only the mesh knows: texture coordinates, tangents, edges                          | Write the GBuffer                                |
| **Exposure**                               | How bright the picture is: one for data modes, held for light modes                     | Measure a debug picture                          |

### Promises

- A mode that the list calls possible shows what its name says, in every view.
- Without a mode, nothing of this costs anything. The shaders of the lit picture
  contain no debug code.
- A mode changes nothing that remains when it is gone.
- Magenta means that what is to be shown is missing. No mode uses it for
  anything else, except the check of tangents, which has its own colours.

### The modes

**Data modes** show their colours as they are.

| Mode                                            | What it shows                                                                               |
| ----------------------------------------------- | ------------------------------------------------------------------------------------------- |
| Base Color, World Normals, Roughness, Metalness | The surface, as the lighting gets it                                                        |
| Scene Depth Raw, Scene Depth Linear             | The depth as it is stored, and as a distance                                                |
| Masked Alpha Coverage                           | Green where a masked material stays, red where it is cut, dark gray where nothing is masked |
| Texture Coordinates, Tangent Frame Check        | [What the GBuffer does not keep](#geometry-views)                                           |
| Directional Shadow Mask                         | White in the sun, black in its shadow. Magenta when the sun casts no shadow                 |
| Direct Light Gates                              | Red: not in shadow. Green: what the air lets through. Two suns are added                    |
| Direct BRDF Core                                | How the material answers the sun, without its strength and without shadow                   |
| Light Culling Heat Map                          | The number of lamps in the cell of this pixel                                               |
| Depth Slice                                     | The slice of the cell, in eight colours that repeat                                         |
| Cluster Index                                   | The cell itself: a colour of its own, light and dark in turns like a chessboard             |
| IBL Face Index                                  | The side of the cube that this surface mirrors, one colour for each, with a line every 1/8  |

**Light modes** show light, with the exposure of the lit picture.

| Mode              | What it shows                                                                                    |
| ----------------- | ------------------------------------------------------------------------------------------------ |
| Direct Lighting   | The light of all lamps and the sun, with shadows                                                 |
| Indirect Lighting | The light of the sky, on the materials                                                           |
| Direct + IBL      | Both. The lit picture without what glows by itself, without fog and without sky behind it        |
| IBL Raw Sky       | The caught sky, sharp, as a perfect mirror would show it. Behind the world the caught sky itself |
| IBL Irradiance    | The light of the sky on matt white surfaces: the formula alone, without a material               |
| IBL No BRDF LUT   | The softened sky that belongs to the roughness of the surface, before the material answers       |
| IBL Specular      | The same after the material has answered: the reflection as it is in the lit picture             |

The last four are one chain. Whoever goes through them from the top finds the
first step that is wrong: the recording, the matt formula, the softening, or the
material.

### Drawing a value

The debug view pass covers the screen once, after the base pass and in the place
of the lighting. For each pixel it reads the surface and the depth, and gives a
colour. Each mode is one branch, compiled as its own shader.

**It asks, and does not copy.** For the grid it uses the lookup that the shading
of transparent surfaces uses. For the sky it uses the functions of the
[indirect lighting](indirect-lighting-service.md), which give the matt part, the
softened sky and the reflection one by one. If the lighting changes, the view
changes with it.

**Where nothing is drawn**, there is no surface. The mode "IBL Raw Sky" shows
the caught sky there, and "IBL Face Index" the side of the cube. All others
leave it black.

**The numbers of the heat map are fixed.** Red is 16 lamps, whether the scene
has twenty or two hundred. Two pictures can be compared.

### Drawing a part of the light

The lighting itself runs, and the list says which of its terms: the sun, the
lamps, the light of the sky. What the surfaces emit is removed first. Sky, fog
and transparent surfaces do not run, because they would lie over what is to be
seen.

### Geometry views

Two modes and the wireframe draw the opaque and masked meshes straight to the
picture, without GBuffer, light, sky, fog or transparent surfaces:

- **Texture Coordinates:** U in red and V in green, wrapped, with a line every
  1/8, and blue where a coordinate lies outside [0, 1].
- **Tangent Frame Check:** the tangents of the mesh against those that follow
  from its texture coordinates. Green when both agree within 45 degrees, red
  when the tangent does not, blue when the bitangent does not, magenta when
  neither, gray where the texture coordinates have no direction.

Wireframe is no mode but a way to draw, with a setting of its own.

### Brightness

**A data mode has the exposure one, and no tone mapping.** A roughness of 0.5 is
the same gray in every scene, at noon and at night.

**A light mode holds the exposure of the lit picture**, with its tone mapping.
It is not measured again: the sky alone is dark, and an automatic exposure would
make it as bright as noon. So the parts can be compared with the whole (V2), and
the way back needs no time (V6).

Automatic exposure has traps, and each has one answer:

| What happens                                       | What the light mode does                                                                                                      |
| -------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------- |
| The view has never been lit                        | There is nothing to hold. It measures its own picture once, and holds that                                                    |
| The camera jumps from the sun into a cellar        | The jump asks for a new measurement. It waits until the view is lit again. Until then the old exposure stays, and is too dark |
| The eye was still getting used to the light        | It stops halfway, and goes on when the view is lit again                                                                      |
| The view borrows the exposure of another view      | It borrows it in a light mode too. So a [snapshot](../runtime/host.md#pictures-of-a-view) is as bright as the window          |
| The view keeps no state from one frame to the next | It can hold nothing, and measures each picture                                                                                |

With a fixed exposure there is no trap: it is the same with and without a mode.

Bloom and vignette are off in every mode. They would lay a glow or a shadow over
what is to be seen.

### Walk through: why is the crane blue?

```mermaid
sequenceDiagram
  participant person as Person
  participant view as View
  participant list as List
  participant renderer as Scene renderer
  person->>view: 1. "Indirect Lighting"
  view->>list: 2. what is it?
  list->>renderer: 3. light mode: sky only
  Note over renderer: 4. holds the exposure
  Note over renderer: 5. sky light on the surfaces,<br/>nothing else
  renderer-->>person: 6. the corner is blue
  person->>view: 7. "IBL Raw Sky"
  view->>list: 8. what is it?
  list->>renderer: 9. light mode: a value
  Note over renderer: 10. one pass reads<br/>the caught sky
  renderer-->>person: 11. half of it is blue
```

| Step   | What happens                                                            |
| ------ | ----------------------------------------------------------------------- |
| 1      | The person chooses a mode for the view                                  |
| 2, 3   | The list says what it is, and which passes it needs                     |
| 4      | The exposure stays where it was in the lit picture                      |
| 5      | The pass for the light of the sky runs. The passes for the lamps do not |
| 6      | The corner is as blue as before. So it is the sky, and not a lamp       |
| 7 to 9 | The next mode is a value: what the sky light has caught                 |
| 10     | One pass over the screen mirrors it on the crane                        |
| 11     | Half of the caught sky is blue. The recording is from this morning      |

**When it fails.** The scene has no sky light. Then step 6 is black, because the
sky gives no light, and step 11 is magenta: there is nothing caught. The person
knows at once which of the two it is.

## Decisions

| #    | Decision                                                   | Why                                                                                                                        | Rejected                                                                                                                                                    |
| ---- | ---------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------- |
| V-D1 | Values are drawn in one pass over the screen               | All that is needed is there after the base pass. One pass serves every material and every mesh                             | Draw the world again with a debug shader, as the renderer before Vortex did. It needs a variant for each kind of material, and a second pass over the world |
| V-D2 | A mode calls the functions of the lighting                 | What it shows is then what is in the picture                                                                               | Compute it for the mode alone. The old mode "IBL Specular" painted the sides of a cube and contained no reflection                                          |
| V-D3 | Every view with a mode is shaded deferred                  | The modes need the GBuffer. There is one way to draw each mode, and it is tested once                                      | A second, forward version of each mode. It would double the shaders for views that are looked at for a minute                                               |
| V-D4 | Light modes hold the exposure                              | The parts can be compared with the whole                                                                                   | Exposure one: white in the sun, black at night. Or measure again: the darkest part looks as bright as the rest                                              |
| V-D5 | The list alone knows what a mode needs                     | Two lists disagree sooner or later                                                                                         | Ask in each pass for the modes it knows                                                                                                                     |
| V-D6 | The heat map has a fixed scale                             | Two scenes, and two moments, can be compared                                                                               | The share of all lamps. With two lamps in the scene, everything they reach is red                                                                           |
| V-D7 | No mode for the difference between shaded and stored depth | One pass over the screen shades from the stored depth, so there is no difference. Forward shading tests against it exactly | Keep it from the renderer before Vortex, which drew each surface twice                                                                                      |

## Limits

- **Opaque and masked surfaces only.** Glass and smoke are not in any mode.
- **The heat map shows the grid at the depth of the opaque surface.** The lamps
  of the grid are worked through by transparent surfaces and by views that are
  shaded forward. Opaque surfaces in a deferred view draw each lamp by itself.
- **Without lamps there is no grid.** The heat map is black, and the views of
  slices and cells are magenta.
- **One mode at a time in a view.** Two are compared with two views.
- **A mode costs what its passes cost.** It is never slower than the lit
  picture, but it does not measure its cost either. For times there is the
  [GPU work summary](gpu-work-summary.md).

## Reference

**Adding a mode:** an entry in the list, a branch in the pass that draws it, an
entry in `EngineShaderCatalog.h` for the variant of the shader, and a test that
looks at the picture. The names are lower case with hyphens, and do not change:
commands and settings use them.

| File                                                       | What it has                                                       | Changes when                         |
| ---------------------------------------------------------- | ----------------------------------------------------------------- | ------------------------------------ |
| `Vortex/ShaderDebugMode.h`                                 | The number of each mode                                           | A mode is added or removed           |
| `Vortex/Diagnostics/ShaderDebugModeRegistry.*`             | The list                                                          | A mode, its name or its needs change |
| `Vortex/Diagnostics/ViewModeCatalog.*`                     | The list for menus: common modes first, then the others by family | What everybody needs changes         |
| `Graphics/Direct3D12/Shaders/EngineShaderCatalog.h`        | The variants of the shaders that are compiled                     | A shader or a variant changes        |
| `Shaders/Vortex/Stages/BasePass/BasePassDebugView.hlsl`    | The modes that show a value                                       | Such a mode changes                  |
| `Shaders/Vortex/Stages/BasePass/BasePassGeometryView.hlsl` | The geometry views                                                | Such a view changes                  |
| `Shaders/Vortex/Services/Diagnostics/DebugHelpers.hlsli`   | The colours of the heat map, the slices and the cells             | A colour changes                     |

**The sides of the cube** in "IBL Face Index". The cube has its own axes: +Y is
up, and +Z is forward.

| +X  | −X    | +Y   | −Y     | +Z   | −Z     |
| --- | ----- | ---- | ------ | ---- | ------ |
| Red | Green | Blue | Yellow | Cyan | Orange |
