# Tower defence

A small game at night, with two levels. On an island, bots come out of a cave
and follow a path to a lighthouse, and towers stop them. Whoever has stopped all
waves goes on to a city, with the gold and the lights that are left. Between
them are a cutscene, `Bravo`, and a loading screen, `CityLoading`. Both are
scenes like the levels. It plays by itself until a key of the game is pressed;
then a new game begins, and it is yours.

It shows how scripts work with whole things instead of their parts. From the
examples project root (see the [content workflow](../../../README.md)):

```powershell
Examples/RenderScene/Tools/cook TowerDefence
Examples/RenderScene/Tools/play TowerDefence
```

## What a script writes

| In the game                                                       | In the script                                                                      |
| ----------------------------------------------------------------- | ---------------------------------------------------------------------------------- |
| A bot leaves the cave, a tower is built                           | `scene:copy(node, { … })`; its script runs too                                     |
| The ghost is green, or red                                        | `ghost:surfaces().material = green`                                                |
| The stone of a better tower turns to gold, then its roof to fire  | `tower:surfaces(stone).material = gold`                                            |
| So do the stripes of the lighthouse, after the last wave          | `surface.material = gold` for each of `house:surfaces(stripes):all()`              |
| A bot that was hit lights up for a moment                         | `bot:surfaces().glow = light`, less in each frame                                  |
| One that has fallen dissolves, with its shadow                    | `bot:surfaces().opacity`, from 1 to 0                                              |
| A sneaky one is hardly seen, and throws no shadow                 | `skin.opacity = 0.12`, and `skin.casts_shadows = false`                            |
| A giant is seen behind the lighthouse, trees and towers           | `giant.silhouette = red`, once                                                     |
| A bot is frozen for a while                                       | `bot:add_script(frozen, { params = { … } })`, and `self.script:remove()`           |
| It is hit again meanwhile                                         | `bot:scripts(frozen)[1].params.seconds`, which gets larger                         |
| A tower hits whatever is in its way, and knows no bots            | `thing:tell("hit", { harm = 3 })`                                                  |
| It finds what it can hit                                          | `query:hearing("hit"):with_state("along")`                                         |
| The bot decides what that means, and shows how it is              | `function Bot:on_hit(hit)`, and `self.state.health`                                |
| The game pays for each bot that falls                             | `field:on("fallen", function(bot) … end)`                                          |
| A barrel of powder goes up, and hits all that stand near          | `barrel.lua`. No other script was changed for it                                   |
| All stand still while the first giant has his entrance, and go on | `script.enabled = false`, and `true`                                               |
| A line goes around the tower under the mouse                      | `tower.outline = green`, and `nil` when it is not any more                         |
| A health bar floats over a bot of any size                        | `node.world_bounds`                                                                |
| A light goes out, a coin is spent                                 | `node.visible = false`                                                             |
| Coins, sparks and fireworks                                       | `scene:create(name, { … })`, and `scene:destroy`                                   |
| The ghost is under the mouse                                      | `oxygen.input.mouse.ray`, and `ray:hit_plane`                                      |
| A click builds in the tick that sees it, and only one does        | `place.was_triggered`, asked in `on_fixed_scene_mutation`                          |
| The game is the same at any number of pictures                    | It is decided in the two hooks with `fixed` in their name, and shown in the others |
| Sparks do not change which bots come                              | `math.random`. In the tick, it throws the dice of the game                         |
| All waves are stopped, and the next level comes                   | `oxygen.game:won({ gold = … })`, and there `oxygen.game.brought.gold`              |
| The same game is watched again, while the camera is free          | `watcher.lua`. No other script knows of it                                         |
| A click places a tower, or makes one better                       | `building:activate()`: while building, other keys count                            |
| A tower is sold when the key was held long enough                 | `sell.was_triggered`. How long that is, says the input file                        |
| It dissolves meanwhile                                            | `sell.elapsed_seconds`                                                             |

## Watching it again

R plays the game again as it was played: the same bots, the same clicks, the
same gold. The camera is free meanwhile. B, 1, 2 or 3 take over: the tower is in
the hand, and the game goes on from this moment. When the replay is over, it
goes on too.

It begins with the scene. So it also shows how the game played by itself, before
the player took over.

## The same game again

With the same seed, the game that plays by itself is the same one, at any number
of pictures:

```powershell
Examples/RenderScene/Tools/play TowerDefence --cvar ngin.game_seed=7
```

## Keys

| Key                       | What it does                                                |
| ------------------------- | ----------------------------------------------------------- |
| W, A, S, D, or the arrows | Moves over the island                                       |
| Q, E                      | Turns                                                       |
| Right button and mouse    | Looks around                                                |
| Middle button and mouse   | Drags the island                                            |
| Wheel                     | Comes closer, or goes away                                  |
| Left Shift                | Moves faster. While building, it keeps a tower in the hand  |
| Home                      | Goes back to where the camera began                         |
| 1, 2 or 3                 | Takes a tower of sparks in the hand, a cannon, or frost     |
| B                         | Takes the same as last time, or puts it back                |
| Escape                    | Puts it back                                                |
| Left button               | Places the tower, or makes the one under the mouse better   |
| X, held                   | Sells the tower under the mouse. Let go early to keep it    |
| N                         | Calls the next wave                                         |
| P                         | Lets the game play by itself again                          |
| R                         | Plays the same game again from its beginning, to be watched |

The ghost is green where a tower can stand, red where it cannot, and golden when
only the gold is missing. The line around a tower says what a click does: green
makes it better, red lacks the gold, and golden is the best already.

| Tower  | Costs | Better | Best | What it does                                  |
| ------ | ----- | ------ | ---- | --------------------------------------------- |
| Sparks | 50    | 80     | 220  | Never misses. Two and then three bots at once |
| Cannon | 90    | 130    | 340  | Slow, and hits all bots that stand together   |
| Frost  | 70    | 100    | 260  | Hurts little, and makes bots slow             |

Barrels of powder stand beside the path. The ball of a cannon sets them off, and
one barrel the next.

Bots that fall one right after the other pay more. A wave that is over pays too,
and brings a light back. After six waves the lighthouse turns to gold, its beam
burns bots, and a harder round begins. The lights around the lighthouse are the
lives that are left, and the coins beside it are the gold. When the last light
is out, the beam turns red and a new game begins.

## How it is made

Three Blender scripts in `Tools/Generators` write the media: `TowerDefence.py`
the models of the island and of the game, `TowerDefenceCity.py` those of the
city and the letters, and `TowerDefencePicture.py` the picture of the loading
screen. `generate_tower_defence.py` writes the scenes, materials, input and
manifest. All read where things are from `tower_defence_layout.py` and
`tower_defence_city.py`. Change the generators, not the files they write. The
scripts are written by hand.

The beam that is seen in the air is a model: volumetric fog is lit by the sun
and the sky, not by lamps. The spotlight that lights the ground is a real one.
