# pyright: strict
"""The one-line form, for an agent. It can do less than the prompt.

It has no word for everything, never repeats a test that passed, and never changes
what the maintainer builds with, so that a small change stays a small build.
"""

from __future__ import annotations

from collections.abc import Iterable, Sequence

from .commands import CONFIGURATIONS, Choice, rank
from .projects import Kind, Project
from .session import (
    DID_NOT_START,
    USUAL_VERBOSITY,
    CannotStartError,
    Session,
    Words,
)

ALLOWED = {
    "build": frozenset({"--tests", "--verbosity", "--log", "--binlog", "--dry-run"}),
    "test": frozenset({"--build", "--only", "--timeout"}),
    "show": frozenset[str](),
}
SHOWN = ("builds", "errors")


def refuse_to_ask(question: str, answers: Iterable[tuple[str, str]]) -> str | None:
    print(f"{question} Only the prompt can answer that.")
    return None


def run(session: Session, arguments: Sequence[str]) -> int:
    try:
        return _run(session, arguments)
    except CannotStartError as error:
        print(error)
        return DID_NOT_START


def _run(session: Session, arguments: Sequence[str]) -> int:
    command, *rest = approve(session.projects, arguments)
    if command == "build":
        # The maintainer may want much more on the screen than an agent needs.
        if "--verbosity" not in rest:
            rest += ["--verbosity", USUAL_VERBOSITY]
        return session.build(rest)
    if command == "test":
        return session.test(rest, repeat_passed=False)
    return session.show(rest)


def approve(projects: Sequence[Project], arguments: Sequence[str]) -> list[str]:
    """Return the command with full names, or refuse what only the prompt can do."""
    command, *rest = arguments
    if command not in ALLOWED:
        raise CannotStartError(f"In one line there is only: {', '.join(ALLOWED)}.")
    if command == "show":
        if rest[:1] == ["builds"]:
            return ["show", "builds", *(_name(projects, word) for word in rest[1:])]
        if rest != ["errors"]:
            raise CannotStartError(f"In one line, show only: {', '.join(SHOWN)}.")
        return ["show", "errors"]

    words = Words.sort(rest)
    if words.configuration:
        raise CannotStartError(
            f"{', '.join(CONFIGURATIONS)}: only the prompt changes the configuration."
        )
    refused = [option for option in words.options if option not in ALLOWED[command]]
    if words.given is not None:
        refused.append("--")
    if refused:
        raise CannotStartError(f"Only in the prompt: {', '.join(refused)}")
    if not words.names:
        raise CannotStartError(f"Name what to {command}: affected, or a project.")
    names = [_name(projects, word) for word in words.names]
    return [command, *names, *_without(rest, words.names)]


def _without(arguments: Sequence[str], names: Sequence[str]) -> list[str]:
    left = list(names)
    result: list[str] = []
    for word in arguments:
        if word in left:
            left.remove(word)
        else:
            result.append(word)
    return result


def _name(projects: Sequence[Project], word: str) -> str:
    """Return the full name of a project, when the word can mean only one."""
    if word in ("affected", "failed"):
        return word
    if word in ("all", "apps", "tests", "benchmarks"):
        raise CannotStartError(f"{word}: only in the prompt. Name what you changed.")
    word = word.lower()
    found = [project for project in projects if project.name == word]
    found = found or [each for each in projects if each.name.endswith(f".{word}")]
    if len(found) == 1:
        project = found[0]
        if project.kind is Kind.BENCHMARK or project.is_ui_test:
            raise CannotStartError(f"{project.name}: only in the prompt.")
        return project.name
    if found:
        names = ", ".join(project.name for project in found)
        raise CannotStartError(f'"{word}" matches {len(found)} projects: {names}.')
    choices = [Choice(project.name, "", project.title) for project in projects]
    best = ", ".join(choice.text for choice, _ in rank(word, choices)[:5])
    raise CannotStartError(f'There is no project "{word}". Near: {best or "none"}')
