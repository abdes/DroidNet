# pyright: strict
"""A real Oxygen.Player, driven by remote control."""

import contextlib
import json
import os
import re
import socket
import subprocess
import time
from collections.abc import Callable
from dataclasses import dataclass, field
from datetime import datetime
from io import TextIOWrapper
from pathlib import Path
from typing import Any, Self, TypeAlias

import window
from PIL import Image, ImageChops

Json: TypeAlias = dict[str, Any]
"""A decoded JSON object; its values are only known at run time."""

DISCOVERY = Path(os.environ.get("LOCALAPPDATA", "")) / "Oxygen" / "control"
START_LIMIT = 40.0
ANSWER_LIMIT = 30.0

# The keys that are not named after the character they type.
KEY_NAMES = {
    " ": "Space",
    ".": "Period",
    "_": "Underscore",
    "-": "Minus",
    "/": "Slash",
    "=": "Equals",
    ",": "Comma",
    ":": "Colon",
    '"': "DoubleQuote",
}


class RefusedError(Exception):
    """The player has answered with an error."""

    def __init__(self, error: Json) -> None:
        super().__init__(str(error["message"]))
        self.code = int(error["code"])
        self.data: Json = error.get("data") or {}


class WireLog:
    """Keeps every message of the connection, complete and laid out for reading."""

    def __init__(self, path: Path, *, keep: bool) -> None:
        path.parent.mkdir(parents=True, exist_ok=True)
        self.path = path
        self._file = path.open("a" if keep else "w", encoding="utf-8", newline="\n")

    def title(self, text: str) -> None:
        self._write(f"\n===== {text} =====\n")

    def sent(self, message: Json) -> None:
        self._message("-->", message)

    def received(self, message: Json) -> None:
        self._message("<--", message)

    def close(self) -> None:
        self._file.close()

    def _message(self, sign: str, message: Json) -> None:
        now = datetime.now().strftime("%H:%M:%S.%f")[:-3]
        self._write(
            f"{now} {sign} {json.dumps(message, indent=2, ensure_ascii=False)}\n"
        )

    def _write(self, text: str) -> None:
        self._file.write(text)
        self._file.flush()


@dataclass(frozen=True)
class PlayerProgram:
    """What is started, and with what."""

    executable: Path
    launch_file: Path
    workspace: Path
    options: list[str] = field(default_factory=list[str])
    display: int = 1


class RemotePlayer:
    """One running player.

    ``start`` starts one, and ``join`` connects to one that runs already. The player
    stays open when the connection is closed; ``quit`` ends it.
    """

    def __init__(self, pid: int, process: subprocess.Popen[bytes] | None) -> None:
        discovery: Json = json.loads(
            (DISCOVERY / f"{pid}.json").read_text(encoding="utf-8")
        )
        self.pid = pid
        self.workspace = Path(discovery["workspace"])
        self.used: set[str] = set()
        #: Events that have come by themselves, since they are subscribed to.
        self.pushed: list[Json] = []
        self._process = process
        self._last_id = 0
        self._answers: dict[int, Json] = {}
        self._port = int(discovery["port"])
        self._token = str(discovery["token"])
        self.wire: WireLog | None = None
        self._connect()
        self.wire = WireLog(
            self.workspace / "logs" / "remote-control.log", keep=process is None
        )

    def _connect(self) -> None:
        self._socket = socket.create_connection(("127.0.0.1", self._port), timeout=5)
        self._socket.settimeout(ANSWER_LIMIT)
        self._reader: TextIOWrapper = self._socket.makefile("r", encoding="utf-8")
        # The hello has the token of the connection, so it is not in the log.
        wire, self.wire = self.wire, None
        self.call("rpc.hello", token=self._token, client="player-e2e", json=True)
        self.wire = wire

    def _disconnect(self) -> None:
        self._reader.close()
        self._socket.close()

    def reconnect(self) -> None:
        """Leaves, and comes back as a new client."""
        self._disconnect()
        self._answers.clear()
        self.pushed.clear()
        if self.wire:
            self.wire.title("the connection is closed, and opened again")
        self._connect()

    @classmethod
    def start(cls, program: PlayerProgram) -> Self:
        """Starts a player without giving it the focus, and waits for it."""
        command = [
            str(program.executable),
            "--launch",
            str(program.launch_file),
            "--workspace",
            str(program.workspace),
            "--log-file",
            "engine.log",
            "--control",
            *program.options,
        ]
        quiet = {
            "SDL_WINDOW_ACTIVATE_WHEN_SHOWN": "0",
            "SDL_WINDOW_ACTIVATE_WHEN_RAISED": "0",
        }
        process = subprocess.Popen(
            command,
            env={**os.environ, **quiet},
            stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0),
        )
        wait_for(
            lambda: (
                process.poll() is not None
                or _is_readable(DISCOVERY / f"{process.pid}.json")
            ),
            "the player can be reached",
            START_LIMIT,
        )
        if process.poll() is not None:
            raise RuntimeError(
                f"the player has ended with exit code {process.returncode}"
            )
        if program.display > 1:
            wait_for(
                lambda: window.find(process.pid) is not None, "the player has a window"
            )
            window.move_to_display(window.find(process.pid) or 0, program.display)
        return cls(process.pid, process)

    @classmethod
    def join(cls, pid: int) -> Self:
        return cls(pid, None)

    # -- Requests -----------------------------------------------------------

    def call(self, method: str, **params: Any) -> Json:
        """The answer to a request; raises when it is refused."""
        return self.answer(self.send(method, **params))

    def data(self, method: str, **params: Any) -> Any:
        return self.call(method, **params)["data"]

    def refusal(self, method: str, **params: Any) -> RefusedError | None:
        """Why a command is refused; none when it is not."""
        try:
            self.call(method, **params)
        except RefusedError as refused:
            return refused
        return None

    def send(self, method: str, **params: Any) -> int:
        """Sends a request without waiting, and gives the number for ``answer``."""
        self._last_id += 1
        self.used.add(method)
        message: Json = {
            "jsonrpc": "2.0",
            "id": self._last_id,
            "method": method,
            "params": params,
        }
        self._socket.sendall((json.dumps(message) + "\n").encode())
        if self.wire:
            self.wire.sent(message)
        return self._last_id

    def answer(self, request: int) -> Json:
        while request not in self._answers:
            line = self._reader.readline()
            if not line:
                raise ConnectionError("the player has closed the connection")
            message: Json = json.loads(line)
            if self.wire:
                self.wire.received(message)
            if "id" in message:
                self._answers[message["id"]] = message
            elif message.get("method") == "rpc.event":
                self.pushed.append(message["params"])
        message = self._answers.pop(request)
        if "error" in message:
            raise RefusedError(message["error"])
        return message["result"]

    def events(self, *topics: str, since: int = 0) -> tuple[list[Json], int]:
        """The events of these topics from a number on, and the number to go on with."""
        found: list[Json] = []
        while True:
            batch = self.call(
                "rpc.events", since=since, topics=list(topics), limit=1000
            )
            found += batch["events"]
            since = int(batch["next_seq"])
            if len(batch["events"]) < 1000:
                return found, since

    # -- As a person --------------------------------------------------------

    def key(self, name: str) -> None:
        self.call("input.key", key=name)

    def type_line(self, text: str) -> None:
        for character in text:
            self.key(KEY_NAMES.get(character, character.upper()))
        self.key("Return")

    def console_line(self, text: str) -> None:
        """Opens the console, which also gives it the focus, and types a line."""
        self.call("ui.console", action="open")
        self.frames(3)
        self.type_line(text)
        self.frames(3)

    # -- What it shows and says ---------------------------------------------

    def picture(self, mode: str = "shown") -> Image.Image:
        path = self.workspace / "captures" / "compared.png"
        self.call("host.snapshot", path=path.name, mode=mode)
        with Image.open(path) as image:
            return image.convert("RGB")

    def photograph(self) -> Image.Image:
        """The window as it is shown, with the debug UI, which no picture has."""
        return window.photograph(window.find(self.pid) or 0)

    def frames(self, count: int) -> None:
        """Waits until as many frames have been shown."""
        for _ in range(count):
            self.call("cmd.jobs")

    def cvar(self, name: str) -> Any:
        return self.data("cvar.get", name=name)["value"]

    def set_cvar(self, name: str, value: bool | float | str) -> None:
        self.call("cvar.set", name=name, value=value)

    def state(self) -> str:
        """The last state of the player's `lifecycle` events."""
        return str(self.events("lifecycle")[0][-1]["data"]["state"])

    def script_lines(self) -> list[str]:
        """What the script of the scene PlayerValidation has logged."""
        log = (self.workspace / "logs" / "engine.log").read_text(
            encoding="utf-8", errors="replace"
        )
        return re.findall(r"\[validation\] (.*)", log)

    # -- The end ------------------------------------------------------------

    def quit(self) -> int:
        """Ends the player, and gives its exit code."""
        with contextlib.suppress(ConnectionError):
            self.call("ngin.quit")
        self.close()
        if self._process:
            return self._process.wait(timeout=ANSWER_LIMIT)
        log = self.workspace / "logs" / "engine.log"
        pattern = re.compile(r": exit code (-?\d+)")
        wait_for(
            lambda: (
                pattern.search(log.read_text(encoding="utf-8", errors="replace"))
                is not None
            ),
            "the player ends",
        )
        return int(
            pattern.findall(log.read_text(encoding="utf-8", errors="replace"))[-1]
        )

    def close(self) -> None:
        """Leaves the player as it is, open."""
        self._disconnect()
        if self.wire:
            self.wire.close()


def wait_for(
    is_true: Callable[[], bool], what: str, limit: float = ANSWER_LIMIT
) -> None:
    end = time.monotonic() + limit
    while not is_true():
        if time.monotonic() > end:
            raise TimeoutError(f"after {limit:.0f} seconds, still not: {what}")
        time.sleep(0.02)


def same(one: Image.Image, other: Image.Image) -> bool:
    """Whether two pictures are the same to the pixel."""
    return (
        one.size == other.size and ImageChops.difference(one, other).getbbox() is None
    )


def _is_readable(path: Path) -> bool:
    try:
        json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return False
    return True
