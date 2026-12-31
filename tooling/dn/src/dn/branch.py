# pyright: strict
"""Say in a few characters where the repository stands."""

from __future__ import annotations

import subprocess
from collections import Counter
from collections.abc import Iterable
from pathlib import Path

SIGNS = "↑↓+~-?!"
"""Ahead, behind, added, changed, deleted, untracked, in conflict."""


def read(repository: Path) -> tuple[str, str]:
    """Return the branch, and the counts of what is not committed or not pushed."""
    listed = subprocess.run(
        ["git", "--no-optional-locks", "status", "--porcelain=v2", "--branch"],
        cwd=repository,
        capture_output=True,
        encoding="utf-8",
        errors="replace",
        check=False,
    )
    return summarize(listed.stdout.splitlines())


def summarize(lines: Iterable[str]) -> tuple[str, str]:
    branch, commit = "", ""
    counts: Counter[str] = Counter()
    for line in lines:
        words = line.split(" ")
        match words[0]:
            case "#" if words[1] == "branch.head":
                branch = words[2]
            case "#" if words[1] == "branch.oid":
                commit = words[2][:8]
            case "#" if words[1] == "branch.ab":
                counts["↑"], counts["↓"] = int(words[2]), -int(words[3])
            case "1" | "2":
                state = words[1]
                counts["-" if "D" in state else "+" if "A" in state else "~"] += 1
            case "?":
                counts["?"] += 1
            case "u":
                counts["!"] += 1
            case _:
                pass
    if branch == "(detached)":
        branch = commit
    return branch, " ".join(f"{s}{counts[s]}" for s in SIGNS if counts[s])
