# pyright: strict
"""What is played in the player, and what has to come out."""

import json
import time
from collections.abc import Callable
from dataclasses import dataclass
from functools import partial
from itertools import pairwise
from pathlib import Path
from typing import TypeAlias

import window
from PIL import Image
from remote_player import Json, RefusedError, RemotePlayer, same, wait_for

VALIDATION = "/Showcase/Scenes/PlayerValidation/PlayerValidation.oscene"
PHYSICS = "/Showcase/Scenes/PhysicsDomains/PhysicsDomains.oscene"
MODEL = "/Showcase/Models/chest.glb/chest.oscene"
NO_SCENE = "/Showcase/Scenes/Nowhere.oscene"

COMMAND_FAILED = -32000
NO_SUCH_COMMAND = -32601
WRONG_VALUES = -32602
CALLED_OFF = -32003

# An agent reads the whole list, and then about one. It must not fill its memory.
LIST_LIMIT = 10_000
DESCRIPTION_LIMIT = 4_500

# How long a person can look at each mode, and at each overlay, in seconds.
LOOK = 0.6
OVERLAY_LOOK = 1.5
OVERLAYS = (
    "host.ui.stats.fps",
    "host.ui.stats.engine",
    "host.ui.stats.phases",
    "host.ui.stats.budget",
    "host.ui.gpu_work",
)

# The turning cube of the scene needs as many frames for one round.
FRAMES_PER_ROUND = 120

# Enough to leave and to come back while they run.
STEPS_ALONE = 240

Check: TypeAlias = Callable[[str, bool], None]
"""Tells of one step, and whether it has come out right."""


@dataclass(frozen=True)
class Scenario:
    name: str
    #: What a person who looks at the window will see, in this order.
    shows: tuple[str, ...]
    play: Callable[[RemotePlayer, Check], None]
    #: Needs a player with RenderDoc in it.
    with_renderdoc: bool = False


def begin(player: RemotePlayer, scene: str = VALIDATION) -> None:
    """Plays a scene from its start, with nothing left over from before."""
    player.call("ui.console", action="close")
    player.call("ui.palette", action="close")
    player.call("ngin.resume")
    player.call("ngin.session.end")
    player.set_cvar("host.show.grid", False)
    player.set_cvar("host.view_mode", "lit")
    # Otherwise the fog is a little different in each frame.
    player.set_cvar("vtx.volumetric_fog.jitter", False)
    player.set_cvar("vtx.volumetric_fog.temporal_reprojection", False)
    player.call("ngin.session.begin", scene=scene)
    if scene == VALIDATION:
        # The crate has to land first.
        wait_for(lambda: comes_to_rest(player), "the scene is at rest")


def comes_to_rest(player: RemotePlayer) -> bool:
    before = player.picture()
    time.sleep(0.4)
    return same(before, player.picture())


def moves(player: RemotePlayer) -> bool:
    before = player.picture("world-normals")
    time.sleep(0.5)
    return not same(before, player.picture("world-normals"))


def hears(player: RemotePlayer, action: Callable[[], object]) -> list[str]:
    """What the script of the scene logs because of an action."""
    before = len(player.script_lines())
    action()
    player.frames(4)
    return player.script_lines()[before:]


def reason(refused: RefusedError | None) -> str:
    return str(refused) if refused else "NOT REFUSED"


def refused_with(refused: RefusedError | None, code: int) -> bool:
    return refused is not None and refused.code == code


def history(player: RemotePlayer) -> list[str]:
    path = Path(player.data("ngin.console.history.save")["path"])
    return json.loads(path.read_text(encoding="utf-8"))["history"]


# -- Console and palette ----------------------------------------------------


def play_console(player: RemotePlayer, check: Check) -> None:
    begin(player)
    before = history(player)
    game = hears(player, lambda: player.console_line("help ngin.step"))
    check(
        "the console gets the line, the game hears nothing",
        history(player)[-1] == "help ngin.step" and not game,
    )

    def click_and_turn() -> None:
        click_into_scene(player)
        player.key("T")

    game = hears(player, click_and_turn)
    check(
        f"after a click into the scene the game hears {game}",
        game == ["left button", "turning"],
    )

    game = hears(player, lambda: player.console_line("ngin.target_fps"))
    check(
        "opened again, the console has the focus",
        history(player)[-1] == "ngin.target_fps" and not game,
    )

    player.key("Escape")
    game = hears(player, lambda: player.key("T"))
    check(f"one Escape closes it, and the game hears {game}", game == ["not turning"])

    player.call("ui.palette", action="open")
    game = hears(player, lambda: click_into_scene(player))
    check(
        f"with the palette open, a click into the scene is for the game: {game}",
        game == ["left button"],
    )

    def pause_by_palette() -> None:
        player.call("ui.palette", action="open")
        player.frames(3)
        player.type_line("ngin.pause")

    game = hears(player, pause_by_palette)
    check(
        f"opened again, the palette runs the command: {player.state()}",
        player.state() == "paused" and not game,
    )
    player.call("ui.palette", action="close")
    player.call("ngin.resume")
    added = history(player)[len(before) :]
    check(
        f"the history has what was typed: {added}",
        added == ["help ngin.step", "ngin.target_fps"],
    )


def click_into_scene(player: RemotePlayer) -> None:
    width, height = player.picture().size
    player.call("input.mouse.move_to", x=width * 0.9, y=height * 0.9)
    player.call("input.mouse.button", button="left")


# -- Mouse ------------------------------------------------------------------


def play_mouse(player: RemotePlayer, check: Check) -> None:
    begin(player)
    start = player.picture()
    width, height = start.size
    middle = {"x": width // 2, "y": height // 2}
    player.call("input.mouse.move_to", **middle)
    check(
        f"the mouse is where it was moved to: {middle}",
        player.data("input.mouse.position") == middle,
    )

    def drag(distance: int) -> None:
        player.call("input.mouse.button", button="right", action="press")
        for _ in range(10):
            player.call("input.mouse.move_by", dx=distance / 10, dy=0)
        player.call("input.mouse.button", button="right", action="release")

    for distance, where in ((200, "right"), (-200, "left")):
        lines = hears(player, partial(drag, distance))
        moved = sum(float(line.split()[1]) for line in lines if line.startswith("drag"))
        check(f"dragged to the {where}, by {moved:g} pixels", moved == distance)
    check("the way back leads to the same picture", same(start, player.picture()))

    lines = hears(player, lambda: player.call("input.mouse.wheel", dy=3))
    check(
        f"the wheel: {lines}",
        lines == ["wheel 3"] and not same(start, player.picture()),
    )
    player.call("input.mouse.wheel", dy=-3)
    lines = hears(player, lambda: player.call("input.mouse.button", button="middle"))
    check(f"a click: {lines}", lines == ["middle button"])

    # The palette opens in the middle, so it lies under the mouse.
    player.call("ui.palette", action="open")
    player.call("input.mouse.move_to", **middle)
    player.frames(3)
    lines = hears(player, lambda: player.call("input.mouse.button", button="left"))
    check(f"a click on the palette is not for the game: {lines}", lines == [])
    player.call("ui.palette", action="close")


# -- The game, directly -----------------------------------------------------


def play_game(player: RemotePlayer, check: Check) -> None:
    begin(player, PHYSICS)
    time.sleep(2.0)

    def hold(key: str, seconds: float) -> None:
        player.call("input.event", type="key", key=key, state="pressed")
        time.sleep(seconds)
        player.call("input.event", type="key", key=key, state="released")

    log = player.workspace / "logs" / "engine.log"

    def said() -> str:
        return log.read_text(encoding="utf-8", errors="replace")

    before = len(said())
    hold("C", 0.1)
    time.sleep(1.0)
    check(
        "the camera follows the character",
        "[player] walks, followed" in said()[before:],
    )

    def jumps() -> int:
        return said().count("[character] jumps")

    def is_on_the_ground() -> bool:
        """Whether it has landed after the last jump; in the air it cannot jump."""
        return said().rfind("[character] lands") > said().rfind("[character] jumps")

    hold("W", 1.5)
    hold("E", 0.7)
    count = jumps()
    hold("Space", 0.2)
    wait_for(lambda: jumps() > count, "the character jumps", 3.0)
    check("it walks, turns and jumps", True)
    wait_for(is_on_the_ground, "the character lands")

    player.call("ui.console", action="open")
    player.frames(3)
    count = jumps()
    hold("Space", 0.2)
    time.sleep(0.5)
    check(
        "with the console open, an input event reaches the game", jumps() == count + 1
    )
    wait_for(is_on_the_ground, "the character lands")
    player.key("Space")
    time.sleep(0.5)
    check("a key of the keyboard is for the console", jumps() == count + 1)
    player.call("ui.console", action="close")
    player.frames(3)
    player.key("Space")
    time.sleep(0.5)
    check("and with the console closed, for the game", jumps() == count + 2)

    refused = player.refusal("input.event", type="key", key="W")
    check(
        f"an incomplete event: {reason(refused)}", refused_with(refused, WRONG_VALUES)
    )


# -- Sessions and time ------------------------------------------------------


def play_sessions(player: RemotePlayer, check: Check) -> None:
    player.call("ngin.session.end")
    check("stop: the session has ended", player.state() == "session_ended")
    time.sleep(1.5)
    begin(player)
    check("play: the scene is there", player.state() == "scene_loaded")
    player.key("T")
    check("the cube turns", moves(player))

    player.call("ngin.pause")
    player.frames(3)
    paused = player.picture("world-normals")
    check("pause: not one pixel changes", not moves(player))
    pictures = [paused]
    steps = 8
    for _ in range(steps):
        ran = player.data("ngin.step", frames=FRAMES_PER_ROUND // steps)["ran"]
        pictures.append(player.picture("world-normals"))
        time.sleep(0.3)
        if ran != FRAMES_PER_ROUND // steps:
            check(f"a step ran {ran} frames", False)
    each_moved = all(not same(one, other) for one, other in pairwise(pictures))
    check(
        f"{steps} steps turn the cube once around, to the pixel",
        each_moved and same(paused, pictures[-1]),
    )
    player.call("ngin.resume")
    check("resume: the cube turns", moves(player))

    slow = player.send("ngin.step", frames=100_000)
    jobs = player.data("cmd.jobs")
    job = next(
        (entry["job"] for entry in jobs if entry["command"] == "ngin.step"), None
    )
    player.call("cmd.cancel", job=job)
    called_off = None
    try:
        player.answer(slow)
    except RefusedError as error:
        called_off = error
    check(
        f"a long step is called off: {reason(called_off)}",
        refused_with(called_off, CALLED_OFF),
    )
    player.call("ngin.resume")

    refused = player.refusal("ngin.session.begin", scene=VALIDATION)
    check(
        f"play while it plays: {reason(refused)}",
        refused_with(refused, COMMAND_FAILED) and moves(player),
    )
    player.call("ngin.session.end")
    refused = player.refusal("ngin.session.begin", scene=MODEL)
    code = refused.data.get("code") if refused else None
    check(f"a model on its own: {reason(refused)}", code == "player.model_scene")
    time.sleep(1.5)
    refused = player.refusal("ngin.session.begin", scene=NO_SCENE)
    state = refused.data.get("state") if refused else None
    check(f"a scene that is not there: {reason(refused)}", state == "scene_failed")
    time.sleep(1.5)
    begin(player)
    check("play: the scene is back", player.state() == "scene_loaded")


# -- Window and views -------------------------------------------------------


def play_views(player: RemotePlayer, check: Check) -> None:
    begin(player)
    lit = player.picture()
    size = lit.size
    player.set_cvar("host.show.grid", True)
    player.frames(3)
    check("the grid is there", not same(lit, player.picture()))
    player.set_cvar("host.show.grid", False)

    player.call("host.window.size", width=1280, height=720)
    wait_for(lambda: player.picture().size == (1280, 720), "the window has its size")
    check("the window is smaller: 1280 x 720", True)
    time.sleep(1.0)
    player.call("host.window.mode", mode="borderless")
    wait_for(
        lambda: player.picture().size[0] > size[0], "the window covers the display"
    )
    check(f"it covers its display: {player.picture().size}", True)
    time.sleep(1.5)
    player.call("host.window.mode", mode="windowed")
    player.call("host.window.size", width=size[0], height=size[1])
    wait_for(lambda: player.picture().size == size, "the window is back")
    wait_for(lambda: same(lit, player.picture()), "the picture is back")
    check(f"it is back, with the same picture: {size}", True)

    shown = {"lit": lit}
    for mode in ("wireframe", "world-normals"):
        player.set_cvar("host.view_mode", mode)
        time.sleep(1.0)
        shown[mode] = player.picture()
        check(
            f"{mode} is another picture",
            all(
                not same(shown[mode], other)
                for name, other in shown.items()
                if name != mode
            ),
        )
    player.set_cvar("host.view_mode", "lit")
    player.frames(3)
    check("lit again, the same to the pixel", same(lit, player.picture()))

    unnamed = Path(player.data("host.snapshot")["path"])
    named = Path(
        player.data("host.snapshot", path="wireframe.png", mode="wireframe")["path"]
    )
    captures = player.workspace / "captures"
    with Image.open(named) as image:
        is_wire = same(image.convert("RGB"), shown["wireframe"])
    check(
        f"pictures are saved: {unnamed.name}, {named.name}",
        unnamed.parent == captures == named.parent and is_wire,
    )


# -- Debug UI: every mode, flag and overlay, by command -----------------------


def play_debug_ui(player: RemotePlayer, check: Check) -> None:
    begin(player)
    lit = player.picture()

    seen: dict[bytes, str] = {}
    for mode in player.data("cvar.get", name="host.view_mode")["allowed_values"]:
        player.set_cvar("host.view_mode", mode)
        time.sleep(LOOK)
        picture = player.picture()
        twin = seen.setdefault(picture.tobytes(), mode)
        is_right = player.cvar("host.view_mode") == mode and twin == mode
        check(
            f"host.view_mode {mode}", is_right and same(picture, player.picture(mode))
        )
    player.set_cvar("host.view_mode", "lit")
    player.frames(5)
    check("lit again, the same to the pixel", same(lit, player.picture()))

    for flag in player.data("cvar.list", pattern="host.show."):
        name = flag["name"]
        usual = player.cvar(name)
        player.set_cvar(name, not usual)
        time.sleep(LOOK)
        is_changed = not same(lit, player.picture())
        player.set_cvar(name, usual)
        wait_for(
            lambda: same(lit, player.picture()), f"the picture is back after {name}"
        )
        check(f"{name} {json.dumps(not usual)}, and back", is_changed)

    # The strip has times in no place, so without overlays the window stands still.
    player.set_cvar("host.view_mode", "world-normals")
    player.frames(5)
    plain = player.photograph()
    for name in OVERLAYS:
        player.set_cvar(name, True)
        time.sleep(OVERLAY_LOOK)
        is_shown = not same(plain, player.photograph())
        player.set_cvar(name, False)
        time.sleep(0.3)
        check(f"{name} true, and back", is_shown and same(plain, player.photograph()))
    player.set_cvar("host.ui.visible", False)
    time.sleep(LOOK)
    is_hidden = not same(plain, player.photograph())
    player.set_cvar("host.ui.visible", True)
    time.sleep(0.3)
    check(
        "host.ui.visible false, and back",
        is_hidden and same(plain, player.photograph()),
    )

    player.key("F1")
    player.frames(3)
    is_hidden = player.cvar("host.ui.visible") is False
    player.key("F1")
    player.frames(3)
    check(
        "F1 hides the strip, and shows it",
        is_hidden and player.cvar("host.ui.visible") is True,
    )
    for number, mode in (("2", "wireframe"), ("3", "unlit"), ("4", "lit")):
        player.call("input.key", key="LeftAlt", action="press")
        player.key(number)
        player.call("input.key", key="LeftAlt", action="release")
        time.sleep(LOOK)
        check(f"Alt+{number}: {mode}", player.cvar("host.view_mode") == mode)


# -- Variables and files ----------------------------------------------------


def play_variables(player: RemotePlayer, check: Check) -> None:
    begin(player)
    found = {
        entry["name"]: entry["kind"] for entry in player.data("find", pattern="fps")
    }
    check(
        f"find fps gives {sorted(found)}",
        found.get("ngin.target_fps") == "cvar",
    )
    check(
        "help tells of a command",
        player.data("help", name="ngin.step")["name"] == "ngin.step",
    )
    check(
        "help tells of a variable",
        player.data("help", name="gfx.vsync")["name"] == "gfx.vsync",
    )
    listed = [entry["name"] for entry in player.data("cvar.list", pattern="vsync")]
    check(f"cvar.list vsync gives {listed}", listed == ["gfx.vsync"])
    names = [entry["name"] for entry in player.data("cvar.list")]
    size = len(json.dumps(player.call("cvar.list")))
    check(f"cvar.list: {len(names)} variables, by name", names == sorted(names))
    check(f"cvar.list has {size} characters", size < LIST_LIMIT)

    scripts = player.workspace / "scripts"
    scripts.mkdir(exist_ok=True)
    text = "host.show.grid true\nngin.pause\nngin.resume\n"
    (scripts / "player-validation.txt").write_text(text, encoding="utf-8", newline="\n")
    ran = player.data("exec", path="player-validation.txt")["lines"]
    check(f"exec runs {ran} lines", ran == 3 and player.cvar("host.show.grid") is True)

    name = "scripting.cache_budget_mb"
    usual = player.cvar(name)
    player.set_cvar("ngin.target_fps", 90)
    archive = Path(player.data("ngin.cvars.save")["path"])
    saved = json.loads(archive.read_text(encoding="utf-8"))
    nothing: Json = {}
    entry: Json = next(
        (entry for entry in saved["cvars"] if entry["name"] == "ngin.target_fps"),
        nothing,
    )
    check(f"a variable is saved: {entry}", entry.get("value") == 90)
    # A value that nobody has set by hand follows the file.
    saved["cvars"] = [other for other in saved["cvars"] if other["name"] != name]
    saved["cvars"].append({**entry, "name": name, "value": usual + 8})
    archive.write_text(json.dumps(saved), encoding="utf-8", newline="\n")
    player.call("ngin.cvars.load")
    check(
        f"and loaded: {name} was {usual}, now {player.cvar(name)}",
        player.cvar(name) == usual + 8,
    )
    player.set_cvar(name, usual)
    player.set_cvar("ngin.target_fps", 0)

    kept = history(player)
    loaded = player.data("ngin.console.history.load")["lines"]
    check(f"the history is saved and loaded: {loaded} lines", loaded == len(kept))

    refused = player.refusal("ngin.step", frames="many")
    check(f"a wrong value: {reason(refused)}", refused_with(refused, WRONG_VALUES))
    refused = player.refusal("no.such.command")
    check(f"no such command: {reason(refused)}", refused_with(refused, NO_SUCH_COMMAND))


# -- What the engine tells --------------------------------------------------


def play_statistics(player: RemotePlayer, check: Check) -> None:
    begin(player)
    before = player.picture()
    first = player.data("cntt.dump_stats", scope="cache")["cache"]["entries"]
    player.call("cntt.trim_cache")
    left = player.data("cntt.dump_stats", scope="cache")["cache"]["entries"]
    player.call("cntt.reset_stats")
    check(
        f"a trim: {first} entries, then {left}; the picture is the same",
        0 < left <= first and same(before, player.picture()),
    )

    def menu() -> None:
        for state in ("pressed", "released") * 2:
            player.call("input.event", type="key", key="Tab", state=state)
            player.frames(2)

    lines = hears(player, menu)
    check(
        f"after it, the menu still works: {lines}",
        lines == ["menu open", "menu closed"],
    )

    video = player.data("gfx.memory.stats")["video"]
    draws = player.data("vtx.residency.stats")["draws"]
    check(
        f"graphics: {video['resource_bytes'] // 10**6} MB, "
        f"{draws['ready']} draws, {draws['failed']} failed",
        video["resource_bytes"] > 0 and draws["ready"] > 0 and draws["failed"] == 0,
    )
    bodies = player.data("phys.stats")["bodies"]
    check(f"physics: {bodies} bodies", bodies == 2)
    scripts = player.data("scripting.stats")
    check(
        f"scripts: {scripts['compilations_succeeded']} compiled, "
        f"{scripts['compilations_failed']} failed",
        scripts["compilations_succeeded"] == scripts["compilations_started"]
        and scripts["compilations_failed"] == 0,
    )
    mounts = player.data("scripting.list_mounts")
    check(
        f"mounts: {[mount['name'] for mount in mounts]}",
        [mount["name"] for mount in mounts if mount["exists"]] == ["Showcase"],
    )
    player.call("scripting.flush_cache")
    count = len(player.script_lines())
    player.call("scripting.reload_all")
    wait_for(lambda: len(player.script_lines()) > count, "the script starts again")
    check("the script is reloaded", player.script_lines()[count:] == ["ready"])
    captures = player.data("gfx.capture.status")
    check(
        "captures: no program for them, and none is named",
        captures["available"] is False and "provider" not in captures,
    )


# -- The connection ----------------------------------------------------------


def play_connection(player: RemotePlayer, check: Check) -> None:
    begin(player)
    names = [entry["name"] for entry in player.data("cmd.list")]
    size = len(json.dumps(player.call("cmd.list")))
    check(f"cmd.list: {len(names)} commands in {size} characters", size < LIST_LIMIT)
    described = [player.data("cmd.describe", name=name) for name in names]
    is_complete = all("params" in entry and "enabled" in entry for entry in described)
    check("cmd.describe tells of each of them", is_complete)
    longest = max(described, key=lambda entry: len(json.dumps(entry)))
    size = len(json.dumps(longest))
    check(
        f"the longest is {longest['name']}, with {size} characters",
        size < DESCRIPTION_LIMIT,
    )
    refused = player.refusal("cmd.describe", name="ngin.stepp")
    check(f"and of no other: {reason(refused)}", refused_with(refused, NO_SUCH_COMMAND))

    topics = ["lifecycle", "command"]
    player.call("rpc.subscribe", topics=topics)
    player.pushed.clear()
    player.call("ngin.pause")
    player.call("ngin.resume")
    wait_for(
        lambda: bool(player.call("cmd.jobs")) and len(states(player)) == 2, "events"
    )
    check(
        f"events come by themselves: {states(player)}",
        states(player) == ["paused", "resumed"],
    )
    left = player.call("rpc.unsubscribe", topics=topics)["topics"]
    player.pushed.clear()
    player.call("ngin.pause")
    player.call("ngin.resume")
    player.frames(5)
    check("and no longer, when they are not wanted", left == [] and not player.pushed)

    slow = player.send("ngin.step", frames=100_000)
    is_cancelled = player.call("rpc.cancel", id=slow)["cancelled"]
    called_off = None
    try:
        player.answer(slow)
    except RefusedError as error:
        called_off = error
    check(
        f"a request is called off: {reason(called_off)}",
        is_cancelled and refused_with(called_off, CALLED_OFF),
    )
    player.call("ngin.resume")
    refused = player.refusal("__oxgn_lua_log", level="info", message="hello")
    check("a line of a script for the console", refused is None)
    check_reconnect(player, check)


def check_reconnect(player: RemotePlayer, check: Check) -> None:
    """What a client has started goes on without it, and it can read what it missed."""

    def is_stepping() -> bool:
        return any(job["command"] == "ngin.step" for job in player.data("cmd.jobs"))

    player.call("rpc.subscribe", topics=["lifecycle"])
    _, seen = player.events("command")
    player.send("ngin.step", frames=STEPS_ALONE)
    wait_for(is_stepping, "the steps have begun")
    player.reconnect()
    check("back again, the steps that were begun go on", is_stepping())
    wait_for(lambda: not is_stepping(), "the steps are done")
    missed = [
        event["data"]["status"]
        for event in player.events("command", since=seen)[0]
        if event["data"]["commands"][0]["command"] == "ngin.step"
    ]
    check(f"how they ended can be read: {missed}", missed == ["Ok"])
    player.call("ngin.resume")
    player.frames(5)
    check("events come only to who asks again", not player.pushed)


def states(player: RemotePlayer) -> list[str]:
    """What the `lifecycle` events say that have come by themselves."""
    return [
        event["data"]["state"]
        for event in player.pushed
        if event["topic"] == "lifecycle"
    ]


# -- Scripts ----------------------------------------------------------------


def play_scripts(player: RemotePlayer, check: Check) -> None:
    begin(player)
    listed = player.data("scripting.list", frames=10)
    names = [entry["script"] for entry in listed["scripts"]]
    check(
        f"the scripts of the scene: {names}, {listed['ms_per_frame']:.3f} ms a frame",
        listed["count"] == 1 and listed["scripts"][0]["state"] == "running",
    )
    node = listed["scripts"][0]["node"]

    lines = len(player.script_lines())
    restarted = player.data("scripting.restart", node=node)
    wait_for(lambda: len(player.script_lines()) > lines, "the script starts again")
    check(
        f"the script of {node} starts anew",
        [entry["node"] for entry in restarted] == [node]
        and player.script_lines()[lines:] == ["ready"],
    )

    player.call("input.event", type="key", key="T", state="pressed")
    player.call("input.event", type="key", key="T", state="released")
    profile = player.data("scripting.profile", frames=30)
    hot = profile["lines"][0]
    check(
        f"most time goes to line {hot['line']} of {hot['script']}",
        profile["ms_per_frame"] > 0 and bool(profile["api_calls"]),
    )
    memory = player.data("scripting.memory", collect=True)
    check(
        f"scripts hold {memory['bytes'] // 1024} KiB",
        0 < sum(entry["bytes"] for entry in memory["scripts"]) <= memory["bytes"],
    )

    found = player.data("scripting.api", text="quat_normalize")["found"]
    check(
        f"the script API is searched: {found[0]['name']}{found[0]['type']}",
        found[0]["name"] == "oxygen.math.quat_normalize" and "comment" in found[0],
    )
    refused = player.refusal("scripting.api", text="xyzzy")
    check(f"and has no {reason(refused)}", refused_with(refused, COMMAND_FAILED))

    since = player.events("log")[1]
    player.call(
        "scripting.trace", function="math.normalize_angle_deg", seconds=5, lines=3
    )
    player.call(
        "scripting.run",
        text='oxygen.log.info("[validation] " .. oxygen.math.normalize_angle_deg(0))',
    )
    player.call("scripting.trace")
    logged = [event["data"]["text"] for event in player.events("log", since=since)[0]]
    check(
        "code runs, and the trace shows its call",
        player.script_lines()[-1] == "0"
        and any("oxygen.math.normalize_angle_deg(0)" in text for text in logged),
    )
    is_told = all(
        player.refusal(method, **values) is None
        for method, values in (
            ("scripting.inspect", {"node": node}),
            ("scripting.events", {}),
        )
    )
    check("a script and the events can be looked into", is_told)


# -- Captures ---------------------------------------------------------------


def play_captures(player: RemotePlayer, check: Check) -> None:
    begin(player)
    status = player.data("gfx.capture.status")
    check(f"{status['provider']} is available", status["available"] is True)
    folder = player.workspace / "captures"

    def written() -> dict[str, int]:
        return {path.name: path.stat().st_size for path in folder.glob("*.rdc")}

    def new_file(before: dict[str, int]) -> str:
        """The name of the capture that is new, once it is complete."""

        def is_complete() -> bool:
            now = written()
            time.sleep(0.3)
            return len(now) > len(before) and now == written()

        wait_for(is_complete, "the capture is written")
        name = next(name for name in written() if name not in before)
        return (
            name
            if (folder / name).read_bytes()[:4] == b"RDOC"
            else f"{name} IS NO CAPTURE"
        )

    before = written()
    player.call("gfx.capture.frame")
    name = new_file(before)
    check(f"one frame: {name}", name.endswith(".rdc"))
    before = written()
    player.call("gfx.capture.begin")
    player.call("gfx.capture.end")
    name = new_file(before)
    check(f"from begin to end: {name}", name.endswith(".rdc"))
    before = written()
    player.call("gfx.capture.begin")
    player.call("gfx.capture.discard")
    time.sleep(1.0)
    check("a capture that is discarded writes nothing", written() == before)
    refused = player.refusal("gfx.capture.end")
    check(
        f"an end without a begin: {reason(refused)}",
        refused_with(refused, COMMAND_FAILED),
    )
    before_ui = window.programs("qrenderdoc.exe")
    player.call("gfx.capture.open_ui")
    wait_for(lambda: window.programs("qrenderdoc.exe") > before_ui, "RenderDoc opens")
    time.sleep(3.0)
    opened = window.programs("qrenderdoc.exe") - before_ui
    for pid in opened:
        window.end_program(pid)
    check("RenderDoc opens, and is closed again", len(opened) == 1)


SCENARIOS = (
    Scenario(
        "console",
        (
            "The console opens, and a line is typed into it.",
            "The mouse clicks into the scene. The cube on the left turns.",
            "The console gets the focus back, and a second line. Escape closes it.",
            "The command palette opens, and pauses the game.",
        ),
        play_console,
    ),
    Scenario(
        "mouse",
        (
            "The pointer goes to the middle of the window.",
            "The blue cube is dragged to the right, and back.",
            "The wheel makes it bigger, and smaller again.",
            "The command palette opens under the mouse, and is clicked on.",
        ),
        play_mouse,
    ),
    Scenario(
        "game",
        (
            "The camera follows a character. It walks, turns and jumps.",
            "The console opens. The character jumps once more, but not a second time.",
        ),
        play_game,
    ),
    Scenario(
        "sessions",
        (
            "The stage is empty. The scene plays, and the cube turns.",
            "It is paused. In 8 steps, the cube turns once around. It goes on.",
            "The window tells why a model, and a missing scene, cannot be played.",
            "The scene is back.",
        ),
        play_sessions,
    ),
    Scenario(
        "views",
        (
            "The window gets smaller, covers its display, and is back.",
            "The scene as wires, as normals, and lit again.",
        ),
        play_views,
    ),
    Scenario(
        "debug-ui",
        (
            "Every view mode, one after the other.",
            "Every show flag goes off, and on again.",
            "Every overlay appears, and goes. The strip is hidden, and shown.",
            "The same with the keys F1, Alt+2, Alt+3 and Alt+4.",
        ),
        play_debug_ui,
    ),
    Scenario("variables", ("The grid appears.",), play_variables),
    Scenario("connection", ("Nothing moves.",), play_connection),
    Scenario("statistics", ("Nothing moves.",), play_statistics),
    Scenario("scripts", ("The cube turns.",), play_scripts),
    Scenario(
        "captures",
        (
            "Nothing moves. RenderDoc counts its captures.",
            "RenderDoc opens, and is closed.",
        ),
        play_captures,
        with_renderdoc=True,
    ),
)
