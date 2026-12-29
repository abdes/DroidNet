"""Prepare clangd databases from CMake's commands, without changing any flags.

Run after generation by CMake Tools' post-configure task or build-tree.ps1.
Each build tree/configuration owns its output, so configuring another tree never
selects an editor configuration.

Every build runs it with --select, which puts the database of the configuration
being built in `out/clangd`. An editor that cannot ask CMake for the current
configuration, such as Zed, gives clangd that one folder.

The build runs it from source: it may use nothing outside the standard library.
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path
from typing import Any

from .files import atomic_write

# One entry of compile_commands.json, as CMake wrote it.
CompileCommand = dict[str, Any]


def read_cache(path: Path) -> dict[str, str]:
    values: dict[str, str] = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        if not line or line.startswith(("//", "#")):
            continue
        key, separator, value = line.partition("=")
        if separator:
            values[key.partition(":")[0]] = value
    return values


def split_commands(
    commands: list[CompileCommand], configurations: list[str], multi_config: bool
) -> dict[str, list[CompileCommand]]:
    """Use the configuration segment of CMake's Ninja object output paths.

    Unknown output layouts are errors, never guessed or assigned to every
    configuration. Keep duplicate source entries belonging to distinct targets.
    """
    result: dict[str, list[CompileCommand]] = {config: [] for config in configurations}
    # CMake 4.2 supports both named FULL directories and hashed SHORT ones.
    output_pattern = re.compile(
        r"(?:^|/)(?:CMakeFiles/[^/]+\.dir|\.o/[0-9a-fA-F]+)/([^/]+)/"
    )
    for command in commands:
        if (
            not isinstance(command, dict)
            or not all(
                isinstance(command.get(key), str) for key in ("file", "directory")
            )
            or not (
                isinstance(command.get("command"), str)
                or isinstance(command.get("arguments"), list)
            )
        ):
            raise ValueError("Invalid compilation database entry")
        if multi_config:
            output = command.get("output", "")
            match = output_pattern.search(output.replace("\\", "/"))
            if not match or match[1] not in result:
                raise ValueError(
                    f"Cannot determine configuration for {command['file']}: {output!r}"
                )
            config = match[1]
        else:
            config = configurations[0]
        result[config].append(command)
    return result


def write_if_changed(path: Path, data: list[CompileCommand]) -> None:
    encoded = (json.dumps(data, indent=2, ensure_ascii=False) + "\n").encode("utf-8")
    write_bytes_if_changed(path, encoded)


def write_bytes_if_changed(path: Path, encoded: bytes) -> bool:
    """Replace the file at once, unless it holds `encoded`; returns whether it did."""
    if path.is_file() and path.read_bytes() == encoded:
        return False
    path.parent.mkdir(parents=True, exist_ok=True)
    atomic_write(path, encoded, 0o644)
    return True


def prepare(build_directory: str | Path) -> dict[str, int]:
    build = Path(build_directory).resolve()
    cache = read_cache(build / "CMakeCache.txt")
    generator = cache.get("CMAKE_GENERATOR")
    if generator not in ("Ninja", "Ninja Multi-Config"):
        raise ValueError(
            "VS Code/clangd requires a Ninja build tree; "
            "VS trees belong to Visual Studio"
        )
    multi = generator == "Ninja Multi-Config"
    configs = (
        cache.get("CMAKE_CONFIGURATION_TYPES", "").split(";")
        if multi
        else [cache.get("CMAKE_BUILD_TYPE", "")]
    )
    if not configs or any(
        not re.fullmatch(r"[A-Za-z0-9_][A-Za-z0-9_.+-]*", c) for c in configs
    ):
        raise ValueError(
            "Select explicit, valid CMake configurations before preparing clangd"
        )
    commands = json.loads((build / "compile_commands.json").read_text(encoding="utf-8"))
    if not isinstance(commands, list) or not commands:
        raise ValueError(
            "CMake produced no compilation commands; configure a compiled target first"
        )
    databases = split_commands(commands, configs, multi)
    # Validate the entire input before publishing any configuration.
    for config, entries in databases.items():
        write_if_changed(build / "clangd" / config / "compile_commands.json", entries)
    return {config: len(entries) for config, entries in databases.items()}


def selection(build: Path) -> Path | None:
    """The database an editor follows: beside the tree, in the `out` of its checkout.

    A tree elsewhere, such as one of a Conan package, is no editor's.
    """
    if build.parent.name != "out":
        return None
    return build.parent / "clangd/compile_commands.json"


def select(build_directory: str | Path, config: str) -> bool:
    """Publish the database of `config` in `out/clangd`; returns whether it changed.

    It is a copy: `git worktree remove` cannot delete a junction, and a symbolic
    link needs a privilege on Windows.
    """
    build = Path(build_directory).resolve()
    published = selection(build)
    if published is None:
        return False
    database = build / "clangd" / config / "compile_commands.json"
    return write_bytes_if_changed(published, database.read_bytes())


def main() -> None:
    parser = argparse.ArgumentParser(
        prog="oxytools.clangd_databases", description=__doc__
    )
    parser.add_argument("--build-dir", required=True)
    parser.add_argument(
        "--select",
        metavar="CONFIG",
        help="Only publish this configuration in out/clangd; never fails",
    )
    args = parser.parse_args()
    if args.select:
        try:
            if select(args.build_dir, args.select):
                print(f"[clangd] The editor now sees {args.select}")
        except (OSError, ValueError) as error:
            # What an editor shows is no reason to fail a build.
            print(f"[clangd] warning: {error}", file=sys.stderr)
        return
    try:
        counts = prepare(args.build_dir)
        published = selection(Path(args.build_dir).resolve())
        if published is not None and not published.exists():
            # Nothing is built yet, so an editor starts with the first one.
            select(args.build_dir, next(iter(counts)))
    except (OSError, ValueError) as error:
        parser.exit(1, f"Clangd database preparation failed: {error}\n")
    print(
        "Prepared clangd databases: " + ", ".join(f"{k}={v}" for k, v in counts.items())
    )


if __name__ == "__main__":
    main()
