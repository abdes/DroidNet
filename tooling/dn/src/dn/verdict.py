# pyright: strict
"""Say how something ended, so that nobody overlooks it."""

from __future__ import annotations

import sys

from prompt_toolkit.formatted_text import FormattedText
from prompt_toolkit.shortcuts import print_formatted_text

GOOD = "ansigreen bold"
BAD = "ansired bold"
UNSURE = "ansiyellow bold"


def say(text: str, colour: str, rest: str = "") -> None:
    """Print a line that starts in colour. Without a terminal it has none."""
    if not sys.stdout.isatty():
        print(text + rest)
        return
    print_formatted_text(FormattedText([(colour, text), ("", rest)]))
