"""Where things are in the city of the TowerDefence example, for its models and its scene.

In metres, X east, Y north, Z up. The ground of the game is at height 0. The old
light stands where the lighthouse stands on the island, so all scripts are the
same in both.
"""

from __future__ import annotations

import math
import random
from typing import NamedTuple

# The bots come through the city gate, and follow the streets to the old light.
PATH = [
    (-30.0, 14.0),
    (-10.0, 14.0),
    (-10.0, 18.0),
    (8.0, 18.0),
    (8.0, 10.0),
    (20.0, 10.0),
    (20.0, -7.0),
    (10.0, -7.0),
    (10.0, -15.0),
    (-8.0, -15.0),
    (-8.0, -8.0),
    (-18.0, -8.0),
    (-18.0, 0.5),
    (-3.2, 0.5),
]
STREET_HALF_WIDTH = 1.3
OLD_LIGHT = (0.0, 0.5)
#: The picture of the loading screen, in pixels.
PICTURE_SIZE = (2560, 1097)
SEA_LEVEL = -1.1
#: The paved ground: west, south, east, north. The sea begins at the quay.
QUAY = -20.0
GROUND = (-46.0, QUAY, 46.0, 40.0)
#: Where the church stands, and the gate through which the bots come.
CHURCH = (-24.0, 25.0)
GATE = (-28.5, 14.0)
CRANES = [(-14.0, -18.2, 0.25), (17.0, -18.2, -0.35)]
BOATS = [(-6.0, -23.5, 1.45), (5.0, -25.0, 1.75), (26.0, -24.0, 1.5)]
LAMPS = [
    (-20.0, 16.2),
    (-12.2, 11.8),
    (-1.0, 20.2),
    (10.2, 14.0),
    (17.8, 12.2),
    (22.2, 1.0),
    (15.0, -4.8),
    (12.2, -12.0),
    (1.0, -17.2),
    (-10.2, -12.0),
    (-13.0, -5.8),
    (-20.2, -3.0),
    (-11.0, 2.7),
]


class House(NamedTuple):
    model: str
    x: float
    y: float
    #: Its front looks along -Y before it is turned.
    turn: float
    size: float


def distance_to_path(x: float, y: float) -> float:
    """How far a point is from the middle of the street of the bots."""
    return math.hypot(*_to_path(x, y))


def _to_path(x: float, y: float) -> tuple[float, float]:
    """The shortest way from a point to the middle of the street."""
    ways = []
    for (ax, ay), (bx, by) in zip(PATH, PATH[1:], strict=False):
        dx, dy = bx - ax, by - ay
        along = ((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy)
        along = min(1.0, max(0.0, along))
        ways.append((ax + along * dx - x, ay + along * dy - y))
    return min(ways, key=lambda way: math.hypot(*way))


def _turn_to(way: tuple[float, float]) -> float:
    """A quarter turn, so that the front looks at the street."""
    if abs(way[0]) > abs(way[1]):
        return math.pi / 2 if way[0] > 0 else -math.pi / 2
    return math.pi if way[1] > 0 else 0.0


def houses() -> list[House]:
    """Small ones between the streets, where places stay free for towers, and rows of
    high ones around."""
    rng = random.Random(7)
    found: list[House] = []
    for i in range(-10, 11):
        for j in range(-4, 10):
            x, y = i * 4.4, j * 4.2 + 1.0
            if distance_to_path(x, y) < 3.6 or y < QUAY + 4.5:
                continue
            if math.hypot(x - OLD_LIGHT[0], y - OLD_LIGHT[1]) < 7.5:
                continue
            if math.hypot(x - CHURCH[0], y - CHURCH[1]) < 8.5:
                continue
            if math.hypot(x - GATE[0], y - GATE[1]) < 5.0:
                continue
            is_outside = abs(x) > 24.5 or y > 22.5
            if not is_outside and rng.random() < 0.5:
                continue
            models = (
                ("TallHouse", "GableHouse") if is_outside else ("GableHouse", "Cottage")
            )
            found.append(
                House(
                    rng.choice(models),
                    x + rng.uniform(-0.15, 0.15),
                    y + rng.uniform(-0.15, 0.15),
                    _turn_to(_to_path(x, y)),
                    rng.uniform(0.94, 1.08),
                )
            )
    return found
