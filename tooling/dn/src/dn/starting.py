# pyright: strict
"""Start built programs."""

from __future__ import annotations

import json
import subprocess
from typing import Any, cast

from .outputs import Program
from .processes import run_in_terminal


class Starter:
    def __init__(self) -> None:
        self._started: list[tuple[str, subprocess.Popen[bytes]]] = []

    def start(self, program: Program, arguments: str) -> int:
        """Start it. One without windows keeps the terminal until it ends."""
        command = f'"{program.file}" {arguments}'.rstrip()
        if not program.has_window:
            return run_in_terminal(command).code
        flags = subprocess.CREATE_NEW_PROCESS_GROUP
        process = subprocess.Popen(
            command, cwd=program.file.parent, creationflags=flags
        )
        self._started.append((program.file.stem, process))
        return 0

    def ended_badly(self) -> list[str]:
        """Return a line for each program that ended with an error since last time."""
        lines: list[str] = []
        for entry in list(self._started):
            name, process = entry
            code = process.poll()
            if code is None:
                continue
            self._started.remove(entry)
            if code:
                lines.append(f"{name} ended with code 0x{code & 0xFFFFFFFF:08X}.")
        return lines


def usual_arguments(program: Program) -> str:
    """Return the arguments that Visual Studio gives it, from launchSettings.json."""
    folder = program.project.path.parent
    file = folder / "Properties/launchSettings.json"
    if not file.is_file():
        return ""
    settings = cast(dict[str, Any], json.loads(file.read_text(encoding="utf-8-sig")))
    profiles = cast(dict[str, dict[str, Any]], settings.get("profiles", {}))
    for profile in profiles.values():
        if profile.get("commandName") == "Project":
            return str(profile.get("commandLineArgs", ""))
    return ""
