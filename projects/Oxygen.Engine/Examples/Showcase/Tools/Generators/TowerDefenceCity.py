"""Blender script: writes the models of the city of the TowerDefence example.

From the examples project root:

    blender --background --factory-startup --python Tools/Generators/TowerDefenceCity.py -- Content/SourceMedia/DCC/TowerDefence

It writes Streets.glb, GableHouse.glb, Cottage.glb, TallHouse.glb, Church.glb,
CityGate.glb, Crane.glb, Boat.glb and StreetLamp.glb, and the letters of the two
cutscenes, Bravo.glb and Finale.glb. The front of a house looks
along -Y, which is forward in Oxygen. Add `--preview <folder>` to render a
picture of each.
"""

import math
import random
import sys
from pathlib import Path

import bpy

sys.path.insert(0, str(Path(__file__).resolve().parent))

import tower_defence_city as city
from TowerDefence import MATERIALS, Part, material, write_models

MATERIALS.update(
    {
        "Plaster": ((0.62, 0.52, 0.38), 0.0, 0.9, None),
        "PlasterRed": ((0.46, 0.17, 0.11), 0.0, 0.9, None),
        "PlasterBlue": ((0.20, 0.30, 0.38), 0.0, 0.9, None),
        "Timber": ((0.11, 0.06, 0.035), 0.0, 0.85, None),
        "Tiles": ((0.33, 0.10, 0.06), 0.0, 0.75, None),
        "TilesDark": ((0.12, 0.13, 0.17), 0.0, 0.6, None),
        "Cobble": ((0.25, 0.24, 0.24), 0.0, 0.8, None),
        "CobbleLight": ((0.35, 0.33, 0.31), 0.0, 0.8, None),
        "Paving": ((0.13, 0.13, 0.14), 0.0, 0.9, None),
        "DarkWindow": ((0.02, 0.03, 0.05), 0.0, 0.15, None),
        "Iron": ((0.04, 0.045, 0.05), 0.7, 0.45, None),
        "Sail": ((0.55, 0.50, 0.42), 0.0, 0.9, None),
        "Gold": ((0.85, 0.55, 0.16), 0.6, 0.35, None),
    }
)


# -- Pieces of a house ------------------------------------------------------------------


def gable_roof(part, name, foot, wide, deep, high, over=0.22, thick=0.13):
    """Two slopes whose ridge runs from the front to the back."""
    half = wide / 2 + over
    slope = math.atan2(high, wide / 2)
    length = half / math.cos(slope)
    for side in (-1, 1):
        middle = side * half / 2
        part.box(
            name,
            (middle, 0, foot + high - abs(middle) * math.tan(slope) + thick / 2),
            (length, deep + 2 * over, thick),
            0.02,
            (side * slope, "Y"),
        )
        # Rows of tiles, seen as lines across the slope.
        for row in range(1, int(length / 0.42)):
            out = row * 0.42 * math.cos(slope)
            part.box(
                name,
                (side * out, 0, foot + high - out * math.tan(slope) + thick * 1.15),
                (0.06, deep + 2 * over, 0.05),
                0.0,
                (side * slope, "Y"),
            )
    part.box(name, (0, 0, foot + high + thick), (0.18, deep + 2 * over, 0.14), 0.03)


def gable_wall(part, name, y, foot, wide, high):
    """The triangle below the roof, as a prism with three sides."""
    rows = 7
    for row in range(rows):
        part.box(
            name,
            (0, y, foot + high * (row + 0.5) / rows),
            (wide * (1 - (row + 0.75) / rows), 0.16, high / rows),
            0.0,
        )


def window(part, at, wide, high, is_lit, side="Y", shutters=None):
    """A frame, the glass behind it, a cross and perhaps shutters."""
    x, y, z = at
    glass = "Window" if is_lit else "DarkWindow"

    def box(name, across, up, size_across, size_up, out, depth):
        if side == "Y":
            part.box(
                name, (x + across, y - out, z + up), (size_across, depth, size_up), 0.0
            )
        else:
            part.box(
                name, (x + out, y + across, z + up), (depth, size_across, size_up), 0.0
            )

    box(glass, 0, 0, wide, high, 0.01, 0.06)
    for edge in (-1, 1):
        box("Timber", edge * wide / 2, 0, 0.07, high + 0.1, 0.03, 0.09)
        box("Timber", 0, edge * high / 2, wide + 0.12, 0.07, 0.03, 0.09)
        if shutters:
            box(shutters, edge * (wide / 2 + 0.16), 0, 0.22, high, 0.03, 0.05)
    box("Timber", 0, 0, 0.04, high, 0.04, 0.05)
    box("Timber", 0, high * 0.12, wide, 0.04, 0.04, 0.05)
    box("Stone", 0, -high / 2 - 0.07, wide + 0.25, 0.07, 0.07, 0.16)


def timber_frame(part, y, foot, wide, high):
    """Posts, beams and braces on the front of an upper floor."""
    for x in (-wide / 2 + 0.06, -wide / 6, wide / 6, wide / 2 - 0.06):
        part.box("Timber", (x, y, foot + high / 2), (0.12, 0.08, high), 0.01)
    for z in (0.06, high - 0.06):
        part.box("Timber", (0, y, foot + z), (wide, 0.09, 0.13), 0.01)
    lean = math.atan2(wide / 3 - 0.1, high * 0.9)
    for side in (-1, 1):
        part.box(
            "Timber",
            (side * wide / 3, y + 0.01, foot + high * 0.24),
            (0.09, 0.06, high * 0.42),
            0.0,
            (side * lean, "Y"),
        )


def door(part, x, y, name="Wood"):
    part.box("Stone", (x, y - 0.02, 0.92), (0.98, 0.14, 1.84), 0.03)
    part.box(name, (x, y - 0.06, 0.86), (0.74, 0.12, 1.62), 0.02)
    part.box("Window", (x, y - 0.12, 1.42), (0.34, 0.03, 0.24), 0.0)
    part.ball("Iron", (x + 0.25, y - 0.14, 0.85), 0.04, 1)
    part.box("Stone", (x, y - 0.32, 0.06), (1.15, 0.5, 0.12), 0.03)


def chimney(part, x, y, foot, high):
    part.box("PlasterRed", (x, y, foot + high / 2), (0.42, 0.42, high), 0.02)
    part.box("Stone", (x, y, foot + high), (0.54, 0.54, 0.12), 0.02)
    part.cone("Tiles", (x, y, foot + high + 0.05), 0.12, 0.10, 0.28, 8)


def town_house(name, wide, deep, floors, plaster, tiles, seed, shutters):
    """A stone ground floor, and floors of timber that each stand out a little."""
    rng = random.Random(seed)
    part = Part(name)
    part.box("Stone", (0, 0, 0.12), (wide + 0.2, deep + 0.2, 0.5), 0.05)
    part.box("Plaster", (0, 0, 1.05), (wide, deep, 2.1), 0.02)
    for corner in (-1, 1):
        for row in range(5):
            part.box(
                "Stone",
                (corner * (wide / 2 - 0.02), -deep / 2 + 0.02, 0.45 + row * 0.38),
                (0.34 if row % 2 else 0.24, 0.24, 0.32),
                0.03,
            )
    door(part, -wide * 0.22, -deep / 2)
    window(part, (wide * 0.22, -deep / 2, 1.2), 0.85, 0.9, True, shutters=shutters)
    foot, out = 2.1, 0.0
    for floor in range(floors):
        high, out = 1.75, out + 0.13
        w, d = wide + out, deep + out
        part.box("Timber", (0, 0, foot + 0.05), (w + 0.08, d + 0.08, 0.16), 0.02)
        part.box(plaster, (0, 0, foot + high / 2), (w, d, high), 0.01)
        timber_frame(part, -d / 2 - 0.02, foot, w, high)
        timber_frame(part, d / 2 + 0.02, foot, w, high)
        for x in (-w / 3, w / 3) if wide < 3.4 else (-w / 3, 0.0, w / 3):
            for y in (-1, 1):
                if y < 0:
                    window(
                        part,
                        (x, -d / 2 - 0.02, foot + 0.98),
                        0.58,
                        0.85,
                        rng.random() < 0.62,
                    )
        for side in (-1, 1):
            for y in (-d / 4, d / 4):
                if side > 0:
                    window(
                        part,
                        (w / 2, y, foot + 0.98),
                        0.55,
                        0.8,
                        rng.random() < 0.45,
                        "X",
                    )
                else:
                    lit = "Window" if rng.random() < 0.45 else "DarkWindow"
                    part.box(lit, (-w / 2, y, foot + 0.98), (0.08, 0.55, 0.8), 0.0)
                    part.box(
                        "Timber",
                        (-w / 2 - 0.02, y, foot + 0.98),
                        (0.08, 0.05, 0.8),
                        0.0,
                    )
                    part.box(
                        "Timber",
                        (-w / 2 - 0.02, y, foot + 0.55),
                        (0.12, 0.7, 0.08),
                        0.0,
                    )
        for y in (-1, 1):
            back = "Window" if rng.random() < 0.4 else "DarkWindow"
            if y > 0:
                part.box(back, (0, d / 2 + 0.02, foot + 0.98), (0.6, 0.08, 0.85), 0.0)
        foot += high
    w, d = wide + out, deep + out
    high = w * 0.62
    for y in (-d / 2 + 0.08, d / 2 - 0.08):
        gable_wall(part, plaster, y, foot, w, high)
    window(part, (0, -d / 2 - 0.02, foot + high * 0.34), 0.5, 0.62, rng.random() < 0.8)
    for x, lean in ((-w * 0.27, -1), (w * 0.27, 1)):
        part.box(
            "Timber",
            (x, -d / 2 - 0.03, foot + high * 0.44),
            (0.12, 0.08, math.hypot(w / 2, high) * 0.96),
            0.0,
            (-lean * math.atan2(w / 2, high), "Y"),
        )
    gable_roof(part, tiles, foot, w, d, high)
    chimney(part, w * 0.26, d * 0.22, foot + high * 0.35, high * 0.95)
    # A beam with a hook, to pull things up, as houses at a harbour have.
    part.box("Timber", (0, -d / 2 - 0.5, foot + high * 0.80), (0.10, 0.95, 0.10), 0.01)
    part.done()


def gable_house():
    town_house("GableHouse", 3.1, 3.3, 1, "Plaster", "Tiles", 3, "PlasterBlue")


def tall_house():
    town_house("TallHouse", 3.5, 3.5, 3, "PlasterRed", "TilesDark", 8, None)


def cottage():
    part = Part("Cottage")
    wide, deep, high = 3.2, 2.7, 1.9
    part.box("Stone", (0, 0, 0.1), (wide + 0.2, deep + 0.2, 0.45), 0.05)
    part.box("PlasterBlue", (0, 0, high / 2 + 0.05), (wide, deep, high), 0.02)
    door(part, 0.0, -deep / 2, "Tiles")
    for x, is_lit in ((-1.05, True), (1.05, True)):
        window(part, (x, -deep / 2, 1.1), 0.62, 0.72, is_lit, shutters="Plaster")
    for y in (-0.6, 0.6):
        window(part, (wide / 2, y, 1.1), 0.5, 0.65, y > 0, "X")
    for y in (-deep / 2 + 0.08, deep / 2 - 0.08):
        gable_wall(part, "PlasterBlue", y, high, wide, 1.75)
    window(part, (0, -deep / 2, high + 0.55), 0.45, 0.5, True)
    gable_roof(part, "Tiles", high, wide, deep, 1.75, 0.28)
    chimney(part, -0.75, 0.55, high + 0.6, 1.5)
    # Flowers below the windows, and a barrel at the door.
    for x in (-1.05, 1.05):
        part.box("Wood", (x, -deep / 2 - 0.2, 0.68), (0.8, 0.2, 0.16), 0.02)
        for step in range(4):
            part.ball(
                "Red" if step % 2 else "Needles",
                (x - 0.28 + step * 0.19, -deep / 2 - 0.2, 0.80),
                0.09,
                1,
                smooth=False,
            )
    part.cone("Wood", (1.75, -deep / 2 + 0.1, 0.0), 0.24, 0.24, 0.65, 10, bevel=0.03)
    for z in (0.15, 0.48):
        part.cone("Iron", (1.75, -deep / 2 + 0.1, z), 0.255, 0.255, 0.05, 10)
    part.done()


# -- What stands once ---------------------------------------------------------------------


def church():
    part = Part("Church")
    # The nave, with buttresses and high windows.
    part.box("Stone", (0, 3.2, 0.2), (5.6, 9.0, 0.6), 0.06)
    part.box("Stone", (0, 3.2, 2.6), (5.0, 8.4, 5.2), 0.04)
    for y in (0.0, 2.2, 4.4, 6.6):
        for side in (-1, 1):
            part.box("Stone", (side * 2.75, y, 1.9), (0.55, 0.5, 3.9), 0.05)
            part.box(
                "Window" if (y + side) % 3 else "DarkWindow",
                (side * 2.5, y + 1.05, 3.0),
                (0.10, 0.62, 2.1),
                0.0,
            )
            part.box("Stone", (side * 2.54, y + 1.05, 3.0), (0.08, 0.06, 2.1), 0.0)
            part.ball("Window", (side * 2.5, y + 1.05, 4.05), (0.05, 0.31, 0.31), 1)
    gable_wall(part, "Stone", 7.3, 5.2, 5.0, 3.6)
    shifted = Part("Roof", (0, 3.2, 0))
    gable_roof(shifted, "TilesDark", 5.2, 5.0, 8.4, 3.6, 0.25)
    shifted.done()
    # The tower in front of it.
    part.box("Stone", (0, -2.2, 0.3), (3.9, 3.9, 0.9), 0.08)
    part.box("Stone", (0, -2.2, 4.6), (3.3, 3.3, 9.2), 0.05)
    for z in (3.6, 6.4, 9.2):
        part.box("Stone", (0, -2.2, z), (3.6, 3.6, 0.24), 0.04)
    for x in (-1, 1):
        for y in (-1, 1):
            part.box("Stone", (x * 1.6, -2.2 + y * 1.6, 4.4), (0.5, 0.5, 9.0), 0.06)
            part.cone("TilesDark", (x * 1.6, -2.2 + y * 1.6, 9.2), 0.42, 0.03, 1.7, 6)
    for turn in range(4):
        angle = turn * math.pi / 2
        out = (math.cos(angle) * 1.66, -2.2 + math.sin(angle) * 1.66)
        wide = (0.10, 0.9) if turn % 2 == 0 else (0.9, 0.10)
        # Where the bells hang, and the clock below them.
        part.box("Window", (*out, 7.8), (*wide, 1.7), 0.0)
        for bar in range(4):
            part.box(
                "Timber",
                (*out, 7.2 + bar * 0.4),
                (wide[0] + 0.05, wide[1] + 0.05, 0.07),
                0.0,
            )
        axis = "Y" if turn % 2 == 0 else "X"
        lean = math.pi / 2 if turn in (0, 3) else -math.pi / 2
        part.cone("Window", (*out, 5.1), 0.62, 0.62, 0.10, 24, turn=(lean, axis))
        # Five minutes to twelve.
        for hand, long in ((0.0, 0.40), (0.5, 0.52)):
            across, up = math.sin(hand) * long / 2, math.cos(hand) * long / 2
            if turn % 2 == 0:
                at = (out[0] * 1.075, out[1] + across, 5.1 + up)
                part.box("Iron", at, (0.05, 0.07, long), 0.0, (-hand, "X"))
            else:
                at = (across, -2.2 + (out[1] + 2.2) * 1.075, 5.1 + up)
                part.box("Iron", at, (0.07, 0.05, long), 0.0, (hand, "Y"))
    part.cone("TilesDark", (0, -2.2, 9.3), 2.15, 0.04, 6.6, 8)
    part.ball("Gold", (0, -2.2, 15.95), 0.16, 2)
    part.box("Gold", (0, -2.2, 16.5), (0.07, 0.07, 1.0), 0.0)
    part.box("Gold", (0, -2.2, 16.6), (0.55, 0.07, 0.07), 0.0)
    part.box("Stone", (0, -3.95, 1.3), (1.7, 0.4, 2.6), 0.05)
    part.box("Wood", (0, -4.1, 1.1), (1.15, 0.2, 2.1), 0.03)
    part.ball("Window", (0, -3.92, 3.25), (0.55, 0.1, 0.55), 2)
    for step in range(3):
        part.box(
            "Stone",
            (0, -4.5 - step * 0.3, 0.30 - step * 0.12),
            (2.4 + step * 0.5, 0.6, 0.14),
            0.02,
        )
    part.done()


def city_gate():
    """Two round towers and an arch. The street goes along X through it."""
    part = Part("CityGate")
    for side in (-1, 1):
        y = side * 2.5
        part.cone("Stone", (0, y, -0.1), 1.35, 1.2, 0.8, 14, bevel=0.04)
        part.cone("Stone", (0, y, 0.5), 1.12, 1.02, 4.9, 14)
        part.cone("Stone", (0, y, 5.3), 1.05, 1.3, 0.35, 14, bevel=0.03)
        for index in range(9):
            angle = 2 * math.pi * index / 9
            part.box(
                "Stone",
                (1.14 * math.cos(angle), y + 1.14 * math.sin(angle), 5.85),
                (0.22, 0.42, 0.45),
                0.03,
                (angle, "Z"),
            )
        part.cone("Tiles", (0, y, 5.75), 1.05, 0.04, 2.3, 12)
        for angle, z in ((0.0, 2.2), (0.5, 3.7), (3.3, 3.0)):
            part.box(
                "Window",
                (1.05 * math.cos(angle), y + 1.05 * math.sin(angle), z),
                (0.14, 0.22, 0.6),
                0.0,
                (angle, "Z"),
            )
    for index in range(9):
        angle = math.pi * (index + 0.5) / 9
        part.box(
            "Stone",
            (0, 1.55 * math.cos(angle), 2.3 + 1.45 * math.sin(angle)),
            (1.5, 0.62, 0.52),
            0.03,
            (angle - math.pi / 2, "X"),
        )
    part.box("Stone", (0, 0, 4.55), (1.4, 3.4, 0.9), 0.04)
    for step in range(5):
        part.box("Stone", (0, -1.4 + step * 0.7, 5.2), (1.4, 0.38, 0.42), 0.03)
    # The bars of the gate are up.
    for step in range(6):
        part.box("Iron", (0.3, -1.1 + step * 0.44, 3.35), (0.07, 0.07, 1.0), 0.0)
    part.done()


def crane():
    """An old harbour crane of wood, with its arm over the water."""
    part = Part("Crane")
    part.box("Stone", (0, 0, 0.15), (2.6, 2.6, 0.5), 0.05)
    part.box("Wood", (0, 0, 1.6), (1.7, 1.9, 2.5), 0.03)
    for x in (-0.8, 0.8):
        for y in (-0.9, 0.9):
            part.box("Timber", (x, y, 1.6), (0.18, 0.18, 2.6), 0.01)
    part.box("Timber", (0, 0, 2.9), (2.0, 2.2, 0.16), 0.02)
    shifted = Part("Cover")
    gable_roof(shifted, "TilesDark", 2.95, 1.8, 2.0, 1.1, 0.2)
    shifted.done()
    part.box("Window", (0.86, 0, 1.8), (0.06, 0.5, 0.5), 0.0)
    lean = 0.75
    part.box("Timber", (0, -2.2, 4.3), (0.24, 0.24, 5.4), 0.02, (lean, "X"))
    part.box("Timber", (0, -1.4, 3.1), (0.16, 0.16, 3.0), 0.02, (lean + 0.5, "X"))
    part.cone("Iron", (-0.12, -4.0, 6.2), 0.26, 0.26, 0.24, 14, turn=(math.pi / 2, "Y"))
    part.box("Joint", (0, -4.25, 4.5), (0.04, 0.04, 3.4), 0.0)
    part.box("Wood", (0, -4.25, 2.5), (0.95, 0.75, 0.70), 0.03)
    for x in (-0.3, 0.3):
        part.box("Iron", (x, -4.25, 2.5), (0.06, 0.79, 0.74), 0.0)
    part.done()


def hull(part):
    """Sides that are bent along the ship and in its height, and a deck."""
    rows, rings = 16, 7
    points = []
    for row in range(rows + 1):
        along = -3.1 + 6.2 * row / rows
        part_of = along / 3.1
        # Pointed in front, and cut off straight behind.
        full = 1.0 - max(0.0, -part_of) ** 2.4 - 0.30 * max(0.0, part_of) ** 3
        rise = 0.42 * part_of**2
        ring = []
        for step in range(rings):
            angle = math.pi * step / (rings - 1)
            out = math.copysign(abs(math.cos(angle)) ** 0.6, math.cos(angle))
            ring.append(
                part.bm.verts.new(
                    (
                        1.02 * max(full, 0.03) * out,
                        along,
                        0.62 + rise - (0.95 + rise * 0.6) * math.sin(angle) ** 0.8,
                    )
                )
            )
        points.append(ring)
    sides, deck = [], []
    for near, far in zip(points, points[1:], strict=False):
        for step in range(rings - 1):
            sides.append(
                part.bm.faces.new(
                    (near[step], far[step], far[step + 1], near[step + 1])
                )
            )
        deck.append(part.bm.faces.new((near[-1], far[-1], far[0], near[0])))
    sides.append(part.bm.faces.new(points[-1]))
    part._take(sides, "Wood", True)
    part._take(deck, "Plaster", False)
    # The rail follows the side of the hull.
    for near, far in zip(points, points[1:], strict=False):
        for edge in (0, -1):
            start, end = near[edge].co, far[edge].co
            middle, way = (start + end) / 2, end - start
            part.box(
                "Timber",
                (middle.x, middle.y, middle.z + 0.06),
                (0.10, way.length + 0.06, 0.16),
                0.0,
                (-math.atan2(way.x, way.y), "Z"),
            )


def boat():
    """A small ship with its sails down."""
    part = Part("Boat")
    hull(part)
    part.box("Wood", (0, 1.5, 1.05), (1.0, 1.4, 0.8), 0.04)
    part.box("Tiles", (0, 1.5, 1.5), (1.2, 1.6, 0.12), 0.03)
    for side in (-1, 1):
        part.box("Window", (side * 0.51, 1.5, 1.1), (0.04, 0.5, 0.32), 0.0)
    part.cone("Timber", (0, -0.5, 0.5), 0.09, 0.05, 5.4, 8)
    part.box("Timber", (0, 0.7, 1.95), (0.08, 2.6, 0.08), 0.0)
    part.cone("Sail", (0, -0.5, 2.1), 0.17, 0.13, 2.5, 8, turn=(-math.pi / 2, "X"))
    part.box("Timber", (0, -0.5, 4.4), (1.7, 0.07, 0.07), 0.0)
    part.ball("Flame", (0, 2.3, 1.75), 0.09, 1)
    part.done()


def street_lamp():
    part = Part("StreetLamp")
    part.cone("Iron", (0, 0, 0), 0.20, 0.13, 0.30, 8, bevel=0.02)
    part.cone("Iron", (0, 0, 0.3), 0.055, 0.045, 2.1, 8)
    part.ball("Iron", (0, 0, 1.2), 0.09, 1)
    part.box("Iron", (0, 0, 2.25), (0.5, 0.05, 0.05), 0.0)
    part.cone("Iron", (0, 0, 2.4), 0.10, 0.19, 0.08, 6)
    part.cone("Flame", (0, 0, 2.48), 0.12, 0.17, 0.34, 6)
    for index in range(6):
        angle = 2 * math.pi * index / 6
        part.box(
            "Iron",
            (0.165 * math.cos(angle), 0.165 * math.sin(angle), 2.65),
            (0.025, 0.025, 0.38),
            0.0,
        )
    part.cone("Iron", (0, 0, 2.82), 0.26, 0.03, 0.22, 6)
    part.ball("Iron", (0, 0, 3.07), 0.04, 1)
    part.done()


def streets():
    """The ground up to the quay, the stones of the streets, and the place around the
    old light."""
    rng = random.Random(5)
    ground = Part("Ground")
    west, south, east, north = city.GROUND
    ground.box(
        "Paving",
        ((west + east) / 2, (south + north) / 2, -2.0),
        (east - west, north - south, 3.92),
        0.0,
    )
    # The edge of the quay, with posts for the ropes.
    x = west
    while x < east:
        wide = rng.uniform(1.0, 1.7)
        ground.box(
            "Stone", (x + wide / 2, south + 0.25, -0.02), (wide - 0.05, 0.8, 0.26), 0.04
        )
        ground.box(
            "Rock", (x + wide / 2, south - 0.02, -0.75), (wide - 0.06, 0.25, 1.1), 0.04
        )
        x += wide
    for step in range(int((east - west) / 5)):
        x = west + 2.5 + step * 5.0
        ground.cone("Iron", (x, south + 0.35, 0.08), 0.14, 0.11, 0.34, 8)
        ground.ball("Iron", (x, south + 0.35, 0.46), (0.19, 0.19, 0.10), 1)
    ground.done()

    stones = Part("Cobbles")
    step = 0.46
    x_count, y_count = int(64 / step), int(52 / step)
    for i in range(x_count):
        for j in range(y_count):
            x = -32.0 + i * step
            y = -18.0 + j * step
            away = city.distance_to_path(x, y)
            to_light = math.hypot(x - city.OLD_LIGHT[0], y - city.OLD_LIGHT[1])
            if away > city.STREET_HALF_WIDTH and to_light > 4.6:
                continue
            is_edge = away > city.STREET_HALF_WIDTH - 0.24 and to_light > 4.4
            stones.box(
                "Stone"
                if is_edge
                else "CobbleLight"
                if rng.random() < 0.3
                else "Cobble",
                (x + rng.uniform(-0.02, 0.02), y + rng.uniform(-0.02, 0.02), 0.0),
                (
                    step - 0.05,
                    step - 0.05,
                    0.10 if is_edge else rng.uniform(0.05, 0.08),
                ),
                0.0,
            )
    stones.done()


def letters(name, lines):
    """Golden letters that stand upright, and look along -Y."""
    made = []
    for text, size, height in lines:
        curve = bpy.data.curves.new(name, "FONT")
        curve.body, curve.size = text, size
        curve.align_x = "CENTER"
        curve.extrude, curve.bevel_depth, curve.bevel_resolution = (
            0.09 * size,
            0.018 * size,
            2,
        )
        curve.offset = 0.012 * size
        line = bpy.data.objects.new(name, curve)
        line.location, line.rotation_euler = (0.0, 0.0, height), (math.pi / 2, 0.0, 0.0)
        bpy.context.scene.collection.objects.link(line)
        made.append(line)
    bpy.ops.object.select_all(action="DESELECT")
    for line in made:
        line.select_set(True)
    bpy.context.view_layer.objects.active = made[0]
    bpy.ops.object.convert(target="MESH")
    bpy.ops.object.join()
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    joined = bpy.context.view_layer.objects.active
    joined.name = joined.data.name = name
    joined.data.materials.clear()
    joined.data.materials.append(material("Gold"))


def bravo():
    letters("Bravo", (("BRAVO!", 3.4, 4.6), ("YOU WON!", 2.1, 2.2)))


def finale():
    letters("Finale", (("THE CITY IS SAFE", 1.9, 5.2), ("BRAVO!", 3.4, 1.9)))


if __name__ == "__main__":
    write_models(
        {
            "Bravo": (bravo, 26.0, 4.6),
            "Finale": (finale, 34.0, 4.6),
            "GableHouse": (gable_house, 13.0, 3.0),
            "Cottage": (cottage, 10.0, 1.7),
            "TallHouse": (tall_house, 19.0, 5.0),
            "Church": (church, 34.0, 6.5),
            "CityGate": (city_gate, 17.0, 3.4),
            "Crane": (crane, 17.0, 3.2),
            "Boat": (boat, 14.0, 2.2),
            "StreetLamp": (street_lamp, 6.0, 1.5),
            "Streets": (streets, 78.0, 0.0),
        }
    )
