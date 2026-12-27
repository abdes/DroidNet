# Player character

- **Purpose:** A proposal for how a game gets a character that walks, jumps,
  swims and drives, and how a player controls it.
- **Status:** Proposed. It is a direction to judge, and no design yet.
- **Reviewed:** Not yet

[What a game developer does](#what-a-game-developer-does) ·
[The idea](#the-idea) · [From a key to a step](#from-a-key-to-a-step) ·
[Wishes](#wishes) · [Modes](#modes) ·
[Where it looks and where it goes](#where-it-looks-and-where-it-goes) ·
[Taking control](#taking-control) · [Data, script or C++](#data-script-or-c) ·
[What exists already](#what-exists-already) · [Decisions](#decisions) ·
[Compared](#compared) · [In which order](#in-which-order)

A sailor walks over the quay, jumps on a crate, falls into the water, swims, and
drives away in a truck. In every game, the same things happen on the way: the
sailor falls, lands, climbs a step and stops at a wall. Today each game writes
most of that again. From now on the engine does it, and the game says only what
the sailor wants, and what makes this sailor special.

## What a game developer does

**A sailor that walks and jumps needs no code.** The developer gives a node a
character, says which actions make it walk and jump, and hangs a camera below
it. All of it is data.

**For more, the game says what it wants,** in Lua or in C++ with the same words:

```lua
local sailor = oxygen.physics.character.get(self.node)

sailor:walk(direction)
sailor:jump()
sailor:set_mode("fly")       -- the cheat of the developer
sailor:push(explosion)       -- on top of all that it does itself

sailor:on("landed", function(landing)
  if landing.speed > 12 then self:break_a_leg() end
end)
```

```cpp
auto sailor = physics->GetCharacter(node);

sailor->Walk(direction);
sailor->Jump();
```

Nobody passes the time of a frame, adds gravity, or remembers whether the sailor
stood in the frame before. A sailor whom nobody tells anything stands, or falls
until it does.

## The idea

**Keys become wishes, wishes become movement, and each step has one owner.**

```mermaid
flowchart LR
  control["Control"] -->|activates| contexts["Input<br/>contexts"]
  control -->|chooses| camera["Camera"]
  contexts -->|actions| bindings["Bindings of<br/>the character"]
  bindings -->|wishes| character["Character<br/>and its mode"]
  camera -->|look| bindings
  ai["Script, AI"] -->|wishes| character
  character -->|velocity| solver["Physics<br/>backend"]
  solver -->|"place, contacts"| character
  character -->|events| game["Game"]
```

- **Control** says which node the player has now. It knows contexts and cameras,
  and nothing of walking or driving.
- **Input contexts** decide what a key means now. They know nothing of
  characters.
- **The bindings** of a character turn actions into its wishes. A truck has
  others, since steering is not walking.
- **The character** turns wishes into a velocity, by its mode. It does not know
  who wishes: a player, a script or an AI.
- **The physics backend** finds out how far that velocity gets. It knows no
  modes.

So a new way to move is a new mode, and a new way to play is a new context or
binding. Neither touches the other.

**The engine gives the parts, and the game decides how they are linked.** What
follows says how things behave when a game says nothing. Each link can be
changed by the game, also while it runs, and each number is a setting.

## From a key to a step

A character moves in the fixed steps, like every other body. In the phases that
the loop has today:

1. `kGameplay`: the key is down, and the active context says that this is
   `Walk`. The binding makes a wish of it. Scripts give theirs here too.
2. `kFixedSimulation` of the next frame: right before each step, the physics
   module moves each character by its wish, for the time of one step. This is
   where it already takes
   [all other orders](../../physics/scene-and-simulation.md#one-frame).
3. `kSceneMutation`: the module writes the place to the node, as for a crate.
4. The sailor is
   [drawn between its last two steps](../../physics/scene-and-simulation.md#drawn-places),
   and so is the camera that hangs on it.

The loop gets no new phase and no new order. A script that cannot wait gives its
wish in its hook for the fixed step, which runs before physics in the same
phase. Looking around does not wait for a step: the view turns in each frame.

## Wishes

A wish counts until the game had its next turn, however many steps are in
between. At 30 pictures a second it moves the sailor in two steps, at 144 in one
or none, and the sailor is always equally fast. Who stops wishing stops walking,
and when control goes to the truck, no wish is left behind.

`walk` takes a direction, and never a speed. Its length says how much of the
speed is wanted, from 0 to 1, so a stick that is pressed halfway walks at half
the speed. How fast that is, is a setting.

**To keep walking is the choice of the game.** Many games have a key for it. The
game remembers that it was pressed, and wishes again in each turn:

```lua
if self.keeps_walking then
  sailor:walk(sailor:facing())
end
```

**A jump is never lost.** It is pressed once, so it waits for the next step,
also when this frame has none. It may also come a little early or late: who
presses the key just before landing still jumps, and so does who has just left
the edge. Both times are settings, and zero switches them off.

## Modes

A mode decides what a wish does. The game uses the same wishes in all of them.

| Mode     | Walk                       | Jump                      | Gravity  | It starts when                |
| -------- | -------------------------- | ------------------------- | -------- | ----------------------------- |
| Walking  | Along the ground           | Leaves the ground         | Yes      | The feet are on the ground    |
| Falling  | Steers a little in the air | Nothing                   | Yes      | The ground is gone, or a jump |
| Swimming | In the direction it looks  | Strokes up                | Floats   | It enters a water zone        |
| Flying   | In the direction it looks  | Rises                     | No       | The game says so              |
| Own      | What the game's code says  | What the game's code says | The same | The game says so              |

The engine changes between the first three by itself, and tells the game each
time. A game can forbid a mode, or choose another one. _Own_ is for climbing, a
jetpack or a rail: the game gives the whole velocity, in metres per second, with
a call of its own:

```lua
sailor:set_mode("own")
sailor:move_at(ladder_up * 1.5)
```

This is a wish like the others. It counts until the next turn of the game, and
without it the sailor stays where it is. It runs in the same steps, stops at the
same walls and has the same events. In all other modes, `move_at` is refused
with a message, since the mode decides the velocity there.

- **A mode never changes the keys.** When the sailor falls into the water, the
  game hears `mode_changed` and activates its context for swimming, or does
  nothing when the same keys will do.
- **A water zone has a surface.** Without its height, nobody knows how deep the
  sailor is.
- **A push works in every mode.** An explosion or a jump pad adds a velocity,
  and the mode goes on.
- **The form can change.** Who crouches is lower, and stands up only when there
  is room above.

## Where it looks and where it goes

Three directions are often the same, and must not be the same thing:

- **Look**: where the player looks, which is where the camera points.
- **Facing**: where the body of the sailor is turned.
- **Forward**: what "walk forward" means.

A game links them, and can change the links at any time:

| Link             | Choices                                                         |
| ---------------- | --------------------------------------------------------------- |
| Facing follows   | The look, the direction it walks in, or only what the game says |
| Forward is       | The look, or the facing                                         |
| The view follows | The facing, or only the mouse                                   |

What many games do is then a choice of links:

| The player                                           | Facing follows | Forward is | View follows |
| ---------------------------------------------------- | -------------- | ---------- | ------------ |
| Turns with the camera, as in a shooter               | The look       | The look   | The mouse    |
| Runs towards the camera and is seen from the front   | Its walk       | The look   | The mouse    |
| Turns with keys, and the camera stays behind         | The game       | The facing | The facing   |
| Holds a key to look around while the sailor walks on | The game       | The facing | The mouse    |

The last one is a change while the key is held. When it is released, the links
are as before, and the view goes back behind the sailor, at once or in the time
that the game sets. Whether the camera is linked at all can be an option for the
human player, since it is only a value.

The view is a node below the character that carries the camera, as in the
showcase. A game with a camera of another kind uses its own, and gives the look
to the character.

## Taking control

Who the player controls changes in most games: the sailor, the truck, a crane.
Each time, other keys and another camera are needed. So a node says what belongs
to it when it is controlled:

| It says  | Sailor            | Truck             |
| -------- | ----------------- | ----------------- |
| Contexts | `Walking`         | `Driving`         |
| Camera   | The one behind it | The one behind it |

```lua
oxygen.player.control(truck)
```

The contexts of the node before are switched off, and only these. A context for
menus or for the whole game stays as it is. Both nodes are told: one was
released, the other one taken. This is where a game decides whether the sailor
climbs in, or whether the player may take this truck at all.

An AI needs no control. It gives its wishes to the character directly.

The
[physics scene of the showcase](../../../Examples/Showcase/Content/Scenes/PhysicsDomains/README.md)
does this by hand, with contexts, cameras below their nodes, and
[a script](../../../Examples/Showcase/Content/Scenes/PhysicsDomains/player_control.lua)
that keeps them together. That script is what the engine should take over.

## Data, script or C++

| What                                                                         | Where                                 | Because                                                                    |
| ---------------------------------------------------------------------------- | ------------------------------------- | -------------------------------------------------------------------------- |
| Form, mass, strength, slope, height of a step                                | Physics file of the scene, in the pak | It says what the sailor is for the simulation                              |
| Speed, acceleration, jump height, gravity factor, steering in the air, links | Scene, in the pak                     | It says how the sailor plays. A guard is another one, and a patch tunes it |
| Which key is which action, and in which context                              | Input file, in the pak                | A designer changes it without code                                         |
| Which contexts, camera and actions belong to a node                          | Scene, in the pak                     | It is the same for this sailor in each level                               |
| Sprint, mud, a drink that makes slow                                         | Lua or C++                            | It changes the numbers above while the game runs                           |
| What a hard landing does, a double jump, who may take the wheel              | Lua or C++                            | It makes this game different from others                                   |
| Falling, landing, steps, slopes, walls, riding on a lift, changing modes     | The engine                            | It is the same in every game                                               |

Each number has a value that feels right for a human of 1.8 m. Who writes none
of them gets a sailor that is good to play. No number is fixed in the code.

## What exists already

- **The hard part of the physics.**
  [Characters](../../../src/Oxygen/Physics/Jolt/JoltCharacters.cpp) stop at
  walls, climb steps, stay on slopes, push with a limited force and know whether
  they stand. This proposal puts movement on top.
- **Input contexts,** with priorities, that
  [scripts switch](../../../src/Oxygen/Scripting/Bindings/Packs/Input/InputBindings.cpp)
  and scenes start with.
- **An active camera of the scene,** which a script can change, and node
  hierarchies that let a camera follow.

Two things have to be right before characters can move in the steps:

- **A lift that is drawn evenly must also move evenly in the simulation.** Its
  body goes too far when a frame has several steps
  ([#167](https://github.com/abdes/DroidNet/issues/167)). A sailor on it
  trembles, at 30 pictures a second by several centimetres.
- **Things are drawn between two steps**
  ([#179](https://github.com/abdes/DroidNet/issues/179)). Without it, the sailor
  and the camera would move 60 times a second on a screen that shows 144
  pictures.

Three more gaps stand in the way of a sailor that is built once and placed in
each level:

- The physics of an instanced scene is not loaded
  ([#165](https://github.com/abdes/DroidNet/issues/165)).
- The physics file names nodes by position, not by identity
  ([#158](https://github.com/abdes/DroidNet/issues/158)).
- [Only the examples start the physics of a scene](../../physics/scene-and-simulation.md#beginning-and-end),
  so another host has none.

## Decisions

**D1. Characters move in the fixed steps.** They touch lifts, crates and trucks
all the time, and these move in steps. With one clock for all of them they fit
together, and the sailor takes the same path at every frame rate. The price is
that a wish waits for the next frame, and that the picture is up to one step
late. _Rejected:_ in every frame, as today. The sailor follows the steps of the
lift while the lift is drawn in between, so the two tremble against each other,
at 144 pictures a second by about a centimetre.

This changes accepted designs, which follow when this proposal is accepted:

- [Scene and simulation](../../physics/scene-and-simulation.md) says that a
  character moves in every frame and is drawn where it is.
- [Physics for scripts](../../scripting/physics-scripting-api.md#characters)
  says that `move` answers how far the character came. The answer comes with the
  events and the state of the character instead.

**D2. The engine links nothing for good.** Look, facing and forward are
separate, a wish ends by itself, and every number is a setting. _Rejected:_ one
way to play, chosen by the engine. It is quick for the game that wants just
this, and in the way of each other one.

**D3. `walk` replaces `move`.** There is one mover, one clock and one kind of
events. A game that wants the whole velocity uses the mode _own_ and `move_at`.
_Rejected:_ `move` beside it. The character would be moved in the call and in
the steps, by two paths that disagree. _Rejected:_ `walk` with a velocity in the
mode _own_. The same call would take a direction here and metres per second
there.

**D4. Control is for one player.** What a node says about being controlled names
no player, so a second one can come later, as a further argument of `control`,
without changing a scene. _Rejected:_ several players now. Input would have to
know whose key was pressed, and a split screen needs more than this.

**D5. A truck has bindings and no modes.** It is controlled like the sailor,
with contexts and a camera, and its bindings turn actions into throttle and
steering. How it drives is up to its physics. _Rejected:_ modes for vehicles
too. Wheels and engine already decide how a truck moves, and a mode would decide
it again.

## Compared

- **As now, the game moves the character with its whole velocity.** It is simple
  for the engine, and each game writes the same lines. When one is forgotten,
  the sailor hangs in the air. The whole velocity stays, as the mode _own_.
- **Unreal** has the same split between contexts and movement modes, and shows
  that it carries large games. There, a character has to derive from one class,
  and one component holds all modes. Here a character is something that any node
  can have, and each mode is a small part of its own.
- **Godot** gives a body that slides along walls, and a template script with
  gravity and jump that each project copies. It is quick to start, and every
  correction has to be made in each copy.
- **A finished player as a script of the engine** would be quick to write. It
  runs once for each character in each step, C++ games could not use it, and
  each game would change its copy.

What is said of Unreal and Godot comes from general knowledge of these engines.

## In which order

1. **The two repairs**: a lift that moves evenly, and drawing between two steps.
   Every game gains from them, also one without a character.
2. **Movement**: walking and falling in the steps, wishes, pushes, events, and
   the settings. The script of the showcase becomes a few lines.
3. **Control and links**: what a node says about being controlled, the bindings,
   and look, facing and forward. The sailor needs no script now.
4. **The physics module starts the physics of a scene**, so that every host has
   it.
5. **Swimming, flying and own modes**, with zones of water, and forms that
   change.
6. **A sailor as a scene of its own**, placed in each level.

Each step is useful without the next.
