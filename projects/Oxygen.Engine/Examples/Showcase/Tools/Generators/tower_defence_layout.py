"""Where things are in the TowerDefence example, for its models and its scene.

In metres, X east, Y north, Z up. The ground of the game is at height 0.
"""

from __future__ import annotations

import math
import random

# The bots walk from the cave to the lighthouse, once around it in a spiral.
PATH = [
    (-22.0, 9.0),
    (-15.0, 12.5),
    (-6.0, 15.5),
    (5.0, 15.0),
    (14.0, 11.0),
    (18.5, 3.0),
    (17.0, -6.0),
    (10.0, -12.5),
    (0.0, -14.5),
    (-10.0, -12.0),
    (-15.0, -5.0),
    (-13.0, 3.5),
    (-6.0, 8.0),
    (3.0, 8.0),
    (9.0, 3.5),
    (8.5, -3.5),
    (2.5, -6.5),
    (-3.5, -4.0),
    (-3.2, 0.0),
]
PATH_HALF_WIDTH = 1.15
LIGHTHOUSE = (0.0, 0.5)
CAVE = PATH[0]
#: Half of the island, along X and Y.
ISLAND = (27.0, 21.0)
SEA_LEVEL = -1.1


def distance_to_path(x: float, y: float) -> float:
    """How far a point is from the middle of the path."""
    nearest = math.inf
    for (ax, ay), (bx, by) in zip(PATH, PATH[1:], strict=False):
        dx, dy = bx - ax, by - ay
        along = ((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy)
        along = min(1.0, max(0.0, along))
        nearest = min(nearest, math.hypot(x - ax - along * dx, y - ay - along * dy))
    return nearest


def shore(x: float, y: float) -> float:
    """Below 1 on the island, 1 at its shore, which is not quite an ellipse."""
    angle = math.atan2(y, x)
    wave = 1.0 + 0.05 * math.sin(3.0 * angle + 0.7) + 0.035 * math.sin(7.0 * angle)
    return math.hypot(x / ISLAND[0], y / ISLAND[1]) / wave


def trees() -> list[tuple[float, float, float, float]]:
    """Place, size and turn of each tree. None stands on the path."""
    rng = random.Random(11)
    found: list[tuple[float, float, float, float]] = []
    while len(found) < 74:
        x = rng.uniform(-ISLAND[0], ISLAND[0])
        y = rng.uniform(-ISLAND[1], ISLAND[1])
        at_edge = shore(x, y)
        # Woods stand at the shore; the middle stays open for building.
        if at_edge > 0.93 or (at_edge < 0.72 and rng.random() > 0.05):
            continue
        near_house = math.hypot(x - LIGHTHOUSE[0], y - LIGHTHOUSE[1]) < 4.0
        near_cave = math.hypot(x - CAVE[0], y - CAVE[1]) < 4.5
        if distance_to_path(x, y) < 2.1 or near_house or near_cave:
            continue
        if any(math.hypot(x - ox, y - oy) < 1.5 for ox, oy, _, _ in found):
            continue
        found.append((x, y, rng.uniform(0.75, 1.35), rng.uniform(0.0, 2 * math.pi)))
    return found
