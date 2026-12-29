# ===-----------------------------------------------------------------------===#
# Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
# copy at https://opensource.org/licenses/BSD-3-Clause.
# SPDX-License-Identifier: BSD-3-Clause
# ===-----------------------------------------------------------------------===#

"""Reads the documentation comments of C++."""

# pyright: strict

from __future__ import annotations

import re
from dataclasses import dataclass

_LINE_MARK = re.compile(r"^\s*//[/!]<?\s?")
_BLOCK_START = re.compile(r"^\s*/\*[*!]<?\s?")
_BLOCK_LINE = re.compile(r"^\s*\*(?!/)\s?")
_BLOCK_END = re.compile(r"\s*\*/\s*$")


def text(raw: str | None) -> str:
    """The words of a comment. Paragraphs stay apart, and lines are joined."""
    lines: list[str] = []
    in_block = False
    for line in (raw or "").splitlines():
        if not in_block and (start := _BLOCK_START.match(line)):
            in_block = True
            line = line[start.end() :]
        elif in_block:
            line = _BLOCK_LINE.sub("", line)
        else:
            line = _LINE_MARK.sub("", line)
        if in_block and _BLOCK_END.search(line):
            line = _BLOCK_END.sub("", line)
            in_block = False
        lines.append(line.strip())
    paragraphs = re.split(r"\n{2,}", "\n".join(lines).strip())
    return "\n\n".join(" ".join(p.split()) for p in paragraphs)


@dataclass(frozen=True)
class Documentation:
    """A comment without its tags, and what each tag says."""

    text: str
    tags: dict[str, str]


#: `\\luau (...any) -> ()`. It goes on until the next tag, or an empty line.
_TAG = re.compile(r"^\\(luau|operator|write_only)\b\s*(.*)$")


def documentation(raw: str | None) -> Documentation:
    """Takes the tags of the script API out of a comment."""
    words: list[str] = []
    tags: dict[str, str] = {}
    tag = ""
    for line in (raw or "").splitlines():
        content = _LINE_MARK.sub("", line).strip()
        if match := _TAG.match(content):
            tag = match[1]
            tags[tag] = match[2].strip()
        elif tag and content:
            tags[tag] += " " + content
        else:
            tag = ""
            words.append(line)
    return Documentation(text("\n".join(words)), tags)
