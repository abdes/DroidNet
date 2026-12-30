# Host

- **Purpose:** How a program gets a window, shows a scene in it, starts and
  ends, without writing any of this itself.
- **Status:** Built.
- **Reviewed:** 2026-12-28

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

A program says what it is called, which modules it has and which views it shows.
The host does the rest. It brings up the window, the graphics and the engine in
the right order, puts the views into the window, lets a scene be built beside
the one that is shown, and brings everything down again, also after a failure.
It adds the [debug UI](debug-ui.md) and, when asked, the door for
[other programs](remote-control.md). The player and all examples stand on it.

## Why

Somebody wants to show a harbour. They have a scene and an idea. What they write
first is this: a window, a graphics card, command queues, an engine, a loop for
events, what happens when the window becomes larger, when it is closed, and when
something fails on the way. They copy it from the last program, together with
its mistakes.

Then the harbour is there, and the next one is to be loaded. For two seconds the
picture stands still, because the scene that is shown is the scene that is being
built. And when the program is closed in these two seconds, it crashes.

## What happens

| #   | Situation                                               | What happens                                                                                                          |
| --- | ------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------- |
| H1  | A program starts                                        | It calls one function, and gets its exit code from it                                                                 |
| H2  | The window is made larger                               | The next frame has the new size. No module has to know                                                                |
| H3  | The last window is closed                               | The program ends as if somebody had typed `ngin.quit`                                                                 |
| H4  | A scene is built while another is shown                 | The old one is shown until the new one is finished. It then changes between two frames                                |
| H5  | A module that the program needs does not start          | The log names it, everything is brought down, the exit code says that it failed                                       |
| H6  | The graphics cannot be loaded                           | The same                                                                                                              |
| H7  | A program shows a map beside the harbour                | It gives two views, and says which one is the main one                                                                |
| H8  | A view cannot be drawn                                  | The window says which one. The others are shown                                                                       |
| H9  | The program is started twice                            | Both run. Only the first one saves its settings                                                                       |
| H10 | An option contradicts another, or has a senseless value | The program does not start, and says why                                                                              |
| H11 | Somebody wants a picture of a view                      | They get it as a file, exactly as the renderer has drawn it, or in any [view mode](debug-ui.md#view-modes)            |
| H12 | A program wants to play the game                        | It presses the keys and moves the mouse with [commands](#keys-and-mouse-for-a-program)                                |
| H14 | A tool draws scenes in its own windows                  | It runs the host [on a thread of its own](#a-program-inside-another-one), without a window, and ends it when it likes |
| H13 | A scene uses the mouse, which the program uses too      | The scene has it. With the next scene, the program [has it back](#the-keys-of-a-scene)                                |

## The idea

**The program answers one question in each frame: what do you want to show?
Everything around it belongs to the host.**

```mermaid
flowchart LR
  run["Start and end"] --> window["Window"]
  window --> publisher["View<br/>publisher"]
  stage["Stage"] -->|scene| views["Your views"]
  views --> publisher
  publisher -->|one picture each| renderer["Renderer"]
  renderer -->|composed| picture["Picture in<br/>the window"]
```

- **A view is a question of each frame.** The program does not switch views on
  and off. It gives those that it wants to see now. Those that it no longer
  gives are cleaned up.
- **A scene is built behind the curtain.** What is shown is always whole.
- **There is one start and one end**, and all programs share them. What is
  repaired there is repaired for all.

## Terms

- **Host**: the part of a program that this page is about.
- **Host module**: the [module](../engine/modules.md) that owns the window, the
  views and the stage. A program writes its own module on top of it.
- **View**: a camera, a place in the window, and what is to be drawn there.
- **Main view**: the one that shows the game. The debug UI acts on it alone.
- **Offscreen view**: a view that is drawn but not shown.
- **Stage**: holds the scene that is shown, and the next one behind it.

## Design

### Parts

| Part                                                             | It decides                                       | It refuses to                     |
| ---------------------------------------------------------------- | ------------------------------------------------ | --------------------------------- |
| [Start and end](../../src/Oxygen/Host/RunHost.h)                 | In which order everything comes up and goes down | Know what the program is for      |
| [Window](../../src/Oxygen/Host/HostWindow.h)                     | When it can be drawn into, and how large it is   | Know what is drawn                |
| [View publisher](../../src/Oxygen/Host/ViewPublisher.h)          | Which textures a view gets, and for how long     | Choose views                      |
| [Stage](../../src/Oxygen/Host/SceneStage.h)                      | Which scene is shown                             | Load one                          |
| [Host module](../../src/Oxygen/Host/HostModule.h)                | When in a frame each of these has its turn       | Decide what is shown              |
| [Command line](../../src/Oxygen/Host/RuntimeCli.h)               | What the options that all programs share mean    | Keep options of a single program  |
| [Snapshots](../../src/Oxygen/Host/Internal/ViewSnapshots.h)      | Which frame a picture is taken of                | Hold up a frame                   |
| [Input commands](../../src/Oxygen/Host/Internal/InputCommands.h) | Which events a "key" or a "mouse move" is        | Know what the game does with them |

What they promise:

- Whatever has been started is brought down, in the opposite order, whatever has
  failed.
- A program that ends because of a mistake says so with its exit code.
- A frame shows one scene from beginning to end.
- What a view had is given back only when the graphics card has finished with
  it.

### Writing a program

```cpp
class HarbourModule final : public host::HostModule {
  auto BuildViews(FrameContext&, host::HostViews& views) -> void override
  {
    auto harbour = vortex::CompositionView::ForScene(id_, view_, camera_);
    views.views.push_back(harbour);
    views.main = harbour.id;
  }
};

return host::RunHost(path_finder, config,
  [](AsyncEngine& engine, host::HostContext& host) {
    host::RegisterRequiredModule(
      engine, std::make_unique<HarbourModule>(host));
    host::RegisterRequiredModule(engine,
      std::make_unique<vortex::Renderer>(
        host.gfx_weak, renderer_config, capabilities));
  });
```

The program says where its files are, which includes its
[workspace](workspace.md#which-game-it-is). It brings the renderer, because it
knows which of its abilities it needs. This is a whole program, with a window
that can change its size, a toolbar, a console and
[remote control](remote-control.md). Everything else that a module can decide
has a default: the title of the window, what happens when a scene appears, which
layers come on top.

**The context** is what the host hands to the modules of the program: the
platform, the engine, the input, the [dispatcher](commands.md#when-it-runs), the
events for other programs, and a [nursery](../engine/coroutines.md). In the
nursery a module starts what takes longer than a frame, such as loading a scene.
It lives until the engine has stopped. What is still running then is called off.

### Starting and ending

The order is that of [start and stop](../engine/start-and-stop.md#starting). The
host adds its own parts: the dispatcher, then the input and the UI, then the
modules of the program, and last the door for other programs. So whoever comes
in through this door finds everything in place.

A closed window is a command like any other (H3): the host gives `ngin.quit`,
and it stands in the [events](remote-control.md#following) that a person has
closed it. Whoever is connected gets the last events before the connection ends.

### A program inside another one

A tool shows harbours in windows of its own (H14). It needs the engine and the
graphics card, but no window of the engine, and the engine must not hold up the
tool. So it calls the host on a second thread, and says so in the configuration:

```cpp
config.platform.headless = true;
config.lifetime = {
  .stop = stop_source.get_token(),
  .on_started = [&] { tool.EngineIsThere(); },
  .on_stopping = [&] { tool.LetGoOfTheEngine(); },
  .on_failed = [&](std::string_view reason) { tool.Say(reason); },
};
```

- **`stop`** ends the program from any thread, at any time. When it comes while
  the graphics are still loading, the host waits for them, adds nothing more,
  and releases what is there. The program has then never started, and this is no
  failure.
- **`on_started`** comes when all modules are there, and the door for other
  programs is open if it was asked for.
- **`on_stopping`** comes once after `on_started`, however the program ends, and
  before anything is released. Who has kept a part of the engine lets go of it.
- **`on_failed`** has the reason that is in the log. Everything is released by
  then, so the tool can start another program at once.

All three come on the thread that has called the host, which is the one of the
engine.

**Without a window is not without a graphics card.** `platform.headless` means
that there is no window, and so no debug UI. The graphics are what `backend`
says. `--headless` on the command line leaves out both.

### The window

A window can change at any moment. The graphics cannot: the picture of the last
frame may still be on its way. So the window only notes that it has a new size.
At the start of the next frame, the size is applied, and the textures are
replaced (H2). A window that is about to close is not drawn into any more.

The window holds colours only. Depth belongs to a view, and stays in its own
textures.

### The views

The program gives its views in each frame, at the time when the scene may be
changed. For each one the publisher

1. finds its size in the window, and the part of it that the
   [camera](../vortex/multi-view-composition.md) fills;
2. gives it textures of this size, the same as in the frame before if nothing
   has changed;
3. hands it to the renderer.

When all are drawn they are put into the window, from back to front, and the
debug UI on top.

**A view that is missing is given up**, with its textures and its history.
Sometimes it only pauses: between two games, the player shows no harbour, but
will do so again in the same size. A program can then say that the view is to be
kept.

**The main view** is named by its identity, not by its place in the list. A view
that comes and goes cannot take over this role by accident.

### The stage

A scene is built in many steps, over many frames: nodes, geometry, scripts. If
the renderer saw it meanwhile, it would show half a harbour (H4).

So it is put on the stage behind the one that is shown. When it is finished, the
stage swaps them at the start of a frame, before anybody has looked. What has
changed in the scene while it was built is told to those who follow such
changes, as if they had been there from the beginning.

Somebody who keeps a scene for later gets a handle, which knows when its scene
has been replaced. Whoever uses it then is stopped, and does not write into a
harbour that is gone.

### The keys of a scene

The program that shows the harbour moves the camera with the mouse. The harbour
has a ship, and there the mouse turns the head of the captain. Its scripts turn
keys on and off as the player walks and steers. Then the user opens the next
scene, and wants to move the camera again (H13).

So each scene that is shown begins with an empty input, which is filled in this
order:

1. **The program** puts its own actions and contexts in place, in
   `InstallInput`. It is asked again for each scene. The player has none.
2. **The scene** starts the contexts that
   [it lists](scene-instantiation.md#where-the-game-begins).
3. **The scripts** and the code of the game add and remove what they like, while
   the scene runs.

Whoever has the higher
[priority](../content/input-assets.md#who-starts-a-context) gets a key first.
The contexts of a scene have 0 or more, unless their author wants it otherwise.
A program that leaves the keys to every scene uses priorities below 0, as the
examples do for their camera.

Nobody has to clean up. A scene cannot know who comes after it, and a script
that has crashed cannot put anything back.

### Pictures of a view

`host.snapshot` saves what the renderer has drawn: every pixel of the view, in
its full size, with neither toolbar nor console, whatever covers the window
(H11). It does not photograph the screen.

**It can show the same frame in another way.** With `mode=wireframe`, the view
is drawn once more, offscreen, in this [view mode](debug-ui.md#view-modes):
through the same camera, in the same frame, with the same exposure. The window
goes on showing the harbour as it was. So somebody can ask for the shadows, the
normals and the depth of one paused frame, and lay them over each other.

The second picture has a state of its own, which ends with it. So the history of
the real view, from which the renderer calculates the next picture, is not
touched.

```mermaid
sequenceDiagram
  participant client as Whoever asks
  participant snapshots as Snapshots
  participant renderer as Renderer,<br/>graphics card
  client->>snapshots: 1. shadow-mask, please
  snapshots->>renderer: 2. one more view
  Note over renderer: 3. frame 571
  Note over snapshots: 4. next frame
  snapshots->>renderer: 5. copy the picture
  Note over snapshots: 6. frames go on
  renderer-->>snapshots: 7. there it is
  snapshots-->>client: 8. file, frame 571
```

1. The command waits, as a [coroutine](../engine/coroutines.md). Nothing else
   does.
2. While the frame collects its views, a copy of the main view is added. The
   renderer sees one view more, and nothing unusual.
3. Both views are drawn in the same frame.
4. At the start of the next one, the picture is finished as far as the renderer
   is concerned.
5. It is copied to where the processor can read it.
6. The graphics card needs a frame or two for this. The game goes on at its
   speed.
7. Now the pixels are there.
8. A thread of the pool writes the file, whole or not at all. The answer says
   where it is, and which frame it shows.

**When it fails.** No scene is shown, there is no view of this name, the view
could not be drawn, the folder is not writable: the answer says which. When the
program ends meanwhile, it says this too, and nobody waits for ever.

### Keys and mouse for a program

A person plays with keys. An agent that is to play needs them too (H12).
`input.key` and its sisters put their event into the input of the platform, as
it is, when it arrives. From there on it is an event like any other. So what is
tried out is the real game, with its real
[bindings](../content/input-assets.md).

- A **tap** is pressed, held for a number of frames, and let go. The answer
  comes when the game has seen all of it. So the next look at the scene already
  shows what the key has done.
- **Press** and **release** are for a key that is to stay down while something
  else happens.
- A tap that is called off lets the key go. No key is stuck because an agent has
  lost its connection.
- A key types its character, as on a keyboard. A letter is in upper case while
  shift is down.
- The mouse is moved to a place in the window, or by a distance. It is the mouse
  of the machine: the pointer moves, and stops at the edge of the screen. Where
  it is can be asked at any time.

**Straight to the game.** `input.event` puts one event into the queue of the
input system, as it is. It does not come through the platform: no text is typed,
the mouse stays where it is, and nobody but the game sees it. The frame that
runs reads it, or the next one when the queue is full. So a program can move the
character exactly as it wants.

- It takes any event: a key or a mouse button with its state, a motion or a turn
  of the wheel with its distance.
- One command is one event. Whoever wants to hold a key sends that it is
  pressed, and later that it is released.
- An event that lacks something, or has what its kind does not have, is refused.

### Settings that stay

The variables, the history of the console and what a program saves itself belong
to the program, and not to its window. They are in its
[workspace](workspace.md). When it runs twice, the second one would write over
what the first one has changed (H9). So the first one takes the folder for
itself. The second one reads the settings, says in the log that it will not save
them, and does not. When the first one ends, even by being killed, the folder is
free again.

## Decisions

| #     | Decision                                                     | Why                                                                                                 | Rejected                                                                                                                                         |
| ----- | ------------------------------------------------------------ | --------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------ |
| H-D1  | One start and one end for all programs                       | The order is hard to get right, and it was wrong in different ways in each copy                     | Each program has its own, the simplest to begin with                                                                                             |
| H-D2  | The program gives its views in each frame                    | Nobody has to remember what was switched on. A view cannot be left over                             | Add and remove views. After each failure some would stay                                                                                         |
| H-D3  | The main view is named by its identity                       | Views come and go in the list                                                                       | The first one. A map that is built earlier would get the view modes                                                                              |
| H-D4  | A scene is swapped at the start of a frame                   | Everybody sees one scene for a whole frame                                                          | Swap when it is finished. The physics would have had the old one, and the renderer the new one                                                   |
| H-D5  | A closed window is a command                                 | One way to end, and it leaves a trace                                                               | The window stops the engine                                                                                                                      |
| H-D6  | Panels of the examples stay with the examples                | No other program has any                                                                            | Move the frame for panels into the engine, for one user                                                                                          |
| H-D7  | Only the first program that runs saves                       | Nobody loses settings, and nobody is stopped from starting twice                                    | The last one that ends wins. What was set in the other one is lost, without a word                                                               |
| H-D8  | A snapshot is taken from the renderer                        | It is exact, can be repeated, and can be in any view mode                                           | A photograph of the screen, the simplest. It shows what lies over the window, and only what is shown right now                                   |
| H-D9  | Another mode is drawn as a second view, not switched for all | The person at the window sees nothing of it, and all pictures of a paused frame fit onto each other | Switch the main view, take the picture, switch it back. The window flickers, and the history of the view is that of a mode                       |
| H-D10 | Keys of a program go in where those of the window go in      | The whole way from the key to the script is the real one                                            | Set the actions directly, or write into the input of the game. The first does not try the bindings, the second leaves out what the platform does |
| H-D11 | Each scene begins with an empty input                        | What the program and the scene want is said once, and nothing of the scene before can be left       | Each scene takes back what it did. The first one that forgets it takes the mouse from all that follow                                            |
| H-D13 | A tool runs the host on its own thread, in one call          | One place knows the order, and one thread owns everything                                           | A function to create and one to run. Each program would have to pair them, and clean up when it fails between the two                            |
| H-D14 | No window and no graphics card are two settings              | A tool has a graphics card and no window                                                            | One setting for both. A tool would need a third kind of it                                                                                       |
| H-D12 | Two ways in: the platform, and the queue of the input system | One is a person at the machine, the other drives the game exactly. No single way is both            | One command that chooses. Nobody would know what it did                                                                                          |

## Limits

- **One window.** A program that needs several has to do more itself.
- **A swap needs both scenes in memory** for a moment.
- **A snapshot is drawn like any view.** In another mode it costs one more view
  in its frame, and a file is there about a quarter of a second later. A frame
  draws one such view at most, so many snapshots at once come from frames that
  follow each other. It is made for looking, not for films.
- **Offscreen views come after the shown ones**, because they may take their
  exposure from them.
- **`--headless` is an experiment.** Nothing should be built on it.

## Reference

Commands of the host. `cmd.describe` tells the parameters of each:

| Command                                    | What it does                                                                                                                                                                                                 |
| ------------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `host.window.size`                         | `width` and `height` in physical pixels                                                                                                                                                                      |
| `host.window.mode`                         | `windowed`, or `borderless` over the whole display, at the resolution of the desktop                                                                                                                         |
| `host.snapshot`                            | `mode` (`shown`, or a view mode), `path` (a plain name, or none, is a file in the [captures](workspace.md#a-plain-name)), `view` (or the main one). Gives `path`, `view`, `mode`, `frame`, `width`, `height` |
| `input.key`                                | `key`, by its name in the [input assets](../content/input-assets.md), `action` (`tap`, `press`, `release`), `frames`                                                                                         |
| `input.mouse.button`                       | `button` (`left`, `right`, `middle`, `extra1`, `extra2`), `action`, `frames`                                                                                                                                 |
| `input.mouse.position`                     | Gives `x` and `y`, from the top left corner of the window                                                                                                                                                    |
| `input.mouse.move_to`                      | `x`, `y`                                                                                                                                                                                                     |
| `input.mouse.move_by`, `input.mouse.wheel` | `dx`, `dy`                                                                                                                                                                                                   |
| `input.event`                              | `type` (`key`, `mouse_button`, `mouse_motion`, `mouse_wheel`), and what this kind has: `key`, `button`, `state` (`pressed`, `released`), `repeat`, `dx`, `dy`, `x`, `y`                                      |

### Command line

A program takes those of the shared options that it wants. `--help` lists them,
and `help-advanced` the rarer ones. What is given here wins over what was saved.

| Options                                                 | What for                                                                                                                                   |
| ------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------ |
| `--frames`                                              | How many frames                                                                                                                            |
| `-c`, `--cvar name=value`                               | Sets a variable [for this run](workspace.md#what-stays-from-one-run-to-the-next). Can be repeated. A name that does not exist is a warning |
| `-r`, `--fps`, and `-s`, `--vsync`                      | Short for `--cvar` with [`ngin.target_fps`](../engine/time.md) and `gfx.vsync`                                                             |
| `-L`, `--log-file`                                      | Writes the log also [to a file](workspace.md#the-log-in-a-file)                                                                            |
| `--workspace`                                           | [Where the files of the program are](workspace.md)                                                                                         |
| `--resolution`, `--fullscreen`                          | The window                                                                                                                                 |
| `--gpu`, `--gpu-id`, `--require-display`, `--list-gpus` | Which graphics card. The list can be had as JSON                                                                                           |
| `--debug-layer`, `--aftermath`                          | Help with mistakes on the graphics card. Only one of them at a time                                                                        |
| `--capture-provider`, and the other `--capture-…`       | Take a frame for RenderDoc or PIX, also by itself from a frame on                                                                          |
| `--control`, `--control-name`                           | [Remote control](remote-control.md)                                                                                                        |
| `--optimize-scripts`                                    | Scripts run fast. `=false` helps with mistakes in them                                                                                     |
