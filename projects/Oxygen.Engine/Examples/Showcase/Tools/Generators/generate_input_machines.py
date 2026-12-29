#!/usr/bin/env python3
"""Generate the InputMachines scene and its descriptors.

Ten machines on two steps, one for each kind of trigger, and a rover before them,
in metres (X to the right of the picture, Y away from it, Z up). The input file
says which key does what, and one small script moves each machine. Generation is
deterministic; rerun after editing, with the repository's Python environment:

    python Tools/Generators/generate_input_machines.py

It rewrites the scene descriptor, the materials, the pictures of the signs, the
input file and the example's import manifest. The scripts in
Content/Scenes/InputMachines are written by hand.
"""

from __future__ import annotations

import argparse
import math
import uuid
from pathlib import Path
from typing import Any

from generate_city import (
    PROJECT,
    SURFACE_ID,
    format_like_the_repository,
    look_rotation,
    schema_version,
    write_json,
)
from generate_tower_defence import action, hold, light, press
from PIL import Image, ImageDraw, ImageFont

SCENE_NAME = "InputMachines"
HERE = PROJECT / "Content" / "Scenes" / SCENE_NAME
FOLDER = f"/Showcase/Scenes/{SCENE_NAME}"
IMAGES = PROJECT / "Content" / "SourceMedia" / "Images" / SCENE_NAME
INPUT = "input_machines.input"
SHAPES = "/Engine/Generated/BasicShapes"
SHAPES_REVISION = "70d2458daeb2184329ef81aef4e913cb828e2494a8cd5eda069969aff3f64aa6"

Json = dict[str, Any]
Place = tuple[float, float, float]

# -- Colours ---------------------------------------------------------------------------

PAINTS: dict[str, tuple[float, float, float]] = {
    "Floor": (0.06, 0.07, 0.085),
    "Step": (0.11, 0.125, 0.15),
    "Stone": (0.30, 0.33, 0.38),
    "Dark": (0.035, 0.04, 0.05),
    "Orange": (0.80, 0.24, 0.045),
    "Teal": (0.04, 0.36, 0.40),
    "Cream": (0.74, 0.64, 0.44),
    "Red": (0.62, 0.05, 0.035),
}
# What shines: the lamps, which say what the action does, and a few parts.
GLOWS: dict[str, tuple[tuple[float, float, float], float]] = {
    "Ongoing": ((1.0, 0.62, 0.08), 1.7),
    "Triggered": ((0.12, 0.42, 1.0), 2.6),
    "Completed": ((0.10, 0.85, 0.25), 1.8),
    "Canceled": ((1.0, 0.09, 0.05), 2.4),
    "Warm": ((1.0, 0.72, 0.36), 3.2),
}

# -- Machines ----------------------------------------------------------------------------

# The name of the action, and what stands on the sign.
MACHINES = (
    ("Pressed", "1", "Pressed"),
    ("Released", "2", "Released"),
    ("Down", "3", "Down"),
    ("Hold", "4", "Hold"),
    ("HoldAndRelease", "5", "Hold, let go"),
    ("Pulse", "6", "Pulse"),
    ("Tap", "7", "Tap"),
    ("Chord", "Shift+8", "Chord"),
    ("Chain", "9, 0", "Chain"),
    ("Combo", "J K L", "Combo"),
)
SIGNS = {name: (key, title) for name, key, title in MACHINES} | {
    "Drive": ("Tab", "Drive")
}


def sign_image(key: str, title: str) -> Image.Image:
    """A key cap, and what it does."""
    image = Image.new("RGB", (512, 112), (16, 18, 23))
    draw = ImageDraw.Draw(image)
    bold, plain = ImageFont.load_default(66), ImageFont.load_default(62)
    key_width = draw.textlength(key, font=bold) + 34
    left = (512 - key_width - 18 - draw.textlength(title, font=plain)) / 2
    draw.rounded_rectangle((left, 12, left + key_width, 100), 14, fill=(232, 235, 241))
    draw.text((left + 17, 56), key, font=bold, fill=(18, 20, 26), anchor="lm")
    draw.text(
        (left + key_width + 18, 56),
        title,
        font=plain,
        fill=(222, 226, 233),
        anchor="lm",
    )
    return image


def material_documents() -> dict[str, Json]:
    def document(name: str, parameters: Json) -> Json:
        return {
            "name": name,
            "domain": "opaque",
            "alpha_mode": "opaque",
            "parameters": {"metalness": 0.0, "ambient_occlusion": 1.0, **parameters},
        }

    made = {
        name: document(name, {"base_color": [*color, 1.0], "roughness": 0.55})
        for name, color in PAINTS.items()
    }
    for name, (color, intensity) in GLOWS.items():
        made[name] = document(
            name,
            {
                "base_color": [*color, 1.0],
                "roughness": 0.5,
                "emissive_color": list(color),
                "emissive_intensity": intensity,
            },
        )
    for name in SIGNS:
        made[f"Sign{name}"] = document(
            f"Sign{name}", {"base_color": [1.0, 1.0, 1.0, 1.0], "roughness": 0.9}
        )
        made[f"Sign{name}"]["textures"] = {
            "base_color": {"virtual_path": f"Sign{name}.otex"}
        }
    return made


# -- Input ---------------------------------------------------------------------------------

TRIGGERED = 16  # The bit of `ActionState` that completes a step of the combo.
COMBO_KEYS = "JKL"


def when(name: str, slot: str, *triggers: Json, **more: Any) -> Json:
    return {"action": name, "slot": slot, "triggers": list(triggers), **more}


def trigger(kind: str, behavior: str = "explicit", **settings: Any) -> Json:
    return {"type": kind, "behavior": behavior, **settings}


def shares(name: str, kind: str = "bool") -> Json:
    """An action that leaves its key to others, too."""
    return {"name": name, "type": kind, "consumes_input": False}


def input_document() -> Json:
    shift = trigger("chord", "implicit", linked_action="Shift")
    parked = trigger("chord", "blocker", linked_action="Brake")
    moves = [
        when(name, slot, trigger("down"), parked, scale=scale)
        for name in ("Move", "MoveStrongest")
        for slot, scale in (
            ("W", [0.0, 1.0]),
            ("S", [0.0, -1.0]),
            ("A", [-1.0, 0.0]),
            ("D", [1.0, 0.0]),
        )
    ]
    steps = [f"Step{key}" for key in COMBO_KEYS]
    return {
        "actions": [
            shares("Shift"),
            *(action(name) for name, _, _ in MACHINES),
            *(shares(step) for step in steps),
            action("Draw"),
            action("GetIn"),
            action("GetOut"),
            # The same keys, added up in two ways. Neither takes them from the other.
            {**shares("Move", "axis2d"), "accumulation": "cumulative"},
            shares("MoveStrongest", "axis2d"),
            action("Turn", "axis1d", adds_up=True),
            action("Brake"),
            action("Lights"),
        ],
        "contexts": [
            {
                "name": "Modifiers",
                "priority": 1000,
                "mappings": [hold("Shift", "LeftShift"), hold("Shift", "RightShift")],
            },
            {
                "name": "Driving",
                "priority": 200,
                "mappings": [
                    # First, because it blocks the others.
                    hold("Brake", "Space"),
                    *moves,
                    hold("Turn", "Q", (1.0, 1.0)),
                    hold("Turn", "E", (-1.0, -1.0)),
                    press("Lights", "1"),
                    press("GetOut", "Tab"),
                ],
            },
            {
                "name": "Machines",
                "priority": 100,
                "mappings": [
                    when("Pressed", "1", trigger("pressed")),
                    when("Released", "2", trigger("released")),
                    when("Down", "3", trigger("down")),
                    when("Hold", "4", trigger("hold", hold_time=1.0)),
                    when(
                        "HoldAndRelease",
                        "5",
                        trigger("hold_and_release", hold_time=0.4),
                    ),
                    when("Pulse", "6", trigger("pulse", interval=0.35)),
                    when("Tap", "7", trigger("tap", hold_time=0.25)),
                    when("Chord", "8", trigger("down"), shift),
                    when("Draw", "9", trigger("hold", hold_time=0.6)),
                    # After what it follows, so that it sees it.
                    when("Chain", "0", trigger("action_chain", linked_action="Draw")),
                    *(press(f"Step{key}", key) for key in COMBO_KEYS),
                    # After its steps, so that it sees them.
                    when(
                        "Combo",
                        COMBO_KEYS[-1],
                        trigger(
                            "combo",
                            combo_actions=[
                                {
                                    "action": step,
                                    "completion_states": TRIGGERED,
                                    "time_to_complete": 0.6,
                                }
                                for step in steps
                            ],
                        ),
                    ),
                    press("GetIn", "Tab"),
                ],
            },
        ],
    }


# -- The scene --------------------------------------------------------------------------------

HIDDEN: Json = {"visible": "hidden", "casts_shadows": "off", "receives_shadows": "off"}
FLAT: Json = {"visible": "shown", "casts_shadows": "off", "receives_shadows": "on"}


class Scene:
    def __init__(self) -> None:
        self.nodes: list[Json] = []
        self.renderables: list[Json] = []
        self.bindings: list[Json] = []

    def group(
        self,
        name: str,
        parent: int | None,
        at: Place,
        *,
        rotation: list[float] | None = None,
        scale: Place = (1.0, 1.0, 1.0),
        flags: Json | None = None,
    ) -> int:
        node: Json = {
            "id": str(
                uuid.uuid5(
                    uuid.NAMESPACE_URL, f"oxygen-example/{SCENE_NAME}/{len(self.nodes)}"
                )
            ),
            "name": name,
            "transform": {
                "translation": [round(value, 3) for value in at],
                "rotation": rotation or [0.0, 0.0, 0.0, 1.0],
                "scale": [round(value, 3) for value in scale],
            },
        }
        if parent is not None:
            node["parent"] = parent
        if flags is not None:
            node["flags"] = flags
        self.nodes.append(node)
        return len(self.nodes) - 1

    def shape(
        self,
        name: str,
        parent: int,
        shape: str,
        paint: str,
        at: Place,
        size: Place,
        **more: Any,
    ) -> int:
        node = self.group(name, parent, at, scale=size, **more)
        self.renderables.append(
            {
                "node": node,
                "geometry_ref": f"{SHAPES}/{shape}.ogeo",
                "overrides": {
                    "parts": [
                        {
                            "kind": "surface",
                            "id": SURFACE_ID,
                            "layout_revision": SHAPES_REVISION,
                            "values": {"/material": f"{paint}.omat"},
                        }
                    ]
                },
            }
        )
        return node

    def bind(self, node: int, script: str, **params: tuple[str, Any]) -> None:
        self.bindings.append(
            {
                "node_index": node,
                "slot_id": str(
                    uuid.uuid5(uuid.NAMESPACE_URL, f"{SCENE_NAME}/{script}/{node}")
                ),
                "script_virtual_path": f"{script}.oscript",
                "execution_order": 0,
                "params": [
                    {
                        "key": key,
                        "type": kind,
                        "value": {"node": value} if kind == "node" else value,
                    }
                    for key, (kind, value) in params.items()
                ],
            }
        )


def node(index: int) -> tuple[str, int]:
    return "node", index


def does(name: str) -> tuple[str, str]:
    return "asset", f"{INPUT}/{name}.oiact"


def paint(name: str) -> tuple[str, str]:
    return "asset", f"{name}.omat"


BASE_HEIGHT = 0.24
SIGN_SIZE = (2.1, 1.0, 0.46)  # As wide and high as its picture.
STEP_HEIGHT = 0.9


def add_machine(scene: Scene, root: int, index: int) -> int:
    """A base with a sign and a lamp. Returns the node for what stands on it."""
    name, _, _ = MACHINES[index]
    column, is_behind = index % 5, index >= 5
    machine = scene.group(
        name,
        root,
        ((column - 2) * 2.75, 3.3 if is_behind else -0.4, STEP_HEIGHT * is_behind),
    )
    middle = BASE_HEIGHT / 2
    scene.shape(
        "Base", machine, "Cube", "Stone", (0, 0, middle), (1.9, 1.6, BASE_HEIGHT)
    )
    scene.shape(
        "Sign", machine, "Quad", f"Sign{name}", (0, -0.96, 0.19), SIGN_SIZE,
        rotation=[round(math.sin(-0.35), 6), 0.0, 0.0, round(math.cos(-0.35), 6)],
        flags=FLAT,
    )  # fmt: skip
    lamp = scene.shape(
        "Lamp", machine, "Sphere", "Dark", (0.72, -0.55, BASE_HEIGHT + 0.1), (0.28,) * 3
    )
    scene.bind(
        lamp,
        "lamp",
        action=does(name),
        ongoing=paint("Ongoing"),
        triggered=paint("Triggered"),
        completed=paint("Completed"),
        canceled=paint("Canceled"),
    )
    return scene.group("Top", machine, (0, 0, BASE_HEIGHT))


def add_machines(scene: Scene, root: int) -> None:
    tops = {
        name: add_machine(scene, root, index)
        for index, (name, _, _) in enumerate(MACHINES)
    }

    top = tops["Pressed"]
    ball = scene.shape("Ball", top, "Sphere", "Orange", (0, 0, 0.34), (0.68,) * 3)
    scene.bind(top, "ball", action=does("Pressed"), ball=node(ball))

    top = tops["Released"]
    spring = scene.group("Spring", top, (0, 0, 0.55))
    scene.shape("Rod", spring, "Cylinder", "Dark", (0, 0, -0.28), (0.14, 0.14, 0.56))
    scene.shape("Plate", spring, "Cylinder", "Teal", (0, 0, 0.04), (0.9, 0.9, 0.09))
    ball = scene.shape("Ball", top, "Sphere", "Orange", (0, 0, 0.88), (0.48,) * 3)
    scene.bind(
        top, "spring", action=does("Released"), spring=node(spring), ball=node(ball)
    )

    top = tops["Down"]
    scene.shape("Post", top, "Cylinder", "Dark", (0, 0.12, 0.5), (0.14, 0.14, 1.0))
    fan = scene.group("Fan", top, (0, -0.05, 1.0))
    scene.shape("Hub", fan, "Sphere", "Cream", (0, 0, 0), (0.24,) * 3)
    for blade in range(3):
        turn = math.tau * blade / 3
        scene.shape(
            "Blade", fan, "Cube", "Teal",
            (0.36 * math.cos(turn), 0, 0.36 * math.sin(turn)), (0.62, 0.05, 0.24),
            rotation=[0.0, round(math.sin(-turn / 2), 6), 0.0, round(math.cos(-turn / 2), 6)],
        )  # fmt: skip
    scene.bind(top, "fan", action=does("Down"), fan=node(fan))

    top = tops["Hold"]
    scene.shape("Treasure", top, "Cube", "Warm", (0, 0.3, 0.42), (0.5, 0.06, 0.8))
    left = scene.shape(
        "Left door", top, "Cube", "Teal", (-0.23, 0, 0.5), (0.45, 0.12, 1.0)
    )
    right = scene.shape(
        "Right door", top, "Cube", "Teal", (0.23, 0, 0.5), (0.45, 0.12, 1.0)
    )
    gauge = scene.shape(
        "Gauge", top, "Cube", "Ongoing", (0, -0.42, 0.05), (1.0, 0.1, 0.1)
    )
    scene.bind(
        top,
        "door",
        action=does("Hold"),
        left=node(left),
        right=node(right),
        gauge=node(gauge),
    )

    top = tops["HoldAndRelease"]
    scene.shape("Pad", top, "Cylinder", "Dark", (0.1, 0, 0.06), (0.62, 0.62, 0.12))
    rocket = scene.group("Rocket", top, (0.1, 0, 0.12))
    scene.shape("Body", rocket, "Cylinder", "Cream", (0, 0, 0.34), (0.28, 0.28, 0.6))
    scene.shape("Nose", rocket, "Cone", "Red", (0, 0, 0.78), (0.28, 0.28, 0.28))
    fire = scene.shape("Fire", rocket, "Cone", "Warm", (0, 0, -0.12), (0.22, 0.22, 0.4),
        rotation=[1.0, 0.0, 0.0, 0.0], flags=HIDDEN)  # fmt: skip
    gauge = scene.shape(
        "Gauge", top, "Cube", "Ongoing", (-0.55, 0, 0.5), (0.12, 0.12, 1.0)
    )
    scene.bind(
        top, "rocket", action=does("HoldAndRelease"), rocket=node(rocket), fire=node(fire),
        gauge=node(gauge),
    )  # fmt: skip

    top = tops["Pulse"]
    drum = scene.shape(
        "Drum", top, "Cylinder", "Teal", (0, 0, 0.18), (0.86, 0.86, 0.36)
    )
    rings = scene.group("Rings", top, (0, 0, 0.4))
    scene.bind(
        top,
        "drum",
        action=does("Pulse"),
        drum=node(drum),
        rings=node(rings),
        ring=paint("Warm"),
    )

    top = tops["Tap"]
    scene.shape("Post", top, "Cylinder", "Dark", (0, 0, 0.35), (0.14, 0.14, 0.7))
    bulb = scene.shape("Bulb", top, "Sphere", "Cream", (0, 0, 0.94), (0.6,) * 3)
    shine = scene.group("Shine", top, (0, -0.2, 1.3), flags=HIDDEN)
    scene.bind(
        top,
        "bulb",
        action=does("Tap"),
        bulb=node(bulb),
        shine=node(shine),
        glow=paint("Warm"),
    )

    top = tops["Chord"]
    left = scene.shape("Shift half", top, "Cube", "Stone", (-0.6, 0, 0.42), (0.46,) * 3)
    right = scene.shape("Key half", top, "Cube", "Stone", (0.6, 0, 0.42), (0.46,) * 3)
    scene.bind(
        top, "halves", action=does("Chord"), shift=does("Shift"), left=node(left),
        right=node(right), glow=paint("Ongoing"), whole=paint("Triggered"),
    )  # fmt: skip

    top = tops["Chain"]
    bow = scene.group("Bow", top, (-0.35, 0, 0.62))
    for name, up in (("Upper limb", 1), ("Lower limb", -1)):
        scene.shape(
            name, bow, "Cube", "Orange", (-0.09, 0, 0.21 * up), (0.07, 0.07, 0.47),
            rotation=[0.0, round(math.sin(-0.202 * up), 6), 0.0, round(math.cos(0.202), 6)],
        )  # fmt: skip
    upper, lower = (
        scene.shape(name, bow, "Cube", "Cream", (-0.18, 0, z), (0.03, 0.03, 0.42))
        for name, z in (("Upper string", 0.21), ("Lower string", -0.21))
    )
    arrow = scene.group("Arrow", bow, (-0.18, 0, 0))
    scene.shape("Shaft", arrow, "Cube", "Cream", (0.33, 0, 0), (0.66, 0.04, 0.04))
    to_the_right = [0.0, round(math.sin(math.pi / 4), 6), 0.0, round(math.cos(math.pi / 4), 6)]  # fmt: skip
    scene.shape("Head", arrow, "Cone", "Stone", (0.74, 0, 0), (0.13, 0.13, 0.18),
        rotation=to_the_right)  # fmt: skip
    # The target looks at the bow, and a little at who plays.
    half = math.sin(math.pi / 4)
    facing = [round(0.6 * half, 6), round(-0.8 * half, 6), 0.0, round(half, 6)]
    scene.shape("Post", top, "Cylinder", "Dark", (0.8, 0.05, 0.3), (0.08, 0.08, 0.6))
    for name, color, width, depth in (
        ("Target", "Cream", 0.7, 0.08),
        ("Ring", "Red", 0.46, 0.1),
        ("Middle", "Cream", 0.2, 0.12),
    ):
        scene.shape(name, top, "Cylinder", color, (0.8, 0, 0.62), (width, width, depth),
            rotation=facing)  # fmt: skip
    scene.bind(
        top, "bow", draw=does("Draw"), shoot=does("Chain"), arrow=node(arrow),
        upper=node(upper), lower=node(lower), ready=paint("Warm"),
    )  # fmt: skip

    top = tops["Combo"]
    blocks = [
        scene.shape(
            f"Block{key}",
            top,
            "Cube",
            color,
            (0, 0, 0.2 + 0.38 * index),
            (0.42, 0.42, 0.34),
            flags=HIDDEN,
        )  # fmt: skip
        for index, (key, color) in enumerate(
            zip(COMBO_KEYS, ("Orange", "Teal", "Cream"), strict=True)
        )
    ]
    scene.bind(
        top, "tower", action=does("Combo"),
        **{f"step_{key.lower()}": does(f"Step{key}") for key in COMBO_KEYS},
        **{f"block_{key.lower()}": node(block) for key, block in zip(COMBO_KEYS, blocks, strict=True)},
    )  # fmt: skip


def add_rover(scene: Scene, root: int) -> tuple[int, int]:
    """Returns its headlight, and the light that shows what the brake does."""
    rover = scene.group("Rover", root, (0, -3.3, 0))
    scene.shape("Body", rover, "Cube", "Orange", (0, 0, 0.3), (0.85, 1.3, 0.3))
    scene.shape("Cabin", rover, "Cube", "Cream", (0, -0.12, 0.58), (0.62, 0.62, 0.28))
    for x in (-0.46, 0.46):
        for y in (-0.42, 0.42):
            scene.shape(
                "Wheel", rover, "Cylinder", "Dark", (x, y, 0.2), (0.4, 0.4, 0.14),
                rotation=[0.0, round(math.sin(math.pi / 4), 6), 0.0, round(math.cos(math.pi / 4), 6)],
            )  # fmt: skip
    stop = scene.shape(
        "Stop light",
        rover,
        "Cube",
        "Canceled",
        (0, -0.67, 0.34),
        (0.6, 0.04, 0.08),
        flags=HIDDEN,
    )
    headlight = scene.group(
        "Headlight",
        rover,
        (0, 0.72, 0.42),
        rotation=look_rotation((0.0, 1.0, -0.3)),
        flags=HIDDEN,
    )
    scene.bind(
        rover, "rover", driving=("asset", f"{INPUT}/Driving.oimap"), get_in=does("GetIn"),
        get_out=does("GetOut"), move=does("Move"), turn=does("Turn"), brake=does("Brake"),
        lights=does("Lights"), stop_light=node(stop), headlight=node(headlight),
    )  # fmt: skip

    # What the keys add up to: the sum, and the strongest one alone.
    plate = scene.group("Compass", root, (5.0, -3.4, 0.0))
    scene.shape("Plate", plate, "Cylinder", "Stone", (0, 0, 0.05), (1.9, 1.9, 0.1))
    strongest = scene.shape(
        "Strongest", plate, "Sphere", "Ongoing", (0, 0, 0.16), (0.42, 0.42, 0.16)
    )
    summed = scene.shape("Sum", plate, "Sphere", "Triggered", (0, 0, 0.27), (0.22,) * 3)
    scene.bind(
        plate, "compass", summed=does("Move"), strongest=does("MoveStrongest"),
        summed_dot=node(summed), strongest_dot=node(strongest),
    )  # fmt: skip
    scene.shape("Drive sign", root, "Quad", "SignDrive", (0, -4.85, 0.19), SIGN_SIZE,
        rotation=[round(math.sin(-0.35), 6), 0.0, 0.0, round(math.cos(-0.35), 6)], flags=FLAT)  # fmt: skip
    return rover, headlight


def build() -> tuple[Scene, Json]:
    scene = Scene()
    root = scene.group("Root", None, (0, 0, 0))
    camera = scene.group(
        "Camera", root, (0, -12.5, 7.6), rotation=look_rotation((0.0, 1.0, -0.57))
    )
    sun = scene.group(
        "Key light", root, (0, 0, 12), rotation=look_rotation((0.45, 0.6, -0.95))
    )
    fill = scene.group(
        "Fill light", root, (0, 0, 12), rotation=look_rotation((-0.8, 0.5, -0.6))
    )
    scene.shape("Floor", root, "Cube", "Floor", (0, 0.4, -0.1), (60.0, 40.0, 0.2))
    scene.shape(
        "Step",
        root,
        "Cube",
        "Step",
        (0, 3.4, STEP_HEIGHT / 2),
        (15.0, 2.5, STEP_HEIGHT),
    )
    add_machines(scene, root)
    _, headlight = add_rover(scene, root)
    shine = next(i for i, made in enumerate(scene.nodes) if made["name"] == "Shine")
    return scene, {
        "camera": camera, "sun": sun, "fill": fill, "headlight": headlight, "shine": shine,
    }  # fmt: skip


def scene_document(scene: Scene, on: Json) -> Json:
    return {
        "schema_version": schema_version("oxygen.scene-descriptor.schema.json"),
        "name": SCENE_NAME,
        "starting_camera": {"node": on["camera"]},
        "starting_input_contexts": [
            {"context_ref": f"{INPUT}/Modifiers.oimap", "priority": 1000},
            {"context_ref": f"{INPUT}/Machines.oimap", "priority": 100},
        ],
        "nodes": scene.nodes,
        "renderables": scene.renderables,
        "cameras": {
            "perspective": [
                {
                    "node": on["camera"],
                    "fov_y": 0.62,
                    "aspect_ratio": 1.777778,
                    "aspect_mode": "auto",
                    "near_plane": 0.1,
                    "far_plane": 300.0,
                }
            ]
        },
        "lights": {
            "directional": [
                {
                    "node": on["sun"],
                    "common": light([1.0, 0.94, 0.86], casts_shadows=True),
                    "angular_size_radians": 0.03,
                    "intensity_lux": 11.0,
                    "max_shadow_distance": 60.0,
                },
                {
                    "node": on["fill"],
                    "common": light([0.55, 0.70, 1.0], casts_shadows=False),
                    "intensity_lux": 3.0,
                },
            ],
            "point": [
                {
                    "node": on["shine"],
                    "common": light([1.0, 0.74, 0.42], casts_shadows=False),
                    "range": 5.0,
                    "luminous_flux_lm": 180.0,
                }
            ],
            "spot": [
                {
                    "node": on["headlight"],
                    "common": light([1.0, 0.92, 0.75], casts_shadows=True),
                    "range": 9.0,
                    "inner_cone_angle_radians": 0.3,
                    "outer_cone_angle_radians": 0.55,
                    "luminous_flux_lm": 900.0,
                }
            ],
        },
        "environment": {
            "sky_sphere": {
                "enabled": True,
                "source": 1,
                "solid_color_rgb": [0.10, 0.14, 0.20],
                "intensity": 1.0,
                "rotation_radians": 0.0,
                "tint_rgb": [1.0, 1.0, 1.0],
            },
            "sky_light": {
                "enabled": True,
                "source": 0,
                "intensity": 1.0,
                "tint_rgb": [0.75, 0.85, 1.0],
                "diffuse_intensity": 1.0,
                "specular_intensity": 0.6,
                "lower_hemisphere_color": [0.03, 0.035, 0.045],
                "volumetric_scattering_intensity": 1.0,
                "affect_reflections": True,
            },
            "post_process_volume": {
                "enabled": True,
                "exposure_enabled": True,
                "exposure_mode": 0,
                "manual_exposure_ev": 1.6,
                "bloom_intensity": 0.5,
                "bloom_threshold": 1.0,
            },
        },
        "references": {
            "materials": [f"{name}.omat" for name in material_documents()],
        },
    }


# -- What is cooked ----------------------------------------------------------------------------

SCRIPTS = (
    "lamp", "ball", "spring", "fan", "door", "rocket", "drum", "bulb", "halves",
    "bow", "tower", "rover", "compass",
)  # fmt: skip


def manifest_document(scene: Scene) -> Json:
    def job(name: str, extension: str, kind: str, source: str, **more: Any) -> Json:
        path = f"{FOLDER}/{name}.{extension}"
        return {
            "id": path,
            "type": kind,
            "source": f"{FOLDER}/{source}",
            "virtual_path": path,
            "name": name,
            **more,
        }

    signs = [f"Sign{name}" for name in SIGNS]
    jobs = [
        job(sign, "otex", "texture-descriptor", f"{sign}.otex.json") for sign in signs
    ]
    materials = [
        job(
            name,
            "omat",
            "material-descriptor",
            f"{name}.omat.json",
            **({"depends_on": [f"{FOLDER}/{name}.otex"]} if name in signs else {}),
        )
        for name in material_documents()
    ]
    scripts = [
        job(
            name,
            "oscript",
            "script",
            f"{name}.lua",
            compile=False,
            script_storage="external",
        )
        | {"name": f"input_machines_{name}"}
        for name in SCRIPTS
    ]
    actions = f"{FOLDER}/{INPUT}"
    document = f"{FOLDER}/{SCENE_NAME}.oscene"
    jobs += [
        *materials,
        *scripts,
        {
            "id": actions,
            "type": "input",
            "source": f"{actions}.json",
            "virtual_path": actions,
        },
        {
            "id": document,
            "type": "scene-descriptor",
            "source": f"{FOLDER}/{SCENE_NAME}.scene.json",
            "virtual_path": document,
            "name": SCENE_NAME,
            "depends_on": [*(made["id"] for made in materials), actions],
        },
        {
            "id": f"{document}#script-sidecar",
            "type": "script-sidecar",
            "name": "input_machines_sidecar",
            "target_scene_virtual_path": document,
            "bindings": scene.bindings,
            "depends_on": [document, *(made["id"] for made in scripts), actions],
        },
    ]
    return {
        "$schema": "oxygen.import-manifest.schema.json",
        "schema_version": schema_version("oxygen.import-manifest.schema.json"),
        "project_root": "..",
        "mounts": [{"name": "Showcase", "kind": "Source", "path": "Content"}],
        "max_in_flight_jobs": 1,
        "jobs": jobs,
    }


def main() -> None:
    argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    ).parse_args()
    scene, on = build()
    files: dict[Path, Json] = {
        HERE / f"{SCENE_NAME}.scene.json": scene_document(scene, on),
        HERE / f"{INPUT}.json": input_document(),
        PROJECT / "Manifests" / f"{SCENE_NAME}.import-manifest.json": manifest_document(
            scene
        ),
    }
    for name, document in material_documents().items():
        files[HERE / f"{name}.omat.json"] = document
    IMAGES.mkdir(parents=True, exist_ok=True)
    for name, (key, title) in SIGNS.items():
        sign_image(key, title).save(IMAGES / f"Sign{name}.png")
        files[HERE / f"Sign{name}.otex.json"] = {
            "$schema": "oxygen.texture-descriptor.schema.json",
            "source": f"../../SourceMedia/Images/{SCENE_NAME}/Sign{name}.png",
            "intent": "albedo",
            "decode": {"color_space": "srgb"},
            "output": {"format": "rgba8_srgb"},
        }
    HERE.mkdir(parents=True, exist_ok=True)
    for path, content in files.items():
        write_json(path, content)
    format_like_the_repository(list(files))
    print(f"{len(scene.nodes)} nodes, {len(scene.bindings)} scripts")


if __name__ == "__main__":
    main()
