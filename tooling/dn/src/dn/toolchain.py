# pyright: strict
"""Find the Visual Studio that builds, in the order the maintainer asked for."""

from __future__ import annotations

import json
import os
import subprocess
from collections.abc import Mapping, Sequence
from dataclasses import dataclass
from pathlib import Path


@dataclass(frozen=True)
class VisualStudio:
    path: Path
    version: str

    @property
    def edition(self) -> str:
        return self.path.name

    def __str__(self) -> str:
        return f"{self.edition} {self.version}"

    @property
    def msbuild(self) -> Path:
        return self.path / "MSBuild/Current/Bin/amd64/MSBuild.exe"

    @property
    def devenv(self) -> Path:
        return self.path / "Common7/IDE/devenv.exe"

    @property
    def vstest(self) -> Path:
        extensions = self.path / "Common7/IDE/CommonExtensions"
        return extensions / "Microsoft/TestWindow/vstest.console.exe"

    def environment(self) -> dict[str, str]:
        """Return the shell's environment, without what another Visual Studio set."""
        variables = dict(os.environ)
        other = variables.get("VSINSTALLDIR", "").rstrip("\\")
        if not other or Path(other) == self.path:
            return variables
        kept = {
            name: value
            for name, value in variables.items()
            if name == "PATH" or other.lower() not in value.lower()
        }
        folders = variables.get("PATH", "").split(os.pathsep)
        kept["PATH"] = os.pathsep.join(
            folder for folder in folders if other.lower() not in folder.lower()
        )
        return kept


def installed() -> list[VisualStudio]:
    """Return every Visual Studio of this computer that has a 64-bit MSBuild."""
    programs = Path(os.environ["PROGRAMFILES(X86)"])
    vswhere = programs / "Microsoft Visual Studio/Installer/vswhere.exe"
    if not vswhere.is_file():
        return []
    query = "-all -prerelease -utf8 -format json -products * -requires"
    listed = subprocess.run(
        [str(vswhere), *query.split(), "Microsoft.Component.MSBuild"],
        capture_output=True,
        encoding="utf-8",
        check=True,
    )
    entries: list[dict[str, str]] = json.loads(listed.stdout)
    found = [
        VisualStudio(
            Path(entry["installationPath"]),
            ".".join(entry["installationVersion"].split(".")[:2]),
        )
        for entry in entries
    ]
    return sorted(
        (studio for studio in found if studio.msbuild.is_file()),
        key=lambda studio: studio.edition,
    )


def with_edition(studios: Sequence[VisualStudio], name: str) -> VisualStudio | None:
    return next((s for s in studios if s.edition.lower() == name.lower()), None)


def decide(
    studios: Sequence[VisualStudio],
    last_build: str | None,
    variables: Mapping[str, str] = os.environ,
) -> VisualStudio | None:
    """Return what made the last build, or before any build what the shell has.

    None means that the person has to choose, also when the one of the last build
    is gone: another one is never taken silently.
    """
    path = last_build or variables.get("VSINSTALLDIR")
    if not path:
        return None
    return next((studio for studio in studios if studio.path == Path(path)), None)
