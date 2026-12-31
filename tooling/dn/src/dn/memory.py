# pyright: strict
"""Remember the last builds and test runs, in artifacts/dn."""

from __future__ import annotations

import json
from pathlib import Path
from typing import TypedDict, cast


class LastBuild(TypedDict):
    visual_studio: str
    configuration: str
    arguments: list[str]


class TestRun(TypedDict):
    program: str
    """What the program was made of, to see that it was built differently since."""
    only: str
    passed: bool
    ended: float
    failed: list[str]


class Content(TypedDict, total=False):
    last_build: LastBuild
    last_log: str
    aot: dict[str, bool]
    built: dict[str, dict[str, float]]
    tests: dict[str, TestRun]


class Memory:
    def __init__(self, folder: Path) -> None:
        self.folder = folder
        self._file = folder / "memory.json"
        self.content: Content = {}
        if self._file.is_file():
            try:
                text = self._file.read_text(encoding="utf-8")
                self.content = cast(Content, json.loads(text))
            except ValueError:
                print(f"{self._file} is damaged, and starts over.")

    def save(self) -> None:
        self.folder.mkdir(parents=True, exist_ok=True)
        new = self._file.with_suffix(".new")
        text = json.dumps(self.content, indent=2)
        new.write_text(text, encoding="utf-8", newline="\n")
        new.replace(self._file)

    @property
    def last_build(self) -> LastBuild | None:
        return self.content.get("last_build")

    def built(self, project: str, configuration: str) -> float:
        """Return when dn last built it, or 0."""
        times = self.content.get("built", {}).get(project, {})
        return times.get(configuration, 0)

    def remember_built(
        self, projects: list[str], configuration: str, at: float
    ) -> None:
        built = self.content.setdefault("built", {})
        for project in projects:
            built.setdefault(project, {})[configuration] = at

    def test(self, key: str) -> TestRun | None:
        return self.content.get("tests", {}).get(key)

    def remember_test(self, key: str, run: TestRun) -> None:
        self.content.setdefault("tests", {})[key] = run
