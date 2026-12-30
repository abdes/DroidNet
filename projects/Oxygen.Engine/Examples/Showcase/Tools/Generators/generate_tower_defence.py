#!/usr/bin/env python3
"""Generate the TowerDefence scene and its descriptors.

An island at night in metres (X east, Y north, Z up): a path from a cave to a
lighthouse, a wood at the shore, and one of each piece of the game. Its scripts
make everything else. `tower_defence_layout.py` says where things are, for this
script and for `TowerDefence.py`, which makes the models. Generation is
deterministic; rerun after editing, with the repository's Python environment:

    python Tools/Generators/generate_tower_defence.py

It rewrites the scene descriptor, the materials, the input map and the example's
import manifest. The scripts in Content/Scenes/TowerDefence are written by hand.
"""

from __future__ import annotations

import argparse
import math
import struct
import uuid
import zlib
from pathlib import Path
from typing import Any

import tower_defence_layout as layout
from generate_city import (
    PROJECT,
    SURFACE_ID,
    format_like_the_repository,
    look_rotation,
    schema_version,
    write_json,
)

SCENE_NAME = "TowerDefence"
HERE = PROJECT / "Content" / "Scenes" / SCENE_NAME
FOLDER = f"/Showcase/Scenes/{SCENE_NAME}"
MODELS = f"/Showcase/Models/{SCENE_NAME}"
# From a file of the scene to the models; a file of a mount is named like this.
TO_MODELS = f"../../Models/{SCENE_NAME}"
INPUT = "tower_defence.input"

Json = dict[str, Any]

GHOST = {"domain": "alpha_blended", "alpha_mode": "blended"}
MATERIALS: dict[str, Json] = {
    "Sea": {"base_color": [0.03, 0.09, 0.15, 1.0], "roughness": 0.22},
    # Not all metal: at night there is little that it could mirror.
    "Gold": {
        "base_color": [1.0, 0.62, 0.14, 1.0],
        "metalness": 0.25,
        "roughness": 0.35,
        "emissive_color": [1.0, 0.5, 0.08],
        "emissive_intensity": 0.12,
    },
    "GhostGood": {
        **GHOST,
        "base_color": [0.15, 1.0, 0.45, 0.35],
        "roughness": 0.4,
        "emissive_color": [0.05, 0.9, 0.3],
        "emissive_intensity": 1.2,
    },
    "GhostBad": {
        **GHOST,
        "base_color": [1.0, 0.12, 0.08, 0.35],
        "roughness": 0.4,
        "emissive_color": [1.0, 0.08, 0.04],
        "emissive_intensity": 1.2,
    },
    "GhostPoor": {
        **GHOST,
        "base_color": [1.0, 0.7, 0.1, 0.35],
        "roughness": 0.4,
        "emissive_color": [1.0, 0.55, 0.05],
        "emissive_intensity": 1.2,
    },
    "Ring": {
        **GHOST,
        "base_color": [1.0, 0.8, 0.5, 0.18],
        "roughness": 1.0,
        "emissive_color": [1.0, 0.7, 0.35],
        "emissive_intensity": 1.6,
    },
    "BeamWhite": {
        **GHOST,
        "base_color": [0.0, 0.0, 0.0, 0.05],
        "roughness": 1.0,
        "emissive_color": [1.0, 0.86, 0.6],
        "emissive_intensity": 2.6,
    },
    "BeamRed": {
        **GHOST,
        "base_color": [0.0, 0.0, 0.0, 0.065],
        "roughness": 1.0,
        "emissive_color": [1.0, 0.07, 0.03],
        "emissive_intensity": 3.6,
    },
    "Flame": {
        "base_color": [1.0, 0.7, 0.3, 1.0],
        "roughness": 0.5,
        "emissive_color": [1.0, 0.5, 0.14],
        "emissive_intensity": 10.0,
    },
    "Alarm": {
        "base_color": [1.0, 0.1, 0.05, 1.0],
        "roughness": 0.5,
        "emissive_color": [1.0, 0.06, 0.03],
        "emissive_intensity": 14.0,
    },
    "Spark": {
        "base_color": [0.5, 0.85, 1.0, 1.0],
        "roughness": 0.4,
        "emissive_color": [0.3, 0.75, 1.0],
        "emissive_intensity": 16.0,
    },
    "Snow": {
        "base_color": [0.9, 0.97, 1.0, 1.0],
        "roughness": 0.6,
        "emissive_color": [0.7, 0.9, 1.0],
        "emissive_intensity": 9.0,
    },
    "Ice": {
        "base_color": [0.55, 0.82, 1.0, 1.0],
        "roughness": 0.12,
        "emissive_color": [0.2, 0.55, 1.0],
        "emissive_intensity": 0.25,
    },
    "BarGood": {
        "base_color": [0.2, 0.9, 0.3, 1.0],
        "roughness": 0.9,
        "emissive_color": [0.12, 0.9, 0.22],
        "emissive_intensity": 3.0,
    },
    "BarBad": {
        "base_color": [1.0, 0.25, 0.1, 1.0],
        "roughness": 0.9,
        "emissive_color": [1.0, 0.16, 0.05],
        "emissive_intensity": 3.0,
    },
}


FADE = "Fade"
FADING = ("BeamWhite", "BeamRed")
FADE_IMAGE = PROJECT / "Content/SourceMedia/Images" / SCENE_NAME / f"{FADE}.png"


def fade_image() -> bytes:
    """White, and less and less of it from the lamp to the ground."""

    def chunk(kind: bytes, data: bytes) -> bytes:
        checksum = zlib.crc32(kind + data)
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", checksum)

    width, height = 8, 512
    rows = bytearray()
    for row in range(height):
        far = row / (height - 1)
        # It spreads over a larger and larger circle, and ends without an edge.
        light = (1.0 - far) ** 1.6 / (1.0 + 3.0 * far)
        level = round(255 * light * min(1.0, far * 40.0 + 0.4))
        rows += b"\0" + bytes((255, 255, 255, level)) * width
    header = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    image = chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(bytes(rows), 9))
    return b"\x89PNG\r\n\x1a\n" + image + chunk(b"IEND", b"")


def fade_document() -> Json:
    return {
        "$schema": "oxygen.texture-descriptor.schema.json",
        "source": f"../../SourceMedia/Images/{SCENE_NAME}/{FADE}.png",
        "intent": "albedo",
        "decode": {"color_space": "srgb"},
        "output": {"format": "rgba8_srgb"},
    }


def material_document(name: str) -> Json:
    values = dict(MATERIALS[name])
    document: Json = {
        "name": name,
        "domain": values.pop("domain", "opaque"),
        "alpha_mode": values.pop("alpha_mode", "opaque"),
        "parameters": {"metalness": 0.0, "ambient_occlusion": 1.0, **values},
    }
    if name in FADING:
        document["textures"] = {"base_color": {"virtual_path": f"{FADE}.otex"}}
    return document


# -- Input ---------------------------------------------------------------------------


def hold(action: str, slot: str, scale: tuple[float, float] | None = None) -> Json:
    """The action goes on as long as the key is down."""
    mapping: Json = {
        "action": action,
        "slot": slot,
        "triggers": [{"type": "down", "behavior": "explicit"}],
    }
    if scale is not None:
        mapping["scale"] = list(scale)
    return mapping


def press(action: str, slot: str) -> Json:
    """The action happens once for each press."""
    return {"action": action, "slot": slot, "trigger": "pressed"}


def mouse(action: str, slot: str, button: str | None = None) -> Json:
    """The movement of the mouse, or only while a button is held."""
    triggers: list[Json] = [
        {"type": "down", "behavior": "explicit", "actuation_threshold": 0.0}
    ]
    if button is not None:
        triggers.append(
            {
                "type": "action_chain",
                "behavior": "implicit",
                "linked_action": button,
                "require_prerequisite_held": True,
            }
        )
    return {"action": action, "slot": slot, "triggers": triggers}


def action(name: str, kind: str = "bool", *, adds_up: bool = False) -> Json:
    made: Json = {"name": name, "type": kind, "consumes_input": True}
    if adds_up:
        made["accumulation"] = "cumulative"
    return made


def input_document() -> Json:
    """One context to look around, and one to play. Both are always on. The script
    switches on a third one while there is a tower in the hand."""
    ahead, back, left, right = (0.0, 1.0), (0.0, -1.0), (-1.0, 0.0), (1.0, 0.0)
    return {
        "actions": [
            action("Move", "axis2d", adds_up=True),
            action("Turn", "axis1d", adds_up=True),
            action("HoldLook"),
            action("Look", "axis2d"),
            action("HoldDrag"),
            action("Drag", "axis2d"),
            action("Zoom", "axis1d"),
            action("Hurry"),
            action("GoHome"),
            action("ToggleBuild"),
            action("TakeSpark"),
            action("TakeCannon"),
            action("TakeFrost"),
            action("Place"),
            action("Cancel"),
            action("Use"),
            action("Sell"),
            action("NextWave"),
            action("Watch"),
        ],
        "contexts": [
            {
                "name": "Looking",
                "priority": 100,
                "mappings": [
                    hold("Move", "W", ahead),
                    hold("Move", "S", back),
                    hold("Move", "A", left),
                    hold("Move", "D", right),
                    hold("Move", "Up", ahead),
                    hold("Move", "Down", back),
                    hold("Move", "Left", left),
                    hold("Move", "Right", right),
                    hold("Turn", "Q", (1.0, 1.0)),
                    hold("Turn", "E", (-1.0, -1.0)),
                    hold("HoldLook", "RightMouseButton"),
                    mouse("Look", "MouseXY", "HoldLook"),
                    hold("HoldDrag", "MiddleMouseButton"),
                    mouse("Drag", "MouseXY", "HoldDrag"),
                    mouse("Zoom", "MouseWheelY"),
                    hold("Hurry", "LeftShift"),
                    press("GoHome", "Home"),
                ],
            },
            {
                "name": "Playing",
                "priority": 110,
                "mappings": [
                    press("ToggleBuild", "B"),
                    press("TakeSpark", "1"),
                    press("TakeCannon", "2"),
                    press("TakeFrost", "3"),
                    press("Use", "LeftMouseButton"),
                    # Not by accident: whoever lets go too early keeps the tower.
                    {
                        "action": "Sell",
                        "slot": "X",
                        "triggers": [
                            {"type": "hold", "behavior": "explicit", "hold_time": 0.5}
                        ],
                    },
                    press("NextWave", "N"),
                    press("Watch", "P"),
                ],
            },
            {
                "name": "Building",
                "priority": 120,
                "mappings": [
                    press("Place", "LeftMouseButton"),
                    press("Cancel", "Escape"),
                ],
            },
        ],
    }


# -- The scene ------------------------------------------------------------------------


class Scene:
    def __init__(self) -> None:
        self.nodes: list[Json] = []
        self.renderables: list[Json] = []
        self.bindings: list[Json] = []

    def add(
        self,
        name: str,
        parent: int | None = None,
        at: tuple[float, float, float] = (0.0, 0.0, 0.0),
        *,
        turn: float = 0.0,
        rotation: list[float] | None = None,
        scale: tuple[float, float, float] = (1.0, 1.0, 1.0),
        model: str | None = None,
        flags: Json | None = None,
    ) -> int:
        """Adds a node, or an instance of a model, and returns its index."""
        node: Json = {
            "id": str(
                uuid.uuid5(
                    uuid.NAMESPACE_URL, f"oxygen-example/{SCENE_NAME}/{len(self.nodes)}"
                )
            ),
            "name": name,
            "transform": {
                "translation": [round(value, 3) for value in at],
                "rotation": rotation
                or [
                    0.0,
                    0.0,
                    round(math.sin(turn / 2), 6),
                    round(math.cos(turn / 2), 6),
                ],
                "scale": [round(value, 3) for value in scale],
            },
        }
        if parent is not None:
            node["parent"] = parent
        if flags is not None:
            node["flags"] = flags
        if model is not None:
            node["instance"] = {"scene_ref": f"{TO_MODELS}/{model}.glb/{model}.oscene"}
        self.nodes.append(node)
        return len(self.nodes) - 1

    def bind(self, node: int, script: str, **params: tuple[str, Any]) -> None:
        """Gives a node a script with its parameters."""
        self.bindings.append(
            {
                "node_index": node,
                "slot_id": str(
                    uuid.uuid5(uuid.NAMESPACE_URL, f"{SCENE_NAME}/{script}")
                ),
                "script_virtual_path": f"{script}.oscript",
                # The game makes what the others read.
                "execution_order": -10 if script == "game" else 0,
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


def own(name: str) -> tuple[str, str]:
    return "asset", f"{name}.omat"


def of_model(model: str, name: str) -> tuple[str, str]:
    return "asset", f"{TO_MODELS}/{model}.glb/{name}.omat"


def key(name: str) -> tuple[str, str]:
    return "asset", f"{INPUT}/{name}.oiact"


def build() -> tuple[Scene, Json]:
    """The scene, and what is on its nodes by index."""
    scene = Scene()
    root = scene.add("Root")
    view = scene.add("View", root)
    camera = scene.add("Camera", view, (0.0, 44.0, 0.0))
    moon = scene.add(
        "Moon", root, (0.0, 0.0, 30.0), rotation=look_rotation((0.45, 0.6, -0.75))
    )
    sea = scene.add(
        "Sea",
        root,
        (0.0, 0.0, layout.SEA_LEVEL),
        scale=(900.0, 900.0, 1.0),
        flags={"visible": "shown", "casts_shadows": "off", "receives_shadows": "on"},
    )
    scene.renderables.append(
        {
            "node": sea,
            "geometry_ref": "/Engine/Generated/BasicShapes/Plane.ogeo",
            "overrides": {
                "parts": [
                    {
                        "kind": "surface",
                        "id": SURFACE_ID,
                        "layout_revision": "70d2458daeb2184329ef81aef4e913cb828e2494a8cd5eda069969aff3f64aa6",
                        "values": {"/material": "Sea.omat"},
                    }
                ]
            },
        }
    )
    scene.add("Island", root, model="Island")
    path = scene.add("Path", root)
    for index, (x, y) in enumerate(layout.PATH):
        scene.add(f"Point{index:02}", path, (x, y, 0.0))
    trees = scene.add("Trees", root)
    for index, (x, y, size, turn) in enumerate(layout.trees()):
        scene.add(
            f"Tree{index:02}",
            trees,
            (x, y, 0.0),
            turn=turn,
            scale=(size,) * 3,
            model="Tree",
        )

    # Turned, so that its door looks at the end of the path.
    house = scene.add(
        "House", root, (*layout.LIGHTHOUSE, 0.0), turn=-1.45, model="Lighthouse"
    )
    beam = scene.add("Beam", root, (*layout.LIGHTHOUSE, 8.62))
    rays = [
        # Outside of the lamp room, whose posts would stand in the light.
        scene.add(
            "Ray", beam, (0.0, -1.5, 0.0), rotation=look_rotation((0.0, -1.0, -0.42))
        ),
        scene.add(
            "Ray", beam, (0.0, 1.5, 0.0), rotation=look_rotation((0.0, 1.0, -0.42))
        ),
    ]

    # An open door in the mist: the light that can be seen from the side.
    no_shadow = {"visible": "shown", "casts_shadows": "off", "receives_shadows": "off"}
    shafts = scene.add("Shafts", beam, flags=no_shadow)
    for ahead in (-1.0, 1.0):
        scene.add(
            "Shaft",
            shafts,
            rotation=look_rotation((0.0, ahead, -0.42)),
            model="Shaft",
            flags=no_shadow,
        )

    # Mist lies at the shore, over the cave and between the trees.
    mist = [
        scene.add("Mist", root, (x, y, z), scale=(size, size, size))
        for x, y, z, size in (
            (*layout.CAVE, 0.4, 6.0),
            (20.0, 13.0, -0.4, 9.0),
            (-20.0, -12.0, -0.4, 9.0),
            (23.0, -10.0, -0.6, 8.0),
            (2.0, 21.0, -0.6, 9.0),
            (-4.0, -20.5, -0.6, 8.0),
        )
    ]

    # The others are copied from these. They stand far below and are not seen.
    pieces = scene.add(
        "Pieces",
        root,
        (0.0, 0.0, -60.0),
        flags={"visible": "hidden", "casts_shadows": "off", "receives_shadows": "off"},
    )
    bot = scene.add("Bot", pieces, model="Bot")
    tower = scene.add("Tower", pieces, (3.0, 0.0, 0.0), model="Tower")
    cannon = scene.add("Cannon", pieces, (6.0, 0.0, 0.0), model="Cannon")
    field = scene.add("Field", root)
    effects = scene.add("Effects", root)
    game = scene.add("Game", root)

    scene.bind(
        view,
        "camera",
        camera=("node", camera),
        move=key("Move"),
        turn=key("Turn"),
        look=key("Look"),
        drag=key("Drag"),
        zoom=key("Zoom"),
        hurry=key("Hurry"),
        home=key("GoHome"),
    )
    scene.bind(
        bot,
        "bot",
        path=("node", path),
        shell=of_model("Bot", "Shell"),
        joint=of_model("Bot", "Joint"),
        eye=of_model("Bot", "Eye"),
        bar_good=own("BarGood"),
        bar_bad=own("BarBad"),
    )
    for each in (tower, cannon):
        scene.bind(
            each,
            "tower",
            spark=own("Spark"),
            ball=own("Flame"),
            snow=own("Snow"),
            frozen=("asset", "frozen.oscript"),
        )
    scene.bind(
        effects,
        "effects",
        gold=own("Gold"),
        spark=own("Spark"),
        fire=own("Flame"),
        dust=of_model("Tower", "Stone"),
        ring=own("Ring"),
    )
    scene.bind(
        house,
        "lighthouse",
        beam=("node", beam),
        shafts=("node", shafts),
        light=own("BeamWhite"),
        alarm=own("Alarm"),
        alarm_light=own("BeamRed"),
    )
    scene.bind(
        game,
        "game",
        camera=("node", camera),
        bot=("node", bot),
        tower=("node", tower),
        field=("node", field),
        path=("node", path),
        trees=("node", trees),
        ghost_good=own("GhostGood"),
        ghost_bad=own("GhostBad"),
        ghost_poor=own("GhostPoor"),
        cannon=("node", cannon),
        house=("node", house),
        stone=of_model("Tower", "Stone"),
        roof=of_model("Tower", "Slate"),
        cannon_stone=of_model("Cannon", "Stone"),
        barrel=of_model("Cannon", "Barrel"),
        stripes=of_model("Lighthouse", "Red"),
        gold=own("Gold"),
        flame=own("Flame"),
        ice=own("Ice"),
        snow=own("Snow"),
        entrance=("asset", "entrance.oscript"),
        barrel_script=("asset", "barrel.oscript"),
        powder=of_model("Lighthouse", "Red"),
        toggle_build=key("ToggleBuild"),
        take_spark=key("TakeSpark"),
        take_cannon=key("TakeCannon"),
        take_frost=key("TakeFrost"),
        building=("asset", f"{INPUT}/Building.oimap"),
        place=key("Place"),
        cancel=key("Cancel"),
        use=key("Use"),
        more=key("Hurry"),
        sell=key("Sell"),
        next_wave=key("NextWave"),
        watch=key("Watch"),
    )
    return scene, {"camera": camera, "moon": moon, "rays": rays, "mist": mist}


def light(color: list[float], *, casts_shadows: bool) -> Json:
    return {"affects_world": True, "color_rgb": color, "casts_shadows": casts_shadows}


def scene_document(scene: Scene, on: Json) -> Json:
    return {
        "schema_version": schema_version("oxygen.scene-descriptor.schema.json"),
        "name": SCENE_NAME,
        "starting_camera": {"node": on["camera"]},
        "starting_input_contexts": [
            {"context_ref": f"{INPUT}/Looking.oimap", "priority": 100},
            {"context_ref": f"{INPUT}/Playing.oimap", "priority": 110},
        ],
        "nodes": scene.nodes,
        "renderables": scene.renderables,
        "cameras": {
            "perspective": [
                {
                    "node": on["camera"],
                    "fov_y": 0.7,
                    "aspect_ratio": 1.777778,
                    "aspect_mode": "auto",
                    "near_plane": 0.2,
                    "far_plane": 900.0,
                }
            ]
        },
        "lights": {
            "directional": [
                {
                    "node": on["moon"],
                    "common": light([0.55, 0.68, 1.0], casts_shadows=True),
                    "angular_size_radians": 0.009,
                    "intensity_lux": 3.2,
                    "max_shadow_distance": 130.0,
                }
            ],
            "spot": [
                {
                    "node": ray,
                    "common": light([1.0, 0.86, 0.62], casts_shadows=True),
                    "range": 60.0,
                    "inner_cone_angle_radians": 0.14,
                    "outer_cone_angle_radians": 0.24,
                    "luminous_flux_lm": 5000.0,
                }
                for ray in on["rays"]
            ],
        },
        "environment": {
            "sky_sphere": {
                "enabled": True,
                "source": 1,
                "solid_color_rgb": [0.020, 0.034, 0.075],
                "intensity": 1.0,
                "rotation_radians": 0.0,
                "tint_rgb": [1.0, 1.0, 1.0],
            },
            "sky_light": {
                "enabled": True,
                "source": 0,
                "intensity": 1.0,
                "tint_rgb": [0.55, 0.68, 1.0],
                "diffuse_intensity": 1.0,
                "specular_intensity": 0.6,
                "lower_hemisphere_color": [0.01, 0.015, 0.03],
                "volumetric_scattering_intensity": 1.0,
                "affect_reflections": True,
            },
            "fog": {
                "enabled": True,
                "model": 1,
                "extinction_sigma_t_per_m": 0.006,
                "height_falloff_per_m": 0.05,
                "height_offset_m": 0.0,
                "start_distance_m": 0.0,
                "max_opacity": 1.0,
                "single_scattering_albedo_rgb": [0.85, 0.9, 1.0],
                "anisotropy_g": 0.45,
                "enable_height_fog": True,
                # Lamps do not reach it, and local fog would vanish.
                "enable_volumetric_fog": False,
                "second_fog_density": 0.0,
                "second_fog_height_falloff": 0.05,
                "second_fog_height_offset": 0.0,
                "fog_inscattering_luminance": [0.012, 0.020, 0.045],
                "sky_atmosphere_ambient_contribution_color_scale": [1.0, 1.0, 1.0],
                "inscattering_color_cubemap_angle": 0.0,
                "inscattering_texture_tint": [1.0, 1.0, 1.0],
                "fully_directional_inscattering_color_distance": 1000.0,
                "non_directional_inscattering_color_distance": 100.0,
                "directional_inscattering_luminance": [0.0, 0.0, 0.0],
                "directional_inscattering_exponent": 4.0,
                "directional_inscattering_start_distance": 0.0,
                "end_distance_m": 0.0,
                "fog_cutoff_distance_m": 0.0,
                "volumetric_fog_scattering_distribution": 0.45,
                "volumetric_fog_albedo": [0.85, 0.9, 1.0],
                "volumetric_fog_emissive": [0.0, 0.0, 0.0],
                "volumetric_fog_extinction_scale": 1.0,
                "volumetric_fog_distance": 160.0,
                "volumetric_fog_start_distance": 0.0,
                "volumetric_fog_near_fade_in_distance": 2.0,
                "volumetric_fog_static_lighting_scattering_intensity": 1.0,
                "override_light_colors_with_fog_inscattering_colors": False,
                "holdout": False,
                "render_in_main_pass": True,
                "visible_in_reflection_captures": True,
                "visible_in_real_time_sky_captures": True,
            },
            "post_process_volume": {
                "enabled": True,
                "exposure_enabled": True,
                "exposure_mode": 0,
                "manual_exposure_ev": 1.0,
                "bloom_intensity": 0.6,
                "bloom_threshold": 1.0,
            },
        },
        "local_fog_volumes": [
            {
                "node": node,
                "enabled": True,
                "radial_fog_extinction": 0.10,
                "height_fog_extinction": 0.12,
                "height_fog_falloff": 900.0,
                "height_fog_offset": 0.0,
                "fog_phase_g": 0.2,
                "fog_albedo": [0.8, 0.88, 1.0],
                "fog_emissive": [0.010, 0.016, 0.030],
                "sort_priority": 0,
            }
            for node in on["mist"]
        ],
        "references": {"materials": [f"{name}.omat" for name in MATERIALS]},
    }


# -- What is cooked ---------------------------------------------------------------------

MODEL_NAMES = ("Island", "Tree", "Bot", "Tower", "Cannon", "Lighthouse", "Shaft")
SCRIPTS = (
    "camera",
    "bot",
    "tower",
    "lighthouse",
    "game",
    "effects",
    # The others put these on something while they play.
    "frozen",
    "entrance",
    "barrel",
)


def manifest_document(scene: Scene) -> Json:
    models = [f"{MODELS}/{name}.glb" for name in MODEL_NAMES]
    materials = [f"{FOLDER}/{name}.omat" for name in MATERIALS]
    scripts = [f"{FOLDER}/{name}.oscript" for name in SCRIPTS]
    document = f"{FOLDER}/{SCENE_NAME}.oscene"
    jobs: list[Json] = [
        {"id": model, "type": "model", "virtual_path": model} for model in models
    ]
    fade = f"{FOLDER}/{FADE}.otex"
    jobs.append(
        {
            "id": fade,
            "type": "texture-descriptor",
            "source": f"{fade}.json",
            "virtual_path": fade,
            "name": FADE,
        }
    )
    jobs += [
        {
            "id": path,
            "type": "material-descriptor",
            "source": f"{path}.json",
            "virtual_path": path,
            "name": name,
            **({"depends_on": [fade]} if name in FADING else {}),
        }
        for name, path in zip(MATERIALS, materials, strict=True)
    ]
    jobs += [
        {
            "id": path,
            "type": "script",
            "source": f"{FOLDER}/{name}.lua",
            "virtual_path": path,
            "name": f"tower_defence_{name}",
            "compile": False,
            "script_storage": "external",
        }
        for name, path in zip(SCRIPTS, scripts, strict=True)
    ]
    jobs.append(
        {
            "id": f"{FOLDER}/{INPUT}",
            "type": "input",
            "source": f"{FOLDER}/{INPUT}.json",
            "virtual_path": f"{FOLDER}/{INPUT}",
        }
    )
    jobs.append(
        {
            "id": document,
            "type": "scene-descriptor",
            "source": f"{document.removesuffix('.oscene')}.scene.json",
            "virtual_path": document,
            "name": SCENE_NAME,
            "depends_on": [*models, *materials, f"{FOLDER}/{INPUT}"],
        }
    )
    jobs.append(
        {
            "id": f"{document}#script-sidecar",
            "type": "script-sidecar",
            "name": "tower_defence_sidecar",
            "target_scene_virtual_path": document,
            "bindings": scene.bindings,
            "depends_on": [document, *scripts, f"{FOLDER}/{INPUT}"],
        }
    )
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
    for name in MATERIALS:
        files[HERE / f"{name}.omat.json"] = material_document(name)
    files[HERE / f"{FADE}.otex.json"] = fade_document()
    HERE.mkdir(parents=True, exist_ok=True)
    FADE_IMAGE.parent.mkdir(parents=True, exist_ok=True)
    FADE_IMAGE.write_bytes(fade_image())
    for path, content in files.items():
        write_json(path, content)
    format_like_the_repository(list(files))
    print(f"{len(scene.nodes)} nodes, {len(scene.bindings)} scripts")


if __name__ == "__main__":
    main()
