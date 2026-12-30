# ===-----------------------------------------------------------------------===#
# Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
# copy at https://opensource.org/licenses/BSD-3-Clause.
# SPDX-License-Identifier: BSD-3-Clause
# ===-----------------------------------------------------------------------===#

"""Measures the script API in the player, and compares it with the baseline.

It cooks the ScriptBenchmarks example and plays it. The example has a script with
benchmarks for each module that has been migrated.

    python run.py                     compare with the baseline
    python run.py --save              make the results the baseline
    python run.py --mode debug        only one of the two modes
"""

from __future__ import annotations

import argparse
import json
import os
import platform
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ENGINE = HERE.parents[3]
BASELINE = HERE / "baseline.json"
SHOWCASE = ENGINE / "Examples/Showcase"
EXAMPLE = "Scenes/ScriptBenchmarks"
#: Seconds. One run takes about twenty.
LONGEST_RUN = 60
#: What is shown of the log when the player gives no reason.
LINES_OF_THE_END = 15
#: A change is worth a look when it is larger than what two runs differ by.
NOTABLE_SHARE = 0.15
NOTABLE_NS = 5.0

#: Nanoseconds for each benchmark of each module.
Results = dict[str, dict[str, float]]


def modules_without_benchmarks() -> list[str]:
    """Modules that the generator writes bindings for, and nobody measures."""
    generated = (HERE.parent / "Api").glob("*/Generated.*.h")
    scripts = SHOWCASE / "Content" / EXAMPLE
    modules = sorted({path.parent.name for path in generated})
    return [name for name in modules if not (scripts / f"{name}.lua").is_file()]


def cook(config: str, folder: Path) -> Path:
    """Cooks the example, and gives its cooked root."""
    cooked = folder / "cooked"
    subprocess.run(
        [
            str(ENGINE / f"out/build-ninja/bin/{config}/Oxygen.Cooker.ImportTool.exe"),
            *("--no-tui", "--quiet", "--cooked-root", str(cooked), "batch"),
            "--manifest",
            str(SHOWCASE / "Manifests/ScriptBenchmarks.import-manifest.json"),
            *("--report", str(folder / "cook-report.json")),
        ],
        check=True,
    )
    return cooked


def play(config: str, mode: str, cooked: Path) -> Results:
    """Plays the example once."""
    build = ENGINE / "out/build-ninja"
    with tempfile.TemporaryDirectory() as folder:
        launch = Path(folder) / "launch.json"
        launch.write_text(
            json.dumps(
                {
                    "schema_version": 5,
                    "mounts": [str(cooked)],
                    "scene": f"/Showcase/{EXAMPLE}/ScriptBenchmarks.oscene",
                    "source_mounts": {"Showcase": str(SHOWCASE / "Content")},
                    "window": {"title": "Script benchmarks"},
                }
            ),
            encoding="utf-8",
        )
        player = subprocess.Popen(
            [
                *(str(build / f"bin/{config}/Oxygen.Player.exe"), "--launch"),
                *(str(launch), "-w", "320x180", "--fps", "0", "--vsync=false"),
                *("--workspace", str(Path(folder) / "workspace")),
                f"--optimize-scripts={str(mode == 'optimized').lower()}",
            ],
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            env={
                **os.environ,
                "SDL_WINDOW_ACTIVATE_WHEN_SHOWN": "0",
                "SDL_WINDOW_ACTIVATE_WHEN_RAISED": "0",
            },
            creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0),
        )
        try:
            output, _ = player.communicate(timeout=LONGEST_RUN)
        except subprocess.TimeoutExpired:
            # The player stays open when a scene cannot be played.
            player.kill()
            output, _ = player.communicate()
    log = output.decode("utf-8", errors="replace")
    errors = re.findall(r"error\[.*(?:\n.*){0,4}", log)
    results: Results = {}
    for module, name, value in re.findall(r"BENCH\|(\w+)\|([^|\n]+)\|([^|\n]+)\|", log):
        try:
            results.setdefault(module, {})[name] = float(value)
        except ValueError:
            errors.append(f"{module}, {name}: {value}")
    if errors or "BENCH done" not in log:
        told = errors or log.splitlines()[-LINES_OF_THE_END:]
        raise SystemExit("The benchmarks did not finish.\n" + "\n".join(told))
    return results


def measure(config: str, mode: str, cooked: Path, repeat: int) -> Results:
    """The best of several runs, since only noise makes one slower."""
    best = play(config, mode, cooked)
    for _ in range(repeat - 1):
        for module, results in play(config, mode, cooked).items():
            for name, ns in results.items():
                best[module][name] = min(ns, best[module][name])
    return best


def report(results: dict[str, float], baseline: dict[str, float]) -> None:
    """Prints each benchmark beside its baseline."""
    width = max(map(len, results))
    print(f"  {'ns per call':<{width}}{'baseline':>10}{'now':>9}")
    for name, ns in results.items():
        before = baseline.get(name)
        change = ""
        if before is not None and abs(ns - before) > max(
            NOTABLE_NS, before * NOTABLE_SHARE
        ):
            change = f"  {ns / before - 1:+.0%} {'SLOWER' if ns > before else 'faster'}"
        shown = "-" if before is None else f"{before:.0f}"
        print(f"  {name:<{width}}{shown:>10}{ns:>9.0f}{change}")
    for name in baseline.keys() - results.keys():
        print(f"  {name}: is in the baseline, and is not measured any more")


def main() -> int:
    """Measures, reports, and saves when asked to."""
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    parser.add_argument("--mode", choices=("debug", "optimized"))
    parser.add_argument("--config", default="Release")
    parser.add_argument("--repeat", type=int, default=3)
    parser.add_argument("--save", action="store_true")
    args = parser.parse_args()
    if missing := modules_without_benchmarks():
        parser.error(f"write benchmarks for: {', '.join(missing)}")

    baseline = (
        json.loads(BASELINE.read_text(encoding="utf-8")) if BASELINE.is_file() else {}
    )
    if baseline and baseline["processor"] != platform.processor():
        print(f"The baseline is of another machine: {baseline['processor']}")
    known = baseline.get("ns_per_call", {})
    with tempfile.TemporaryDirectory() as folder:
        cooked = cook(args.config, Path(folder))
        for mode in (args.mode,) if args.mode else ("debug", "optimized"):
            results = measure(args.config, mode, cooked, args.repeat)
            for module, own in results.items():
                print(f"\n{module}, {mode}")
                report(own, known.get(mode, {}).get(module, {}))
            if args.save:
                known[mode] = results
    if args.save:
        text = json.dumps(
            {
                "processor": platform.processor(),
                "config": args.config,
                "ns_per_call": known,
            },
            indent=2,
        )
        BASELINE.write_text(text + "\n", encoding="utf-8", newline="\n")
        print(f"\nSaved {BASELINE.name}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
