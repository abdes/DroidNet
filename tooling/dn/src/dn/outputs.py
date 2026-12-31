# pyright: strict
"""Find what was built, under artifacts."""

from __future__ import annotations

import datetime
import hashlib
from dataclasses import dataclass
from pathlib import Path

from .projects import Project

CONFIGURATIONS = ("Release", "Debug")


@dataclass(frozen=True)
class Program:
    """A built program, or a test library that vstest runs."""

    project: Project
    configuration: str
    file: Path

    @property
    def key(self) -> str:
        return f"{self.project.path.stem}/{self.file.parent.name}"

    @property
    def is_native_test(self) -> bool:
        return self.file.suffix == ".dll"

    @property
    def has_window(self) -> bool:
        """Tell from its header whether it runs apart from the terminal."""
        with self.file.open("rb") as file:
            start = file.read(4096)
        header = int.from_bytes(start[0x3C:0x40], "little")
        return int.from_bytes(start[header + 0x5C : header + 0x5E], "little") == 2

    @property
    def is_running(self) -> bool:
        """Windows refuses to change the file of a program that runs."""
        try:
            with self.file.open("r+b"):
                return False
        except PermissionError:
            return True

    def fingerprint(self) -> str:
        """Return a text that changes when the program or a library of it does."""
        parts = [
            f"{file.name} {file.stat().st_mtime_ns} {file.stat().st_size}"
            for file in sorted(self.file.parent.iterdir())
            if file.suffix in (".dll", ".exe")
        ]
        return hashlib.sha256("\n".join(parts).encode()).hexdigest()


class Outputs:
    def __init__(self, repository: Path) -> None:
        self.artifacts = repository / "artifacts"

    def folders(self, project: Project, configuration: str) -> list[Path]:
        """Return its output folders: one for each framework it is built for."""
        home = self.artifacts / "bin" / project.path.stem
        return sorted(home.glob(f"{configuration}_*"))

    def programs(self, project: Project, configuration: str) -> list[Program]:
        found: list[Program] = []
        for folder in self.folders(project, configuration):
            file = _main_file(folder, project.path)
            if file:
                found.append(Program(project, configuration, file))
        return found

    def compiled(self, project: Project, configuration: str) -> float:
        """Return when its own code was last written, or 0."""
        stem = project.path.stem.removesuffix(".App").lower()
        times = [
            file.stat().st_mtime
            for folder in self.folders(project, configuration)
            for file in folder.glob("*.dll")
            if file.stem.lower().endswith(stem)
        ]
        times += [
            program.file.with_suffix(".dll").stat().st_mtime
            for program in self.programs(project, configuration)
        ]
        return max(times, default=0)

    def newest_configuration(self) -> str:
        """Return the configuration that was written last, before dn built anything."""
        home = self.artifacts / "bin"
        folders = [
            (folder.stat().st_mtime, configuration)
            for configuration in CONFIGURATIONS
            for folder in home.glob(f"*/{configuration}_*")
        ]
        return max(folders)[1] if folders else "Debug"


def _main_file(folder: Path, project: Path) -> Path | None:
    """Return the program that the project makes, among the ones it copies."""
    suffix = ".runtimeconfig.json"
    names = [file.name.removesuffix(suffix) for file in folder.glob(f"*{suffix}")]
    if project.suffix == ".vcxproj":
        return next(
            (folder / f"{n}.dll" for n in names if n.endswith(project.stem)), None
        )
    programs = [folder / f"{name}.exe" for name in names]
    programs = [program for program in programs if program.is_file()]
    if len(programs) < 2:
        return programs[0] if programs else None
    own = project.stem.removesuffix(".App")
    return next((program for program in programs if program.stem.endswith(own)), None)


def when(at: float) -> str:
    """Say a time the way a person does."""
    moment = datetime.datetime.fromtimestamp(at)
    days = (datetime.datetime.now().date() - moment.date()).days
    if days == 0:
        return f"today {moment:%H:%M}"
    if days == 1:
        return f"yesterday {moment:%H:%M}"
    return f"{moment.day} {moment:%b %H:%M}"
