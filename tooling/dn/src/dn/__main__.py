# pyright: strict
"""Start dn: the prompt when alone, or one command for an agent."""

from __future__ import annotations

import io
import os
import sys
from pathlib import Path
from typing import cast

from prompt_toolkit.formatted_text import StyleAndTextTuples
from prompt_toolkit.history import FileHistory

from . import agent, branch
from .commands import Language
from .projects import find_projects
from .prompt import SHELL_SIGN, Prompt, ask
from .session import DID_NOT_START, Session
from .settings import Settings
from .shell import run_in_shell
from .toolchain import installed

REPOSITORY = Path(__file__).resolve().parents[4]


def main() -> int:
    # A program may write a letter that the place it goes to does not have.
    cast(io.TextIOWrapper, sys.stdout).reconfigure(errors="replace")
    projects = find_projects(REPOSITORY)
    studios = installed()
    own = Path(os.environ["LOCALAPPDATA"]) / "DroidNet" / "dn"
    settings = Settings(own)
    if len(sys.argv) > 1:
        session = Session(REPOSITORY, projects, studios, settings, agent.refuse_to_ask)
        return agent.run(session, sys.argv[1:])
    if not sys.stdin.isatty() or not sys.stdout.isatty():
        print("The prompt needs a terminal.")
        return DID_NOT_START
    _prompt(Session(REPOSITORY, projects, studios, settings, ask), own / "history")
    return 0


def _prompt(session: Session, file: Path) -> None:
    file.parent.mkdir(parents=True, exist_ok=True)
    history = FileHistory(file)
    editions = [studio.edition for studio in session.studios]
    language = Language(session.projects, REPOSITORY, editions)
    git = ("", "")

    def status() -> StyleAndTextTuples:
        name, changes = git
        return [
            ("class:status", f"{session.status()} · "),
            ("class:branch", name),
            ("class:changes", f" {changes}"),
        ]

    prompt = Prompt(language, history, status, session.place)
    while True:
        for line in session.starter.ended_badly():
            print(line)
        git = branch.read(REPOSITORY)
        try:
            line = prompt.read()
        except EOFError:
            return
        if line == "exit":
            return
        if line.startswith(SHELL_SIGN):
            run_in_shell(line.removeprefix(SHELL_SIGN).strip())
        else:
            # Somebody may have added or removed a project since the last line.
            projects = find_projects(REPOSITORY)
            session.take(projects)
            language.take(projects)
            try:
                session.run(line)
            except KeyboardInterrupt:
                print("Stopped.")
        language.forget_files()
        if session.next_line:
            print(f"\nNext: {session.next_line}")
            history.append_string(session.next_line)
            session.next_line = None
        if line != "cls":
            print()


if __name__ == "__main__":
    raise SystemExit(main())
