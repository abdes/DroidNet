# pyright: strict
"""Run a program in this terminal, and leave Ctrl+C to it."""

from __future__ import annotations

import signal
import subprocess
import sys
import threading
import time
from collections.abc import Mapping, Sequence
from dataclasses import dataclass
from enum import Enum
from pathlib import Path
from types import FrameType


class Stop(Enum):
    BY_PERSON = "Stopped"
    TOO_LONG = "Stopped: it took too long"


@dataclass(frozen=True)
class Ended:
    code: int
    stop: Stop | None = None


def run_in_terminal(
    command: Sequence[str] | str,
    *,
    folder: Path | None = None,
    variables: Mapping[str, str] | None = None,
    seconds: float | None = None,
    end_at_second: bool = False,
    has_window: bool = False,
) -> Ended:
    """Run a program that reads and writes this terminal, until it ends.

    Windows sends Ctrl+C and Ctrl+Break to every program of the terminal. The
    program decides what to do with them; dn waits for it. A second Ctrl+C ends
    it and all that it started, when this is asked for.

    A program with windows has no terminal: what it writes is passed on, and the
    first Ctrl+C ends it, because it does not hear it.
    """
    stops = 0

    def count(number: int, frame: FrameType | None) -> None:
        nonlocal stops
        stops += number == signal.SIGINT

    signals = (signal.SIGINT, signal.SIGBREAK)
    before = [signal.signal(each, count) for each in signals]
    limit = None if seconds is None else time.monotonic() + seconds
    too_long = False
    try:
        with subprocess.Popen(
            command,
            cwd=folder,
            env=variables,
            stdout=subprocess.PIPE if has_window else None,
            stderr=subprocess.STDOUT if has_window else None,
        ) as process:
            passing = _pass_on(process) if process.stdout else None
            while True:
                try:
                    process.wait(0.1)
                    break
                except subprocess.TimeoutExpired:
                    too_long = limit is not None and time.monotonic() > limit
                    enough = stops > (0 if has_window else 1)
                    if too_long or ((end_at_second or has_window) and enough):
                        _end_all(process)
                        break
            if passing:
                passing.join(1)
    finally:
        for each, handler in zip(signals, before, strict=True):
            signal.signal(each, handler)
    stop = Stop.TOO_LONG if too_long else Stop.BY_PERSON if stops else None
    return Ended(process.returncode, stop)


def _pass_on(process: subprocess.Popen[bytes]) -> threading.Thread:
    """Write what a program writes to the terminal, as it comes."""

    def copy() -> None:
        assert process.stdout
        for line in process.stdout:
            sys.stdout.write(
                line.decode("utf-8", errors="replace").replace("\r\n", "\n")
            )
            sys.stdout.flush()

    thread = threading.Thread(target=copy, daemon=True)
    thread.start()
    return thread


def _end_all(process: subprocess.Popen[bytes]) -> None:
    subprocess.run(
        ["taskkill", "/PID", str(process.pid), "/T", "/F"],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        check=False,
    )
    process.wait()
