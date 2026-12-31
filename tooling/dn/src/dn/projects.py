# pyright: strict
"""Find the .NET projects of the repository, by the names you type for them."""

from __future__ import annotations

import re
import subprocess
from dataclasses import dataclass
from enum import Enum
from pathlib import Path, PurePosixPath


class Kind(Enum):
    LIBRARY = "library"
    PROGRAM = "program"
    TEST = "test"
    BENCHMARK = "benchmark"


@dataclass(frozen=True)
class Project:
    title: str
    """The name with its capitals, where words start."""
    folder: str
    path: Path
    kind: Kind

    @property
    def name(self) -> str:
        return self.title.lower()

    @property
    def is_ui_test(self) -> bool:
        return self.kind is Kind.TEST and self.title.endswith(".UI.Tests")


def title_of(stem: str) -> str:
    return re.sub(r"^(Oxygen|DroidNet)\.", "", stem).removesuffix(".App")


def _kind(path: Path) -> Kind:
    if path.stem.endswith("Tests"):
        return Kind.BENCHMARK if "Benchmarks" in path.stem else Kind.TEST
    if path.stem.endswith(".App"):
        return Kind.PROGRAM
    if {"testhost", "testsupport"} & set(path.parts):
        return Kind.LIBRARY
    starts = re.search(
        r"<OutputType>\s*(Win)?Exe\s*<", path.read_text(encoding="utf-8-sig")
    )
    return Kind.PROGRAM if starts else Kind.LIBRARY


def find_projects(repository: Path) -> list[Project]:
    """Return every project under projects/, without those of the engine."""
    listed = subprocess.run(
        [
            "git",
            "ls-files",
            "-z",
            "--cached",
            "--others",
            "--exclude-standard",
            "--",
            "projects/*.csproj",
            "projects/*.vcxproj",
            ":(exclude)projects/Oxygen.Engine/**",
        ],
        cwd=repository,
        capture_output=True,
        encoding="utf-8",
        check=True,
    )
    projects: list[Project] = []
    for relative in sorted(filter(None, listed.stdout.split("\0"))):
        path = repository / relative
        if path.is_file():
            folder = Path(relative).parent.as_posix().removesuffix("/src")
            projects.append(Project(title_of(path.stem), folder, path, _kind(path)))
    return projects


def find_files(repository: Path) -> list[str]:
    """Return every file of the repository that Git does not ignore."""
    listed = subprocess.run(
        ["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard"],
        cwd=repository,
        capture_output=True,
        encoding="utf-8",
        check=True,
    )
    return [file for file in listed.stdout.split("\0") if file]


def find_folders(repository: Path) -> list[str]:
    """Return every folder of the repository that holds files Git does not ignore."""
    parents = {PurePosixPath(file).parent for file in find_files(repository)}
    folders = {folder for parent in parents for folder in (parent, *parent.parents)}
    return sorted(str(folder) for folder in folders if folder.parts)


def edited_files(repository: Path) -> list[str]:
    """Return the files with changes that are not committed, new ones included."""
    listed = subprocess.run(
        ["git", "status", "--porcelain", "-z", "--untracked-files=all", "--no-renames"],
        cwd=repository,
        capture_output=True,
        encoding="utf-8",
        check=True,
    )
    return [entry[3:] for entry in listed.stdout.split("\0") if entry]


def containing(
    projects: list[Project], repository: Path, files: list[str]
) -> list[Project]:
    """Return the projects these files are in: the nearest one above each file."""
    by_folder = {project.path.parent: project for project in projects}
    found: dict[str, Project] = {}
    for file in files:
        for folder in (repository / file).parents:
            if project := by_folder.get(folder):
                found[project.name] = project
                break
    return [found[name] for name in sorted(found)]


def tests_of(projects: list[Project], chosen: list[Project]) -> list[Project]:
    """Return the tests beside the chosen projects, and the tests among them."""
    homes = {project.path.parent.parent for project in projects if _is_source(project)}
    wanted = {project.path.parent.parent for project in chosen if _is_source(project)}

    def home(test: Project) -> Path | None:
        return next((folder for folder in test.path.parents if folder in homes), None)

    return [
        project
        for project in projects
        if project.kind is Kind.TEST and (project in chosen or home(project) in wanted)
    ]


def home_of(projects: list[Project], folder: Path) -> Path | None:
    """Return the nearest folder that has whole projects: their code and their tests."""
    homes = {project.path.parent.parent for project in projects if _is_source(project)}
    return next(
        (
            each
            for each in (folder, *folder.parents)
            if any(home.is_relative_to(each) for home in homes)
        ),
        None,
    )


def _is_source(project: Project) -> bool:
    return project.path.parent.name == "src"
