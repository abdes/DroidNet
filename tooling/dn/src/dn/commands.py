# pyright: strict
"""The commands of the prompt, and what can follow each of them."""

from __future__ import annotations

import re
from collections.abc import Iterable, Mapping, Sequence
from dataclasses import dataclass, field
from functools import cached_property
from pathlib import Path

from . import fuzzy
from .editors import EDITORS
from .projects import Kind, Project, find_files, find_folders


@dataclass(frozen=True)
class Choice:
    """A line of the list. The title is the text with the capitals where words start."""

    text: str
    note: str
    title: str = ""
    after: str = " "
    """What to type after it, to go on."""
    offset: int = 0
    """Where the title starts in the text, when it is only a part of it."""
    cost: int = 0
    """What makes it a worse match than its letters say."""

    @property
    def typed(self) -> str:
        """The text as it stands in a line: quoted when it has spaces."""
        return f'"{self.text}"' if " " in self.text else self.text

    @property
    def matched_text(self) -> str:
        return self.title or self.text


@dataclass(frozen=True)
class Command:
    summary: str
    words: Mapping[str, str] = field(default_factory=dict[str, str])
    kinds: frozenset[Kind] = frozenset()
    options: Mapping[str, str] = field(default_factory=dict[str, str])
    several: bool = False


@dataclass(frozen=True)
class Word:
    start: int
    end: int
    text: str


CONFIGURATIONS = {"release": "This configuration", "debug": "This configuration"}
OPTIONS_WITH_VALUE = frozenset({"--only", "--timeout", "--property", "--vs"})
"""--verbosity has one too, from a list."""
VERBOSITIES = {
    "quiet": "Errors and warnings only",
    "minimal": "And one line for each project",
    "normal": "MSBuild's own default",
    "detailed": "And why each step ran or not",
    "diagnostic": "Everything",
}
EVERY_KIND = frozenset(Kind)

COMMANDS: Mapping[str, Command] = {
    "build": Command(
        "Builds projects and what they use",
        {
            "all": "Every project, without the benchmarks",
            "apps": "Every program you can start",
            "tests": "Every test project, without the benchmarks",
            "benchmarks": "Every benchmark project",
            "affected": "The projects you edited",
        }
        | CONFIGURATIONS,
        EVERY_KIND,
        {
            "--tests": "Builds their tests too",
            "--aot": "Prepares the code for ahead-of-time compilation",
            "--analyze": "Runs the C# analyzers",
            "--clean": "First deletes their output",
            "--property": "Name=Value: one more MSBuild property",
            "--vs": "Uses this Visual Studio",
            "--verbosity": "What scrolls in the terminal",
            "--log": "Also writes a detailed log, with times",
            "--binlog": "Also writes a binary log",
            "--dry-run": "Prints the command and builds nothing",
        },
        several=True,
    ),
    "test": Command(
        "Runs tests, from the last build",
        {
            "all": "Every test project, without UI tests and benchmarks",
            "affected": "The tests of the projects you edited",
            "failed": "The tests that failed last time",
            "benchmarks": "Every benchmark project",
        }
        | CONFIGURATIONS,
        EVERY_KIND,
        {
            "--build": "Builds them first",
            "--only": "Tests whose name contains this",
            "--with-ui": "Also the UI tests, which take your keyboard",
            "--timeout": "Seconds before a program is stopped",
        },
        several=True,
    ),
    "run": Command(
        "Starts a program, from the last build",
        CONFIGURATIONS,
        frozenset({Kind.PROGRAM}),
        {"--build": "Builds it first"},
    ),
    "open": Command(
        "Opens a project, or . for this folder, in your editor",
        {".": "The current folder"},
        EVERY_KIND,
    ),
    "pack": Command(
        "Makes NuGet packages", {}, frozenset({Kind.LIBRARY}), several=True
    ),
    "use": Command(
        "Changes what builds use, or your editor",
        {"debug": "Configuration", "release": "Configuration"} | EDITORS | VERBOSITIES,
    ),
    "show": Command(
        "Shows builds, errors or the log",
        {
            "builds": "When each project was last built",
            "errors": "The errors and warnings of the last build",
            "log": "The full log of the last build",
        },
    ),
    "cd": Command("Goes to a folder; alone, back to the repository"),
    "cat": Command("Prints files", several=True),
    "cls": Command("Clears the terminal"),
    "help": Command("Explains the commands"),
    "exit": Command("Closes dn"),
}


def split(line: str) -> list[Word]:
    """Split at spaces; double quotes keep words together."""
    return [
        Word(found.start(), found.end(), found.group().replace('"', ""))
        for found in re.finditer(r'(?:"[^"]*"?|[^\s"])+', line)
    ]


LEVEL_COST = 8
"""What each level down costs a folder: with fzf's scores alone, edasset finds
Oxygen.Editor.Scenes/src/Edits/Assets before Oxygen.Editor.Assets."""


def rank(query: str, choices: Iterable[Choice]) -> list[tuple[Choice, fuzzy.Match]]:
    return fuzzy.rank(query, choices, lambda c: c.matched_text, lambda c: c.cost)


def find_folder(typed: str, repository: Path) -> Path | None:
    """Return the folder of a path, from the current folder or from the repository."""
    return next(
        (path for root in (Path(), repository) if (path := root / typed).is_dir()), None
    )


def find_file(typed: str, repository: Path) -> Path | None:
    """Return the file of a path, from the current folder or from the repository."""
    return next(
        (path for root in (Path(), repository) if (path := root / typed).is_file()),
        None,
    )


def _folders_at(typed: str, repository: Path, files: bool = False) -> list[Choice]:
    """Return the folders inside the typed part of a path, and its files if asked."""
    cut = max(typed.rfind("/"), typed.rfind("\\")) + 1
    base, start = typed[:cut], typed[cut:]
    folder = find_folder(base, repository)
    if folder is None:
        return []
    found = [Choice(base, "This folder", after="")] if base else []
    found.append(Choice(f"{base}..", "The folder above", after="/"))
    try:
        entries = sorted(folder.iterdir(), key=lambda entry: entry.name.lower())
    except OSError:
        return found
    return found + [
        Choice(f"{base}{entry.name}", "", after="/" if entry.is_dir() else " ")
        for entry in entries
        if (files or entry.is_dir())
        and (start.startswith(".") or not entry.name.startswith("."))
    ]


class Language:
    """Knows what fits at each place of a line."""

    def __init__(
        self,
        projects: Iterable[Project],
        repository: Path,
        editions: Iterable[str] = (),
    ) -> None:
        self._studios = [
            Choice(each.lower(), f"Visual Studio {each}") for each in editions
        ]
        self.take(projects)
        self._repository = repository

    def take(self, projects: Iterable[Project]) -> None:
        """Take the projects there are now, for the next lines."""
        self._projects = list(projects)

    @cached_property
    def _repository_folders(self) -> list[Choice]:
        return [
            Choice(folder, "", after="/", cost=folder.count("/") * LEVEL_COST)
            for folder in find_folders(self._repository)
        ]

    @cached_property
    def _repository_files(self) -> list[Choice]:
        """Return its files, matched by their own names: whole paths are too slow."""
        return [
            Choice(
                file,
                "",
                title=file.rpartition("/")[2],
                offset=file.rfind("/") + 1,
                cost=file.count("/") * LEVEL_COST,
            )
            for file in find_files(self._repository)
        ]

    def forget_files(self) -> None:
        """Look again at the next need: a command may have made or deleted some."""
        self.__dict__.pop("_repository_files", None)
        self.__dict__.pop("_repository_folders", None)

    def _files(self, typed: str) -> list[Choice]:
        """Return the files here, then those of the whole repository."""
        here = _folders_at(typed, self._repository, files=True)
        if not typed or "/" in typed or "\\" in typed or ":" in typed:
            return here
        known = {choice.text for choice in here}
        return here + [c for c in self._repository_files if c.text not in known]

    def _folders(self, typed: str) -> list[Choice]:
        """Return the folders here, then those of the whole repository."""
        here = _folders_at(typed, self._repository)
        is_path = typed.endswith(("/", "\\")) or typed.startswith((".", "/", "\\"))
        if not typed or is_path or ":" in typed:
            return here
        known = {choice.text for choice in here}
        return here + [c for c in self._repository_folders if c.text not in known]

    def choices(self, before: Sequence[str], word: str) -> list[Choice] | None:
        """Return what can stand after these words, or None where anything can."""
        if not before:
            return [Choice(name, command.summary) for name, command in COMMANDS.items()]
        command = COMMANDS.get(before[0])
        if command is None:
            return []
        arguments = before[1:]
        if "--" in arguments:
            return None
        if before[-1] == "--verbosity":
            return [Choice(text, note) for text, note in VERBOSITIES.items()]
        if before[-1] == "--vs":
            return self._studios
        if before[-1] in OPTIONS_WITH_VALUE:
            return None
        if before[0] == "use":
            # The most used first: configuration, Visual Studio, editor, verbosity.
            words = [Choice(text, note) for text, note in command.words.items()]
            return [] if arguments else [*words[:2], *self._studios, *words[2:]]
        if before[0] == "show":
            return self._to_show(arguments)
        if before[0] == "cat":
            return self._files(word)
        if before[0] == "cd":
            return [] if arguments else self._folders(word)
        if before[0] == "help":
            return [] if arguments else self.choices((), word)

        names = [
            Choice(project.name, project.folder, project.title)
            for project in self._projects
            if project.kind in command.kinds
        ]
        words = [Choice(text, note) for text, note in command.words.items()]
        options = [Choice(text, note) for text, note in command.options.items()]
        if word == "--" and command.options:
            options.append(Choice("--", "The rest goes to the program as it is"))
        if word.startswith("-"):
            found = options
        else:
            named = [a for a in arguments if a not in CONFIGURATIONS and a[:1] != "-"]
            if named and not command.several:
                names = []
                words = [choice for choice in words if choice.text in CONFIGURATIONS]
                words = words if command.kinds else []
            found = [*words, *options, *names] if named else [*words, *names, *options]
        asks_for_benchmarks = "bench" in word.lower()
        return [
            choice
            for choice in found
            if (choice.text not in arguments or choice.text == "--property")
            and (asks_for_benchmarks or "benchmark" not in choice.text)
        ]

    def _to_show(self, arguments: Sequence[str]) -> list[Choice]:
        if not arguments:
            words = COMMANDS["show"].words
            return [Choice(text, note) for text, note in words.items()]
        if arguments[0] != "builds":
            return []
        names = [
            Choice(project.name, project.folder, project.title)
            for project in self._projects
            if project.name not in arguments
        ]
        return [Choice("apps", "Every program you can start"), *names]

    def resolve(self, line: str) -> list[tuple[Word, str | None]]:
        """Give each word its full name: the best match, or None when nothing fits."""
        before: list[str] = []
        resolved: list[tuple[Word, str | None]] = []
        for word in split(line):
            choices = self.choices(before, word.text)
            if choices is None or word.text in before:
                name: str | None = line[word.start : word.end]
            else:
                ranked = rank(word.text, choices)
                name = ranked[0][0].typed if ranked else None
            resolved.append((word, name))
            before.append(name or word.text)
        return resolved
