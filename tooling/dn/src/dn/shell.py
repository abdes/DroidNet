# pyright: strict
"""Run a command of the person's own shell, in the same terminal."""

from __future__ import annotations

import base64
import os
import shutil

from .processes import run_in_terminal


def run_in_shell(command: str) -> None:
    """Run one command, or open the shell itself when there is none.

    One command starts without the profile, so it is quick. The open shell has it.
    """
    powershell = shutil.which("pwsh")
    if powershell and command:
        # Encoded, so that every character arrives as it was typed.
        encoded = base64.b64encode(command.encode("utf-16-le")).decode("ascii")
        line = [powershell, "-NoLogo", "-NoProfile", "-EncodedCommand", encoded]
    elif powershell:
        line = [powershell, "-NoLogo"]
    else:
        prompt = os.environ["COMSPEC"]
        line = f'{prompt} /s /c "{command}"' if command else prompt

    run_in_terminal(line)
