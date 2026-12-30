# Effects of one object

- **Purpose:** How a script makes one thing stand out from others that are made
  of the same materials.
- **Status:** Built.
- **Reviewed:** Not yet

[Why](#why) · [What happens](#what-happens) · [Today](#today) ·
[The idea](#the-idea) · [Terms](#terms) · [Design](#design) ·
[Decisions](#decisions) · [Limits](#limits) · [Proof](#proof) ·
[Reference](#reference)

A game shows with five effects that one thing is meant and not the others: a
tint, a glow, an opacity, an outline and a silhouette. A script sets them on a
thing as it sets its material, and all others that wear the same material stay
as they are. The effects lie on top of what the author has made, so nothing of
it is lost and nothing has to be put back. What dissolves shows a fine pattern
when it stays half dissolved, until the renderer blends several frames.

## Why

A lighthouse is attacked by forty bots. They are copies of one model and wear
the same three materials. A cannonball hits one of them, and the player has to
see which: it flashes. The next one is frozen, and is bluish for some seconds.
One that is beaten fades away. And when the player moves the mouse over a tower,
it gets a line around it, so that they know what a click will do. When a giant
comes, they have to know where he is, also while he walks behind the lighthouse.

With another material for the bot, this is not to be had. A flash would take
away all three materials and put them back afterwards. Its author would have to
make a white material for it, and a bluish one of each of the three. A fade
would need one material for each step.

This is about what a script does while the game runs. Not in scope are:

- effects that a scene has from the start. A thing that always looks different
  gets
  [another material](../../scripting/scene-scripting-api.md#what-a-node-shows);
- how they change over time. A script counts itself, until it has
  [SR-06](../../../ROADMAP.md#sr-06);
- what is under the mouse: [RT-08](../../../ROADMAP.md#rt-08);
- effects that somebody programs for their own materials.

## What happens

The [mockup](mockups/object-effects.html) shows each of them. Open it in a
browser, and try the buttons under "In a game".

| #   | Situation                                      | What the script does                      | What the player sees                                                                           |
| --- | ---------------------------------------------- | ----------------------------------------- | ---------------------------------------------------------------------------------------------- |
| E1  | A bot is hit                                   | `glow` white, less in each frame, black   | It flashes. The others do not                                                                  |
| E2  | A bot is frozen                                | `tint` blue, and white when it thaws      | All its colours are bluish, and its pattern and its shine stay                                 |
| E3  | A bot is beaten                                | `opacity` from 1 to 0, then it is removed | It dissolves within a second, and its shadow with it                                           |
| E4  | The mouse is over a tower                      | `outline` green, `nil` when it is not     | One line around the whole tower, and none inside it                                            |
| E5  | The tower stands behind the lighthouse         | The same                                  | The line is dimmed where the lighthouse is in front                                            |
| E6  | A giant walks behind the lighthouse            | `silhouette` red, once                    | What the lighthouse hides of him is a flat red shape. In the open, he looks as always          |
| E7  | A frozen bot is hit                            | Both                                      | It is bluish, and flashes                                                                      |
| E8  | A script puts another material on a tinted bot | `material`                                | The new material, with the same tint                                                           |
| E9  | Only the shell of a bot shall glow             | `surfaces(shell).glow`                    | The shell glows, and the eyes and joints do not                                                |
| E10 | A ghost of a tower stays at 40%                | `opacity` 0.4                             | It is clearly half there, with a fine pattern. [Without the pattern](#limits) comes later      |
| E11 | A window fades out                             | `opacity` from 1 to 0                     | It gets clearer without a pattern, since glass is transparent already                          |
| E12 | Two outlined towers stand side by side         | Two colours                               | Each has its own. With the same colour, one line goes around both                              |
| E13 | A person marks a node with a tool meanwhile    | -                                         | The line of the tool, as long as it is marked                                                  |
| E14 | A script sets an opacity of 2, or a tint of -1 | -                                         | The script stops, and is told which values are right                                           |
| E15 | A script wants the 256th colour in one picture | -                                         | That thing gets no line. The log says so once                                                  |
| E16 | A script copies a frozen bot                   | `scene:copy`                              | The copy is frozen too, as it wears the same materials                                         |
| E17 | A rogue goes invisible                         | `opacity` 0.2, and `casts_shadows` false  | They are hardly seen, and no shadow gives them away. Without the second line, a faint one does |

## Today

What the effects stand on:

- **A surface of a node can wear another material,** be hidden, or throw no
  shadow
  ([`RenderableComponent`](../../../src/Oxygen/Scene/Detail/RenderableComponent.h)).
  A surface is the same in every level of detail. Scripts have it as
  [`surfaces()`](../../../src/Oxygen/Scripting/Api/Scene/Surfaces.h).
- **The renderer writes again only what changed.** Each shape has a number that
  goes up when its look changes. Then
  [all rows of its draws](../gpu-scene/handling-changes.md#finding-what-changed)
  are made anew, and its shadow is drawn again. This is right for another
  material, and too much for a glow that changes in each frame.
- **One place in the shaders makes the colour and the glow of a surface** out of
  the values and textures of its material
  ([`ApplyMaterialConstants`](../../../src/Oxygen/Graphics/Direct3D12/Shaders/Vortex/Materials/ForwardMaterialEval.hlsli)).
  What is opaque and what is transparent both use it.
- **Every pass can leave out pixels** of a material with holes, such as leaves:
  depth, colour, shadow, outline and picking
  ([`MaskedAlphaTest`](../../../src/Oxygen/Graphics/Direct3D12/Shaders/Vortex/Shared/MaskedAlphaTest.hlsli)).
  Its draws have a pipeline of their own.
- **A tool names nodes to be outlined** in a view, with colours of its own
  ([`ViewOutline`](../../../src/Oxygen/Vortex/Types/ViewOutline.h)).

## The idea

**An effect is a value that lies on top of what the author has made, and each
has a value that changes nothing.** So a script never takes anything away, and
never has to know how it was before.

- An effect of a surface works on the _result_ of its material. So it works with
  every material, and stays when the material is another one.
- An outline and a silhouette are not of a surface. They are of the whole thing
  in the finished picture, so they belong to the node.
- What changes in each frame is a small record of its own, beside the material
  and the draws. Nothing else is touched.

```mermaid
flowchart LR
  material[("Material<br/>shared by all")] --> surface["Colour and glow<br/>of the surface"]
  effect[("Effect<br/>of this one")] -->|tint, glow| surface
  surface --> picture["Picture"]
  effect -->|opacity| pixels["Which pixels<br/>are left"]
  pixels --> picture
  node[("Outline, silhouette<br/>of this node")] --> line["Line and shape over<br/>the finished picture"]
  picture --> line
```

## Terms

- **Effect**: a tint, a glow, an opacity, an outline or a silhouette.
- **Neutral**: the value of an effect that changes nothing: a white tint, a
  black glow, an opacity of 1, no outline and no silhouette. Everything starts
  with it.
- **To dissolve**: to lose single pixels, more and more, in a fine pattern. What
  is left looks as before.
- **Outline**: a line around a thing, dimmed where something else is in front.
- **Silhouette**: the flat shape of what something else hides of a thing.
  Nothing is seen of it in the open.

## Design

### Parts

| Part                                                                                               | Module      | It decides                                                    | It refuses to                         |
| -------------------------------------------------------------------------------------------------- | ----------- | ------------------------------------------------------------- | ------------------------------------- |
| [Effect of a surface](../../../src/Oxygen/Scene/Types/SurfaceEffect.h)                             | `Scene`     | Which values make sense, and which change nothing             | Know what is drawn with it            |
| [Shape](../../../src/Oxygen/Scene/Detail/RenderableComponent.h)                                    | `Scene`     | Which effect each surface has, and when it changed            | Mix it with the material              |
| [Highlight](../../../src/Oxygen/Scene/HighlightComponent.h) of a node                              | `Scene`     | Which nodes have an outline or a silhouette                   | Know views, or what is below the node |
| [Script API](#for-scripts)                                                                         | `Scripting` | How a script says it                                          | Remember what was there before        |
| [`DrawRows`](../../../src/Oxygen/Vortex/ScenePrep/DrawRows.h)                                      | `Vortex`    | Where the effect of a draw is on the GPU                      | Change what a draw or a material is   |
| [Shaders](../../../src/Oxygen/Graphics/Direct3D12/Shaders/Vortex/Contracts/Draw/DrawEffects.hlsli) | `Graphics`  | What an effect does to a pixel                                | Ask which material it is              |
| [`CollectHighlights`](../../../src/Oxygen/Vortex/Internal/Highlights.h)                            | `Vortex`    | What belongs to a node with a highlight, and who wins         | Draw                                  |
| [`HighlightPass`](../../../src/Oxygen/Vortex/Passes/HighlightPass.h)                               | `Vortex`    | Which line or shape is seen at a pixel, when several could be | Choose nodes                          |

What they promise:

- A neutral effect costs nothing: such a surface has no record.
- What sets an effect of one thing changes no other, whatever they share.
- An effect that a script sets in gameplay is seen in the same frame.
- A thing that is outlined or picked keeps its whole shape, however much of it
  is dissolved.

### For scripts

```lua
local RED, GREEN, WHITE = vector.create(1, 0.15, 0.1), vector.create(0.2, 1, 0.3), vector.one

function Bot:on_gameplay(dt)
  self.flash = math.max(0, self.flash - dt / 0.18)
  self.node:surfaces().glow = WHITE * 2 * self.flash
end

function Game:point_at(tower)
  if self.pointed then
    self.pointed.outline = nil
  end
  self.pointed = tower
  if tower then
    tower.outline = if self:can_pay(tower) then GREEN else RED
  end
end

function Game:send_giant(giant)
  giant.silhouette = RED
end
```

| Field        | Of                 | It is                                               | Neutral | Values                                      |
| ------------ | ------------------ | --------------------------------------------------- | ------- | ------------------------------------------- |
| `tint`       | Surface, selection | What its colour is multiplied with                  | White   | Each part from 0 to 1                       |
| `glow`       | Surface, selection | Light that it gives off in addition to its material | Black   | Each part 0 or more, as strong as one likes |
| `opacity`    | Surface, selection | How much of it is there                             | 1       | From 0 to 1                                 |
| `outline`    | Node               | The colour of the line around it and all below it   | `nil`   | Each part from 0 to 1, or `nil`             |
| `silhouette` | Node               | The colour of the shape of what is hidden of it     | `nil`   | Each part from 0 to 1, or `nil`             |

- **They follow the rules that are there.** A selection only sets, and a single
  surface can also be read, as for
  [`material`](../../scripting/scene-scripting-api.md#what-a-node-shows). `nil`
  is a mistake for the effects of a surface, since each has a neutral value.
  They are allowed where a node may be changed.
- **`outline` and `silhouette` are `nil` when nothing is set on this node.**
  Then it belongs to the thing above it, if that has one. So one line goes
  around a tower with its roof and its flag. A flag with a colour of its own has
  its own line.
- **A tint makes darker.** To multiply red with a turquoise shell gives brown.
  To flash or to be lit up is a glow.
- **At an opacity of 0, nothing is drawn** and there is no shadow. The thing is
  still there: it moves, collides and can be picked. To hide it is `visible`.

### One record for each

The scene keeps the effects of each surface beside its other overrides, and
counts their changes with a number of its own, not with the one of the look.
Scene preparation compares it as
[all others](../gpu-scene/handling-changes.md#the-idea), and writes one record
for each draw whose surface has an effect that is not neutral. The row of a draw
names its record, or none.

| What changed                           | What is written                                                                    | Shadow                                                               |
| -------------------------------------- | ---------------------------------------------------------------------------------- | -------------------------------------------------------------------- |
| A tint or a glow                       | The record                                                                         | Stays                                                                |
| An opacity                             | The record                                                                         | Drawn again when it reaches the next of [nine steps](#in-the-shadow) |
| The first effect, or the last one gone | The row of the draw too, since it names a record now, or none                      | Drawn again, once                                                    |
| The opacity leaves 1, or comes back    | The row of the draw, which goes to the pipeline that can leave out pixels, or back | Drawn again                                                          |

So a bot that glows a little less in each frame costs 32 bytes for each of its
draws, and nothing else.

### On the surface

1. The shader makes the surface out of the material, as today.
2. **Tint:** its colour is multiplied.
3. **Glow:** it is added to the light that the material gives off. It is in the
   units of a material's own glow, so [bloom](../post-process-service.md) takes
   it as well. It does not shine on other things.
4. **Opacity**, of what is transparent already: its alpha is multiplied.
5. **Opacity**, of what is not: it dissolves.

**To dissolve,** each pixel has a threshold, from a pattern of 8 by 8 pixels
with 64 steps. Where the opacity is not above it, the pixel is left out, in
depth and colour alike. So what is behind is drawn there with its own light and
shadow, and nothing has to be sorted.

- **The pattern is the same for everything.** A pixel that leaves out the shell
  of a bot leaves out its inner parts as well, so one sees what is behind the
  bot, and not its joints. The price is that of two things which dissolve one
  behind the other, only the nearer is seen.
- **The outline and picking leave out only the holes of the material**, and not
  the pattern. Otherwise each hole of it would get a line around it.
- **What is hidden by something that dissolves** is drawn, since a depth with
  holes [hides nothing behind them](../occlusion.md).

### In the shadow

A shadow map keeps one depth for each texel, so a caster is in a texel or it is
not. What dissolves leaves out texels, and the filter that reads the map makes a
lighter shadow of the rest. For that, **the pattern of a shadow map is 3 by 3
texels**, and not the one of the picture.

The filters of the
[sun and of spot lights](../../../src/Oxygen/Graphics/Direct3D12/Shaders/Vortex/Services/Shadows/DirectionalShadowCommon.hlsli)
take the mean of 3 by 3 texels. Wherever they look, they see each of the nine
thresholds once. So the inside of such a shadow has one even grey, and no
pattern that could swim when the caster moves. The filter of a
[point light](../../../src/Oxygen/Graphics/Direct3D12/Shaders/Vortex/Services/Shadows/PointShadowFiltering.hlsli)
looks at places on a disk, and a little of the pattern is left.

This is how much two places inside one shadow can differ, at the worst opacity.
It is computed from the filters in the shaders; 1 is the whole way from light to
shadow:

| Pattern of the shadow map | Sun  | Spot light | Point light, 29 samples | Point light, 5 samples |
| ------------------------- | ---- | ---------- | ----------------------- | ---------------------- |
| **3 by 3**                | 0.00 | 0.00       | 0.11                    | 0.60                   |
| 4 by 4                    | 0.33 | 0.33       | 0.09                    | 0.46                   |
| 8 by 8                    | 0.44 | 0.44       | 0.11                    | 0.46                   |

- **A shadow fades in nine steps.** Between two steps, its map would not change.
  So a changed opacity is told to the shadows only when it reaches the next
  step, and what stands still has its shadow drawn nine times in a whole fade.
- **Whether something throws a shadow at all is another question.** A script
  answers it with `casts_shadows`, which is there. What fades takes its shadow
  along. For somebody who hides, the shadow is a rule of the game (E17).
- **Contact shadows** are found in the depth of the picture, so they have the
  pattern of the picture.

### Around the whole

Before a view is drawn, the nodes of its scene that have an outline or a
silhouette are collected, with all below them. A node belongs to the nearest one
above it that has one, itself included, for each of the two by itself. The lines
that the program of the view names win over them: what a person does with a tool
comes first (E13).

The pass has two steps:

1. It draws the shapes into a mask. For each pixel it says, for outlines and for
   silhouettes by itself, _which one_ is there, as a number from 1 to 255, and
   whether the shape is hidden. The nearest shape wins, among those of its kind.
2. It goes over the finished picture. A pixel beside an outlined shape takes the
   line of the nearest pixel in the mask, dimmed when the shape is hidden there.
   Otherwise a pixel in a hidden shape takes its silhouette, through which the
   obstacle is still seen.

Outlines and silhouettes do not disturb each other in the mask. So a giant is
seen through a tower that has a line, as through any other.

A number stands for a colour, and for how wide and how dim the line is. Things
with the same one get one line around both when they touch (E12). A picture with
more than 255 different ones leaves out the rest, and the log says so once
(E15).

### Walk through: a bot is hit and beaten

```mermaid
sequenceDiagram
  participant script as Bot's script
  participant scene as Scene
  participant prep as Scene preparation
  participant gpu as GPU
  script->>scene: 1. glow = white * 2
  scene->>prep: 2. its effects have a new number
  prep->>gpu: 3. its records, and its rows name them
  Note over gpu: 4. it flashes
  script->>scene: 5. glow a little less, each frame
  prep->>gpu: 6. only the records
  script->>scene: 7. opacity 0.98
  prep->>gpu: 8. records, rows in the other pipeline, shadow
  Note over gpu: 9. it dissolves, its shadow too
  script->>scene: 10. removed at 0
```

The other thirty-nine bots wear the same materials. Their rows name no record,
so nothing of this reaches them.

**When it goes wrong (E14).** The script counts too far and sets an opacity of
-0.01. It stops there, and is told `Surface.opacity: must be from 0 to 1`. The
bot stays as it was in the frame before. `math.max(0, …)` is what its author
forgot.

## Decisions

| #   | Decision                                                             | Why                                                                                                    | Rejected                                                                                                                                                  |
| --- | -------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------ | --------------------------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | Five effects with fixed meanings                                     | They are what most games need, and work with every material                                            | Free numbers that an author's shader reads. It needs materials that can be programmed, and is much for a flash                                            |
| D2  | An effect lies on top, and has a neutral value                       | Nothing is taken away, so nobody has to remember it                                                    | A copy of the material with other values. This is what scripts do today                                                                                   |
| D3  | An outline and a silhouette are of the node, the others of a surface | They are of the whole thing. A tint can be for the shell alone                                         | All of the node: the shell alone cannot glow. All of a surface: a line around each part                                                                   |
| D4  | An opacity dissolves                                                 | Light, shadow and order stay right, and it is cheap                                                    | Real transparency: the object is drawn in another pass and lit in another way, its inner parts show through, and it has to be sorted                      |
| D5  | The shadow dissolves too                                             | A full shadow under something that is nearly gone looks wrong                                          | It stays until the end. That saves drawing it again, for about a second                                                                                   |
| D6  | One pattern for everything                                           | Inner parts do not show through                                                                        | One for each object: two that dissolve behind each other are both seen, but each shows its inner parts                                                    |
| D7  | Effects are not stored in scenes                                     | They are moments in a game. What always looks different has a material                                 | Three more overrides for a surface. The [format](../../../src/Oxygen/Data/PakFormat_world.h) has room for them, so they can come when somebody needs them |
| D8  | An outline has any colour, and a picture 255 lines                   | The mask keeps one byte for each pixel. Nobody can tell more apart                                     | A colour for each pixel: four times the memory, for nothing that is seen                                                                                  |
| D9  | An own number for changes of effects                                 | A glow changes in each frame, and must not draw a shadow again                                         | The one of the look, which is there. Forty glowing bots would have their shadows drawn in each frame                                                      |
| D10 | A silhouette is an effect of its own                                 | A giant looks as always in the open, and is seen when he is hidden. A line would mark him all the time | An option of the outline for what is hidden of it. Two things in one, and a word that has to be explained                                                 |
| D11 | The pattern of a shadow map is as large as the filter that reads it  | The shadow of the sun and of spot lights is even, and does not swim. It is drawn again only nine times | The pattern of the picture. It has 64 steps, and is seen in the shadow. A wider filter for it: all shadows would get softer and cost more                 |
| D12 | A shadow follows the opacity, and `casts_shadows` turns it off       | Fading and hiding are different. Other engines leave it to the author as well                          | Never a shadow for what is not whole: it would vanish at once when a fade begins. An effect of its own for the shadow: there is a field for it            |
| D13 | A record of a draw, and not of a surface                             | A draw is what a shader knows. The row of a draw finds it with one number, for which it has room       | One for each surface. Shaders would need one more step to find it, for a few bytes less                                                                   |
| D14 | The highlights of a scene and those of a view are two things         | A scene is what the game wants, and all views show it. A view is what one person looks at              | One list for both. Each program that shows views would have to collect what is in the scene                                                               |

## Limits

- **The pattern can be seen** at 1080p when something stays half dissolved
  (E10). In a fade it is hardly noticed. It goes when the renderer blends
  several frames
  ([temporal resolve](../../proposals/temporal-resolve/README.md)), which then
  moves the pattern in each frame. A ghost that stays can have a transparent
  material until then.
- **A thousand things that change in each frame** write 32 KB for each thousand
  draws, in one go. What does not change costs nothing, however many there are.
- **A fade draws the shadow again at each of its nine steps,** and so what else
  throws a shadow into the same part of a map. What moves has its shadow drawn
  in each frame anyway.
- **The shadow of a point light stays grainy** while something is half
  dissolved. With the 29 samples of the high settings, this is slight. With the
  [one or five](../shadow-service.md) of the lower ones, it is clearly seen.
- **A line is at most three pixels wide**, and the same for all. Around a wider
  one, the pass would have to look at far more pixels.
- **A giant behind another giant** is not seen through him: the nearest one
  counts, and he is in the open.
- **A glow lights nothing.** A lamp needs a light too.
- **Only what has a geometry has effects.** Decals, fog and lights do not.

## Proof

| #        | Given, when, then                                                                                                                                                                                                                             | How                        |
| -------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------- |
| E1       | Two cubes with one material. One gets a glow. Its pixels are brighter by the glow, and those of the other are as before                                                                                                                       | GPU test                   |
| E2       | A white and a grey surface with a blue tint. Their colours are the product                                                                                                                                                                    | GPU test                   |
| E3       | A cube in front of a wall, at 0.25, 0.5 and 0.75. This part of its pixels is left, within 1/64. At 0, none is, and there is no shadow                                                                                                         | GPU test                   |
| E4, E5   | An outlined tower with a roof and a flag of its own colour. Each belongs to the right one. A line is dimmed behind a wall                                                                                                                     | Unit test, and GPU test    |
| E3       | The shadow of a cube at each of the nine steps, under the sun and a spot light. Inside, it has one grey, which is the step                                                                                                                    | GPU test                   |
| E3       | An opacity changes within a step, and then to the next. The shadow is drawn again only for the second                                                                                                                                         | Unit test                  |
| E6       | A bot with both, in the open and behind a wall. Only behind the wall its shape is filled. And one behind a tower with a line                                                                                                                  | GPU test                   |
| E12      | Three outlined nodes with one colour. They have one number                                                                                                                                                                                    | Unit test                  |
| E7, E8   | A tint, then a glow, then another material. The scene has all three                                                                                                                                                                           | Unit test of the scene     |
| E9       | A script sets the glow of one material's surfaces. Only those have it                                                                                                                                                                         | Test of the script API     |
| E10, E11 | A ghost at 40%, and a window that fades out                                                                                                                                                                                                   | By hand, in RenderScene    |
| E13      | A view names a node that has an outline of its own. The line has the colour of the view                                                                                                                                                       | Unit test                  |
| E14      | Each wrong value stops the script, and the message names the field and its range                                                                                                                                                              | Test of the script API     |
| E15      | 256 colours. 255 lines, and one message                                                                                                                                                                                                       | Unit test                  |
| E16      | The copy of a tinted node is tinted                                                                                                                                                                                                           | Unit test of the scene     |
| E17      | A cube at 0.2 throws a faint shadow, and none without `casts_shadows`                                                                                                                                                                         | GPU test                   |
| Limits   | A thousand cubes. One glow changes: one record is written, no draw and no shadow. All change: the time of a frame, before and after                                                                                                           | Unit test, and a benchmark |
| All      | [Tower defence](../../../Examples/Showcase/Content/Scenes/TowerDefence/README.md): bots flash, dissolve and are frozen, the tower under the mouse has a line instead of an arrow, and giants are seen behind the lighthouse, trees and towers | Played                     |

## Reference

An effect on the GPU, 32 bytes:

| Field     | Type     | Neutral |
| --------- | -------- | ------- |
| `tint`    | `float3` | 1, 1, 1 |
| `opacity` | `float`  | 1       |
| `glow`    | `float3` | 0, 0, 0 |
| `_pad0`   | `uint`   | 0       |
