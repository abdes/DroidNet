# pyright: strict
"""Rank names the way fzf does: any letters, in their order, best match first.

The scores are those of fzf's own algorithm (FuzzyMatchV2) with its default options.
"""

from __future__ import annotations

from collections.abc import Callable, Iterable
from dataclasses import dataclass
from enum import IntEnum
from typing import TypeVar

T = TypeVar("T")

MATCH = 16
GAP_START = -3
GAP_EXTENSION = -1
BOUNDARY = 8
NON_WORD = 8
CAMEL = 7
CONSECUTIVE = 4
FIRST_LETTER_MULTIPLIER = 2
BOUNDARY_WHITE = BOUNDARY + 2
BOUNDARY_DELIMITER = BOUNDARY + 1


class Kind(IntEnum):
    """What a character is; everything after NON_WORD is part of a word."""

    WHITE = 0
    NON_WORD = 1
    DELIMITER = 2
    LOWER = 3
    UPPER = 4
    LETTER = 5
    NUMBER = 6


@dataclass(frozen=True)
class Match:
    score: int
    positions: tuple[int, ...]


def _kind(character: str) -> Kind:
    if character.islower():
        return Kind.LOWER
    if character.isupper():
        return Kind.UPPER
    if character.isdigit():
        return Kind.NUMBER
    if character.isalpha():
        return Kind.LETTER
    if character.isspace():
        return Kind.WHITE
    return Kind.DELIMITER if character in "/,:;|" else Kind.NON_WORD


def _bonus(before: Kind, kind: Kind) -> int:
    if kind > Kind.NON_WORD:
        if before is Kind.WHITE:
            return BOUNDARY_WHITE
        if before is Kind.DELIMITER:
            return BOUNDARY_DELIMITER
        if before is Kind.NON_WORD:
            return BOUNDARY
    if (before is Kind.LOWER and kind is Kind.UPPER) or (
        before is not Kind.NUMBER and kind is Kind.NUMBER
    ):
        return CAMEL
    if kind in (Kind.NON_WORD, Kind.DELIMITER):
        return NON_WORD
    return BOUNDARY_WHITE if kind is Kind.WHITE else 0


def match(query: str, text: str) -> Match | None:
    """Return how well the letters fit the text, or None. Case is ignored."""
    if not query:
        return Match(0, ())
    letters = query.lower()
    folded = text.lower()
    if len(folded) != len(text):  # A letter whose lower case is longer than itself.
        folded = text
    first: list[int] = []
    start = 0
    for letter in letters:
        found = folded.find(letter, start)
        if found < 0:
            return None
        first.append(found)
        start = found + 1

    width = len(text)
    bonuses: list[int] = []
    before = Kind.WHITE
    for character in text:
        kind = _kind(character)
        bonuses.append(_bonus(before, kind))
        before = kind

    # scores[row][column]: the best score of the letters up to row, up to column.
    scores = [[0] * width for _ in letters]
    runs = [[0] * width for _ in letters]
    for row, letter in enumerate(letters):
        in_gap = False
        for column in range(first[row], width):
            left = scores[row][column - 1] if column > first[row] else 0
            gapped = left + (GAP_EXTENSION if in_gap else GAP_START)
            matched = 0
            run = 0
            if folded[column] == letter:
                bonus = bonuses[column]
                if row == 0:
                    matched = MATCH + bonus * FIRST_LETTER_MULTIPLIER
                    run = 1
                else:
                    matched = scores[row - 1][column - 1] + MATCH
                    run = runs[row - 1][column - 1] + 1
                    if run > 1:
                        opening = bonuses[column - run + 1]
                        if bonus >= BOUNDARY and bonus > opening:
                            run = 1
                        else:
                            bonus = max(bonus, CONSECUTIVE, opening)
                    if matched + bonus < gapped:
                        matched += bonuses[column]
                        run = 0
                    else:
                        matched += bonus
            runs[row][column] = run
            # As in fzf, the first letter found again starts over, even if lower.
            in_gap = matched < gapped and not (row == 0 and run)
            scores[row][column] = max(matched, gapped, 0) if in_gap else matched

    last = scores[-1]
    end = max(range(first[-1], width), key=lambda column: last[column])
    return Match(last[end], _positions(scores, runs, first, end))


def _positions(
    scores: list[list[int]], runs: list[list[int]], first: list[int], end: int
) -> tuple[int, ...]:
    """Walk back from the best score to the letters that made it."""
    found: list[int] = []
    row, column = len(scores) - 1, end
    prefer_match = True
    while True:
        score = scores[row][column]
        diagonal = scores[row - 1][column - 1] if row and column >= first[row] else 0
        left = scores[row][column - 1] if column > first[row] else 0
        here = score > diagonal and (score > left or (score == left and prefer_match))
        if here:
            found.append(column)
            if row == 0:
                return tuple(reversed(found))
        prefer_match = runs[row][column] > 1 or (
            row + 1 < len(runs)
            and column + 1 < len(runs[0])
            and runs[row + 1][column + 1] > 0
        )
        if here:
            row -= 1
        column -= 1


def rank(
    query: str,
    items: Iterable[T],
    text: Callable[[T], str],
    cost: Callable[[T], int] = lambda item: 0,
) -> list[tuple[T, Match]]:
    """Return the items that match, best first; an exact text is always the best.

    The cost of an item is taken from its score.
    """
    matches = [
        (item, found)
        for item in items
        if (found := match(query, text(item))) is not None
    ]
    if query:
        matches.sort(
            key=lambda pair: (
                text(pair[0]).lower() != query.lower(),
                cost(pair[0]) - pair[1].score,
                len(text(pair[0])),
            )
        )
    return matches
