# InputSystem

Plays a cooked scene, and shows beside it what becomes of its input: when a key
was down, what its action made of it, and which sets of keys are on. Use it to
learn how the triggers of the [input system](../../src/Oxygen/Input/README.md)
work, and to find out why a key of your own scene does not do what it should.

```powershell
# From projects/Oxygen.Engine, the first time: the pak that the build has made.
$Pak = 'out/build-ninja/Examples/RenderScene/showcase/Release/RenderScene/.build/pak/examples.pak'
out/build-ninja/bin/Release/Oxygen.Examples.InputSystem.exe --pak $Pak

Oxygen.Examples.InputSystem.exe                       # the InputMachines scene
Oxygen.Examples.InputSystem.exe --scene TowerDefence  # another scene of the pak
```

`--pak` is remembered in the settings of the demo, until another one is given.
The build cooks and packs the showcase of the
[examples project](../Showcase/README.md), and a pak of a game works as well.
There is nothing to mount or to import here; that is what
[RenderScene](../RenderScene/README.md) is for.
[InputMachines](../Showcase/Content/Scenes/InputMachines/README.md) has one
machine for each kind of trigger.

## What it shows

**Below the scene**, each action has a track with its last six seconds:

- the grey line says that one of its keys was down;
- yellow says that it was ongoing, and blue that it triggered;
- a green dot is the end of what worked, and a red cross of what was canceled;
- for an axis, the lines are its two values.

**Show me** presses the keys for an action, as its trigger wants it. The button
beside it makes the mistake that is easy to make: too early, too late, without
Shift. The name of an action has a tooltip with its trigger, and how often each
edge came.

**To the right** are the sets of keys (mapping contexts), the strongest on top.
A set that is off is dim. A key that a set above has taken says by whom. A set
appears when the game first switches it on.

It knows nothing of the scene: all of this is read from the input system.

## By remote control

Start it with `--control`, and a program can do all of this
([remote control](../../design/runtime/remote-control.md)):

| Command            | Does                                                                                         |
| ------------------ | -------------------------------------------------------------------------------------------- |
| `inputdemo.show`   | Presses the keys of `action`; with `mistake`, does it wrong                                  |
| `inputdemo.state`  | Tells the value and the time of each action, how often each edge came, and which sets are on |
| `inputdemo.forget` | Empties the tracks, and counts from zero                                                     |

The `input.*` commands of the engine press single keys.

## How it is made

| Part         | Does                                                                                                       |
| ------------ | ---------------------------------------------------------------------------------------------------------- |
| `InputWatch` | Reads the sets, their triggers and each frame of input                                                     |
| `Gesture`    | Works out from a trigger which keys to press, and when                                                     |
| `InputView`  | Draws the tracks and the sets                                                                              |
| `MainModule` | Plays the scene, as [`SceneDemoModule`](../DemoShell/Runtime/SceneDemoModule.h) does, and has the commands |

`print_sdl_code_names.cpp` is a small tool that prints the names that SDL gives
to keys.
