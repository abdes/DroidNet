# pyright: strict
"""Plays scenarios in a real Oxygen.Player, by remote control. See README.md."""

import argparse
import json
import subprocess
import sys
import traceback
from datetime import datetime
from pathlib import Path

from remote_player import PlayerProgram, RemotePlayer
from scenarios import SCENARIOS, VALIDATION, Scenario

ENGINE = Path(__file__).resolve().parents[5]
SHOWCASE = ENGINE / "Examples" / "Showcase"
EXAMPLES = ("PlayerValidation", "PhysicsDomains")
RENDERDOC = Path(r"C:\Program Files\RenderDoc\renderdoc.dll")


def parse() -> argparse.Namespace:
    names = [scenario.name for scenario in SCENARIOS]
    parser = argparse.ArgumentParser(
        description=__doc__, epilog=f"scenarios: {', '.join(names)}"
    )
    parser.add_argument(
        "scenarios",
        nargs="*",
        metavar="scenario",
        help="what to play; all when none is given",
    )
    parser.add_argument(
        "--build",
        type=Path,
        default=ENGINE / "out" / "build-ninja",
        help="the build tree",
    )
    parser.add_argument(
        "--config", default="Release", help="the configuration of the build"
    )
    parser.add_argument(
        "--output",
        type=Path,
        default=ENGINE / "out" / "player-e2e",
        help="gets one folder for each run",
    )
    parser.add_argument(
        "--display", type=int, default=1, help="the display that the window is on"
    )
    parser.add_argument(
        "--renderdoc", type=Path, default=RENDERDOC, help="the library of RenderDoc"
    )
    parser.add_argument(
        "--join", type=int, metavar="PID", help="play in a player that runs already"
    )
    parser.add_argument(
        "--keep-open", action="store_true", help="leave the player open at the end"
    )
    parser.add_argument(
        "--ask",
        action="store_true",
        help="tell what comes, and wait for Return before each scenario",
    )
    options = parser.parse_args()
    unknown = set(options.scenarios) - set(names)
    if unknown:
        parser.error(
            f"no such scenario: {', '.join(sorted(unknown))}; "
            f"there are {', '.join(names)}"
        )
    return options


def cook(options: argparse.Namespace, folder: Path) -> Path:
    """Cooks the examples that the scenarios play, and gives their cooked root."""
    cooked = folder / "cooked"
    command = [
        str(options.build / "bin" / options.config / "Oxygen.Cooker.ImportTool.exe"),
        "--no-tui",
        "--quiet",
        "--cooked-root",
        str(cooked),
        "batch",
    ]
    for name in EXAMPLES:
        command += [
            "--manifest",
            str(SHOWCASE / "Manifests" / f"{name}.import-manifest.json"),
        ]
    engine_pak = ENGINE / "bin" / "Oxygen" / options.config / "engine.pak"
    command += [
        "--cooked-context-root",
        str(engine_pak),
        "--report",
        str(folder / "cook-report.json"),
    ]
    subprocess.run(command, check=True)
    return cooked


def start(
    options: argparse.Namespace, folder: Path, cooked: Path, *, with_renderdoc: bool
) -> RemotePlayer:
    launch_file = folder / "launch.json"
    launch = {
        "schema_version": 6,
        "mounts": [str(cooked)],
        "scene": VALIDATION,
        "source_mounts": {"Showcase": str(SHOWCASE / "Content")},
        "window": {
            "title": "Oxygen Player: end-to-end",
            "mode": "windowed",
            "width": 1600,
            "height": 900,
        },
    }
    launch_file.write_text(json.dumps(launch, indent=2), encoding="utf-8", newline="\n")
    more = [
        "--capture-provider",
        "renderdoc",
        "--capture-load",
        "path",
        "--capture-library",
        str(options.renderdoc),
    ]
    return RemotePlayer.start(
        PlayerProgram(
            executable=options.build / "bin" / options.config / "Oxygen.Player.exe",
            launch_file=launch_file,
            workspace=folder
            / ("workspace-renderdoc" if with_renderdoc else "workspace"),
            options=more if with_renderdoc else [],
            display=options.display,
        )
    )


def play(player: RemotePlayer, scenario: Scenario, *, ask: bool) -> int:
    """Plays one scenario, and gives the number of its faults."""
    print(f"\n{scenario.name}")
    if ask:
        for number, line in enumerate(scenario.shows, 1):
            print(f"  {number}. {line}")
        input("  Return starts it. ")
    if player.wire:
        player.wire.title(scenario.name)
    results: list[bool] = []

    def check(what: str, is_right: bool) -> None:
        results.append(is_right)
        print(f"  {'PASS' if is_right else 'FAIL'}  {what}", flush=True)

    try:
        scenario.play(player, check)
    except Exception as error:
        check(f"it broke off: {error}", False)
        traceback.print_exc()
    return results.count(False)


def run(options: argparse.Namespace) -> int:
    chosen = [
        scenario
        for scenario in SCENARIOS
        if not options.scenarios or scenario.name in options.scenarios
    ]
    if options.join:
        player = RemotePlayer.join(options.join)
        faults = sum(play(player, scenario, ask=options.ask) for scenario in chosen)
        return finish(player, faults, keep_open=True)
    folder: Path = options.output / datetime.now().strftime("%Y%m%d-%H%M%S")
    folder.mkdir(parents=True)
    cooked = cook(options, folder)
    faults = 0
    used: set[str] = set()
    offered: set[str] = set()
    for with_renderdoc in (False, True):
        group = [
            scenario for scenario in chosen if scenario.with_renderdoc is with_renderdoc
        ]
        if not group:
            continue
        player = start(options, folder, cooked, with_renderdoc=with_renderdoc)
        faults += sum(play(player, scenario, ask=options.ask) for scenario in group)
        offered |= {command["name"] for command in player.data("cmd.list")}
        faults = finish(player, faults, keep_open=options.keep_open)
        used |= player.used
    if not options.scenarios:
        faults += tell_what_is_left(
            offered - used - {"ngin.quit"} if options.keep_open else offered - used
        )
    print(f"\n{faults} faults. Everything is in {folder}")
    return faults


def finish(player: RemotePlayer, faults: int, *, keep_open: bool) -> int:
    if keep_open:
        player.close()
        print(f"\nThe player stays open: --join {player.pid}")
        return faults
    code = player.quit()
    print(f"\nThe player has ended with exit code {code}")
    return faults + (code != 0)


def tell_what_is_left(left: set[str]) -> int:
    """A command that no scenario runs is a fault."""
    if left:
        print(f"\nFAIL  no scenario runs {', '.join(sorted(left))}")
    return len(left)


if __name__ == "__main__":
    sys.exit(1 if run(parse()) else 0)
