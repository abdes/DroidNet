# Debug UI

- **Purpose:** What is drawn over the picture of a running program, for those
  who want to look inside it.
- **Status:** Built.
- **Reviewed:** 2026-12-28

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

Over the picture lies one narrow strip: how the scene is drawn, what is shown of
it, which times are measured, and the buttons for play, pause, step and stop.
Below it come, when somebody wants them, the times of the processor and of the
graphics card, and a console. All of it does nothing by itself. Each click is a
[command](commands.md) or sets a variable, so the strip always shows the truth,
also when somebody else has changed it.

## Why

The crane is too dark. Is it the light, the material or the shadow? To find out,
one has to see the scene without light, then only its shadows, then only its
surfaces. And then the harbour is slow, and one has to know if it is the crane
or the water.

This is needed in every program that shows a world, today in the player,
tomorrow in an example. Whoever has to write it each time writes a little of it
each time. And a panel that has a value of its own begins to lie: it says
"shadows on" while somebody has switched them off in the console.

## What happens

| #   | Situation                                               | What happens                                                                 |
| --- | ------------------------------------------------------- | ---------------------------------------------------------------------------- |
| U1  | Somebody chooses "Unlit" in the strip, or presses Alt+3 | The main view is drawn without light from the next frame on                  |
| U2  | Somebody types `host.view_mode wireframe`               | The same way. The strip says "Wireframe"                                     |
| U3  | An agent sets the variable from outside                 | The same                                                                     |
| U4  | There is a map beside the harbour                       | It stays as it is                                                            |
| U5  | A mode is not possible here                             | It is in the list, grey, with the reason                                     |
| U6  | Somebody switches the shadows off                       | They are gone in the main view. "Use Defaults" brings everything back        |
| U7  | The program does not want any fog                       | Then no switch brings it. A switch only takes away                           |
| U8  | Somebody wants a clean picture                          | F1 hides the strip and all overlays. The console can still be opened         |
| U9  | Somebody wants to know where the time goes              | The overlays show it: the engine by phase, the graphics card by kind of work |
| U10 | The game listens to W, and somebody types a W           | In the console it is a letter, and the ship stays where it is                |
| U11 | A view cannot be drawn                                  | A line below the strip names it, also while the strip is hidden              |
| U12 | The program is started again                            | It looks as it did, if it [saves its settings](host.md#settings-that-stay)   |

## The idea

**The UI has no state of its own. It shows variables, and gives commands.**

```mermaid
flowchart LR
  strip["Strip,<br/>overlays"] -->|commands| values["Variables,<br/>engine"]
  console["Console"] -->|commands| values
  remote["Remote<br/>control"] -->|commands| values
  values -->|read in each frame| strip
  values -->|main view| picture["Picture"]
```

In each frame the strip is drawn from what is true now. So there is nothing that
has to be kept in step, and it does not matter who has changed something. And
whatever the UI can do, a line in the console and a program can do too, because
it is the same.

## Terms

- **Strip**: the toolbar at the top edge of the window.
- **View mode**: how the main view is drawn: lit, as wires, only its normals,
  and so on.
- **Show flag**: takes one feature out of the main view, such as its shadows.
- **Overlay**: a panel that shows measurements.
- **Palette**: a search field for all commands.

## Design

### Parts

| Part                                                                           | It decides                                    | It refuses to                       |
| ------------------------------------------------------------------------------ | --------------------------------------------- | ----------------------------------- |
| [Strip](../../src/Oxygen/Host/Internal/ViewportToolbar.h)                      | Which command belongs to which control        | Remember a value                    |
| [Main view options](../../src/Oxygen/Host/Internal/MainViewOptions.h)          | How the variables change the main view        | Touch another view                  |
| [Catalog of view modes](../../src/Oxygen/Vortex/Diagnostics/ViewModeCatalog.h) | Which modes there are, and which are possible | Know that there is a menu           |
| [Widgets](../../src/Oxygen/ImGui/README.md)                                    | How a menu, a button or a chart looks         | Know the renderer, or what is shown |
| [Console and palette](../../src/Oxygen/ImGui/Console/ConsoleHost.h)            | When they open, and what is typed             | Run anything themselves             |
| [Overlay of the graphics card](../../src/Oxygen/Host/GpuWorkOverlay.h)         | When it is worth measuring                    | Measure while it is hidden          |

What they promise:

- What a control shows is what is true in this frame.
- Without the UI, the picture is the same. It never changes the game by being
  there.
- What is hidden costs nothing, or next to nothing.

### View modes

The renderer owns the modes, so it owns their list, with names, descriptions and
the reason why one is not possible (U5). The strip and the variable
`host.view_mode` take them from there. A mode that is added to the renderer is
in the menu, in the console, and in the [snapshots](host.md#pictures-of-a-view),
without another line of code. What each mode shows is in
[debug views](../vortex/debug-views.md).

First come those that everybody needs: lit, unlit, wireframe, light alone,
normals, roughness, depth, shadows. Below them, by family, those for people who
work on the renderer.

**"Lit" is no mode at all.** It leaves the view as the program wants it. When a
program has set a mode for all views, the strip says so: "Unlit (global)". It
does not claim "Lit".

### What is shown

A show flag takes something away that the view has asked for (U6). It cannot add
anything (U7): the program knows that its map has no fog, and a click must not
change this.

There is no flag for "light". In the renderer, this switch is the whole picture,
and without it nothing would be left. Whoever wants to see the scene without
light chooses "Unlit".

**Only the main view obeys** (U4). A map or a mirror is set up by whoever makes
it. Variables of the renderer, `vtx.…`, count for all views. The menu has the
two of them that one needs most often, under "Advanced".

### Times

Two overlays answer two questions:

- **What does the processor do?** The frames in a second, the time of a frame,
  the phases of the engine with the slowest marked, and how much of the
  [budget](../engine/time.md) is used. The number of the frame always stands
  there, so that a picture of the screen says which frame it is. The numbers are
  averages of half a second. Otherwise nobody could read them.
- **What does the graphics card do?** A bar with one piece for each kind of
  [work](../vortex/gpu-work-summary.md), and below it a line for each view. To
  measure this costs time itself, so the overlay asks for it when it is shown,
  and gives it back when it is hidden. Somebody else may be measuring too. It
  does not stop them.

### Play controls

Play, pause, step and stop are
[commands of the engine](../engine/pause-and-sessions.md), except for "play".
Only the program knows [what to play](player.md#playing). A program that does
not offer it has no buttons for play and stop.

**Restart** plays the scene anew.

**Replay** stands beside them in a program whose
[sessions are recorded](../../src/Oxygen/Replay/README.md). It plays the game
again, from its beginning up to the moment at which somebody has pressed it.
There is no button to record, because all is recorded. While the game is played
again, the text beside the button says how far it is, and the button takes over.

At the bottom, a line of time shows what is played: the tick, how far it is, and
a mark for each action of the player, with its name. Only what the rules of the
game ask for is an action here, and only what is pressed: to look around is not
to play. In a long game, the line is wide for the next five minutes and the last
half minute. What is before and after that is squeezed at the two ends, which
are darker. The wide part goes with the replay, and stands still while the mouse
is over the line. A click on the line goes there, and into the level of that
moment at once. Above the line, a flag stands where another scene begins. It has
the name, and a click on it goes to the first tick of that scene. At the right
end, a button shows how fast the replay goes, and a click on it offers other
speeds, from 0.1 to 4 times. While the game runs up to it, the window says
"Preparing replay" and how far it is. It goes with the strip when F1 hides that.

### Console and palette

The console takes [lines](commands.md#lines), shows what became of them, and
completes names, values and parameters. The palette finds a command by what it
is called or does.

Both are always there: while the scene is loading, after it has failed, and with
the strip hidden. When something is wrong they are needed most.

### Who gets the keys

A key that somebody types into the console must not steer the ship (U10). So the
UI sees each key first. If it needs it, because a text field is active or a menu
is open, the game does not get it. The keys that open the console and the
palette work always.

The keys that a [program](host.md#keys-and-mouse-for-a-program) presses with
`input.key` are keys like any other, so the same holds for them. Only
`input.event` goes past the UI, straight to the game.

### Drawing it

The UI is a module of its own, which begins its picture at the start of a frame
and ends it with the frame. In between every module may draw into it. The
renderer knows only that a layer comes on top of the window, and not what is in
it. So a program without a UI does not carry it along, and the renderer could
show a different one.

### Walk through: why is the crane so dark?

```mermaid
sequenceDiagram
  participant person as Person
  participant strip as Strip
  participant dispatcher as Dispatcher
  participant host as Host module
  person->>strip: 1. "Shadow Mask"
  strip->>dispatcher: 2. host.view_mode shadow-mask
  Note over dispatcher: 3. next frame
  dispatcher->>host: 4. the variable has changed
  Note over host: 5. main view<br/>gets the mode
  Note over host: 6. the crane is<br/>in a shadow
  Note over strip: 7. says "Shadow Mask"
```

1. The person opens the menu and chooses.
2. The strip sends a line, as if it had been typed.
3. The value is checked: is there such a mode, and is it possible?
4. It is set. It could have come from anywhere.
5. When the views of the frame are collected, the main view gets it. The map
   beside it does not.
6. The crane is black: a shadow lies over it.
7. In the same frame, the strip reads the variable, and shows its name.

**When it fails.** Somebody types `host.view_mode shaodws`. The console answers
with the names that exist. The picture stays as it is.

## Decisions

| #    | Decision                                                | Why                                                                     | Rejected                                                                                                      |
| ---- | ------------------------------------------------------- | ----------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------- |
| U-D1 | Controls show variables, and give commands              | Three ways to change something, and one truth                           | Each panel holds its value. It is right until somebody uses the console                                       |
| U-D2 | The renderer owns the list of modes                     | It alone knows what it can draw                                         | A list in the UI. It would be out of date with the next mode                                                  |
| U-D3 | Modes and show flags count for the main view alone      | Other views have their own purpose, and somebody who set them up for it | For all views, as the variables of the renderer. The map would turn into wires                                |
| U-D4 | A show flag only takes away                             | What a program has left out was left out for a reason                   | Switch it on as well. A program could no longer rely on what it shows                                         |
| U-D5 | The widgets know neither the renderer nor the variables | They can be used anywhere, and be tried out alone                       | One toolbar that knows everything. It would drag the renderer into every program with a button                |
| U-D6 | Little, and the same everywhere                         | The player is there to play. What needs space belongs into a tool       | Panels for the scene, the light and the materials in the player                                               |
| U-D7 | The console is always there                             | It is needed most when nothing else works                               | Leave it out of the player                                                                                    |
| U-D8 | The renderer does not know the UI                       | Programs without it do not pay for it                                   | The renderer draws the UI itself, as it once did. Everything that used the renderer then carried the UI along |

## Limits

- **For people who make games.** A game has to bring its own menus.
- **In one window.** The panels do not leave it.
- **The overlay of the graphics card is a second late**, and shows averages.
- **Whoever measures changes a little what is measured.** The strip and the
  overlays are drawn too.

## Reference

| Variable                                                                                                                   | What it does                                                                                |
| -------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------- |
| `host.view_mode`                                                                                                           | The view mode. `lit` at first                                                               |
| `host.show.` with `shadows`, `environment`, `translucency`, `volumetrics`, `grid`, `atmosphere`, `height_fog`, `local_fog` | A show flag. `true` at first, and `false` for the grid, which is for whoever builds a scene |
| `host.ui.visible`                                                                                                          | The strip and all overlays                                                                  |
| `host.ui.stats.` with `fps`, `engine`, `phases`, `budget`                                                                  | The parts of the overlay for the processor. `false` at first                                |
| `host.ui.gpu_work`                                                                                                         | The overlay for the graphics card. `false` at first                                         |

| Key                 | What it does                                                                        |
| ------------------- | ----------------------------------------------------------------------------------- |
| F1                  | Hides and shows the strip and the overlays                                          |
| Alt+4, Alt+3, Alt+2 | Lit, unlit, wireframe                                                               |
| `` ` ``             | Opens the console. Closes it when its line is empty, and otherwise goes to the line |
| Escape              | Closes the console, when it is the active window                                    |
| Ctrl+Shift+P        | The palette                                                                         |
