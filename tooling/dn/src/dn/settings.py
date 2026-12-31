# pyright: strict
"""Keep what the person chose with use, in their own folder of the computer."""

from __future__ import annotations

import json
from pathlib import Path
from typing import TypedDict, cast


class Choices(TypedDict, total=False):
    configuration: str
    visual_studio: str
    verbosity: str
    editor: str


class Settings:
    def __init__(self, folder: Path) -> None:
        self._file = folder / "settings.json"
        self.choices: Choices = {}
        if self._file.is_file():
            try:
                text = self._file.read_text(encoding="utf-8")
                self.choices = cast(Choices, json.loads(text))
            except ValueError:
                print(f"{self._file} is damaged, and starts over.")

    def save(self) -> None:
        self._file.parent.mkdir(parents=True, exist_ok=True)
        new = self._file.with_suffix(".new")
        text = json.dumps(self.choices, indent=2)
        new.write_text(text, encoding="utf-8", newline="\n")
        new.replace(self._file)
