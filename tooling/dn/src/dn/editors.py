# pyright: strict
"""Open folders in the editor that the person likes."""

from __future__ import annotations

import os
import shutil
import subprocess
from collections.abc import Callable
from pathlib import Path

VISUAL_STUDIO = "vs"
VS_CODE = "vscode"
ZED = "zed"

EDITORS = {
    VISUAL_STUDIO: "open uses Visual Studio, with a solution",
    VS_CODE: "open uses VS Code, with the folder",
    ZED: "open uses Zed, with the folder",
}

NAMES = {VISUAL_STUDIO: "VS", VS_CODE: "VS Code", ZED: "Zed"}


def find(editor: str, which: Callable[[str], str | None] = shutil.which) -> Path | None:
    """Return the program of VS Code or Zed, or None when it is not installed."""
    found = which("code" if editor == VS_CODE else "zed")
    if not found:
        return None
    path = Path(found)
    # The PATH has a script of VS Code, in the folder bin beside the program.
    return path.parents[1] / "Code.exe" if editor == VS_CODE else path


def open_folder(program: Path, folder: Path) -> None:
    # A terminal inside VS Code has this variable, which makes it start as Node.js.
    variables = {k: v for k, v in os.environ.items() if k != "ELECTRON_RUN_AS_NODE"}
    subprocess.Popen(
        [str(program), str(folder)],
        env=variables,
        stdin=subprocess.DEVNULL,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        creationflags=subprocess.CREATE_NEW_PROCESS_GROUP | subprocess.CREATE_NO_WINDOW,
    )
