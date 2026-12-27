#!/usr/bin/env python3
"""Generate the LampQuay scene and its descriptors.

A quay at night in metres (X east, Y north, Z up): 144 lamps that cast shadows,
still crates between them, and one crate that circles each lamp, so that every
shadow map has something that moves in every frame. Generation is
deterministic; rerun after editing, with the repository's Python environment:

    python Tools/Generators/generate_lamp_quay.py

It rewrites the scene descriptor, the geometry and material descriptors in
Content/Scenes/LampQuay and the example's import manifest.
"""

from __future__ import annotations

import argparse
import math
import random
import uuid
from pathlib import Path

from generate_city import (
    PROJECT,
    SURFACE_ID,
    format_like_the_repository,
    look_rotation,
    schema_version,
    write_json,
)

SCENE_NAME = "LampQuay"
HERE = PROJECT / "Content" / "Scenes" / SCENE_NAME
FOLDER = f"/Showcase/Scenes/{SCENE_NAME}"

LAMPS_PER_SIDE = 12
LAMP_SPACING = 14.0
LAMP_HEIGHT = 6.0
STILL_CRATES_PER_LAMP = 7
QUAY_THICKNESS = 0.5

# Each part is a cube with a material of its own.
PARTS = {
    "Quay": {"base_color": [0.20, 0.19, 0.18], "roughness": 0.85},
    "Crate": {"base_color": [0.42, 0.29, 0.16], "roughness": 0.8},
    "Hanging": {"base_color": [0.55, 0.12, 0.08], "roughness": 0.6},
}


class Scene:
    def __init__(self) -> None:
        self.nodes: list[dict] = []
        self.renderables: list[dict] = []
        self.lamps: list[dict] = []
        self.arms: list[int] = []

    def add(self, name, parent=None, at=(0.0, 0.0, 0.0), rotation=None, scale=None):
        """Adds a node and returns its index."""
        node_id = uuid.uuid5(
            uuid.NAMESPACE_URL, f"oxygen-example/{SCENE_NAME}/{len(self.nodes)}"
        )
        node = {
            "id": str(node_id),
            "name": name,
            "flags": {
                "visible": "shown",
                "casts_shadows": "on",
                "receives_shadows": "on",
            },
            "transform": {
                "translation": [round(value, 3) for value in at],
                "rotation": rotation or [0.0, 0.0, 0.0, 1.0],
                "scale": scale or [1.0, 1.0, 1.0],
            },
        }
        if parent is not None:
            node["parent"] = parent
        self.nodes.append(node)
        return len(self.nodes) - 1

    def add_box(self, part, name, parent, at, scale, turn=0.0):
        half = turn / 2.0
        node = self.add(
            name, parent, at, [0.0, 0.0, math.sin(half), math.cos(half)], scale
        )
        self.renderables.append({"geometry_ref": f"{part}.ogeo", "node": node})

    def add_lamp(self, name, parent, at):
        self.lamps.append(
            {
                "node": self.add(name, parent, at),
                "common": {
                    "affects_world": True,
                    "color_rgb": [1.0, 0.78, 0.52],
                    "casts_shadows": True,
                    "shadow": {
                        "bias": 0.0,
                        "normal_bias": 0.02,
                        "resolution_hint": 1,
                    },
                },
                "range": 12.0,
                "source_radius": 0.0,
                "luminous_flux_lm": 20000.0,
            }
        )


def build() -> tuple[Scene, int]:
    """The scene, and the node of its camera."""
    rng = random.Random(7)
    scene = Scene()
    root = scene.add("Root")
    eye = (-34.0, -118.0, 46.0)
    camera = scene.add("MainCamera", root, eye, look_rotation([-c for c in eye]))
    side = LAMPS_PER_SIDE * LAMP_SPACING + 20.0
    scene.add_box(
        "Quay",
        "Quay",
        root,
        (0.0, 0.0, -QUAY_THICKNESS / 2.0),
        [side, side, QUAY_THICKNESS],
    )
    middle = (LAMPS_PER_SIDE - 1) / 2.0
    for index in range(LAMPS_PER_SIDE**2):
        x = (index % LAMPS_PER_SIDE - middle) * LAMP_SPACING
        y = (index // LAMPS_PER_SIDE - middle) * LAMP_SPACING
        scene.add_lamp(f"Lamp{index}", root, (x, y, LAMP_HEIGHT))
        arm = scene.add(f"Arm{index}", root, (x, y, LAMP_HEIGHT))
        scene.arms.append(arm)
        scene.add_box("Hanging", f"Hanging{index}", arm, (2.6, 0.0, -2.4), [1.2] * 3)
        for crate in range(STILL_CRATES_PER_LAMP):
            angle = rng.uniform(0.0, math.tau)
            distance = rng.uniform(4.0, 6.5)
            size = rng.uniform(0.9, 1.9)
            scene.add_box(
                "Crate",
                f"Crate{index}_{crate}",
                root,
                (
                    x + distance * math.cos(angle),
                    y + distance * math.sin(angle),
                    size / 2.0,
                ),
                [round(size, 3)] * 3,
                rng.uniform(0.0, math.pi / 2.0),
            )
    return scene, camera


def scene_document() -> tuple[dict, list[int]]:
    scene, camera = build()
    document = {
        "schema_version": schema_version("oxygen.scene-descriptor.schema.json"),
        "name": SCENE_NAME,
        "starting_camera": {"node": camera},
        "nodes": scene.nodes,
        "renderables": scene.renderables,
        "cameras": {
            "perspective": [
                {
                    "node": camera,
                    "fov_y": 0.9,
                    "aspect_ratio": 1.777778,
                    "aspect_mode": "fixed",
                    "near_plane": 0.1,
                    "far_plane": 1000.0,
                }
            ]
        },
        "lights": {"point": scene.lamps},
        "references": {"materials": [f"{part}.omat" for part in PARTS]},
        "environment": {
            "post_process_volume": {
                "enabled": True,
                "exposure_enabled": True,
                "exposure_mode": 2,
                "auto_exposure_speed_up": 10.0,
                "auto_exposure_speed_down": 10.0,
                "exposure_compensation_ev": -1.0,
            }
        },
    }
    return document, scene.arms


def geometry_document(part: str) -> dict:
    return {
        "name": part,
        "lods": [
            {
                "name": f"{part}_lod0",
                "mesh_type": "procedural",
                "procedural": {"generator": "Cube", "mesh_name": part},
                "submeshes": [
                    {
                        "name": f"{part}_surface",
                        "surface_id": SURFACE_ID,
                        "material_ref": f"{part}.omat",
                        "views": [{"view_ref": "__all__"}],
                    }
                ],
            }
        ],
    }


def material_document(part: str) -> dict:
    values = PARTS[part]
    return {
        "name": part,
        "domain": "opaque",
        "alpha_mode": "opaque",
        "parameters": {
            "base_color": [*values["base_color"], 1.0],
            "roughness": values["roughness"],
            "metalness": 0.0,
        },
    }


def manifest_document(arms: list[int]) -> dict:
    def job(kind, file_name, extension, depends_on=(), **more):
        path = f"{FOLDER}/{file_name}"
        result = {
            "id": f"{path}.{extension}",
            "type": kind,
            "virtual_path": f"{path}.{extension}",
            "name": file_name,
            **more,
        }
        if depends_on:
            result["depends_on"] = list(depends_on)
        return result

    script = f"{FOLDER}/circle.oscript"
    scene = f"{FOLDER}/{SCENE_NAME}.oscene"
    jobs = [
        job("material-descriptor", part, "omat", source=f"{FOLDER}/{part}.omat.json")
        for part in PARTS
    ]
    jobs += [
        job(
            "geometry-descriptor",
            part,
            "ogeo",
            [f"{FOLDER}/{part}.omat"],
            source=f"{FOLDER}/{part}.ogeo.json",
        )
        for part in PARTS
    ]
    jobs.append(
        job(
            "script",
            "circle",
            "oscript",
            source=f"{FOLDER}/circle.lua",
            compile=False,
            script_storage="embedded",
        )
    )
    jobs.append(
        job(
            "scene-descriptor",
            SCENE_NAME,
            "oscene",
            [f"{FOLDER}/{part}.ogeo" for part in PARTS],
            source=f"{FOLDER}/{SCENE_NAME}.scene.json",
        )
    )
    slot = uuid.uuid5(uuid.NAMESPACE_URL, f"oxygen-example/{SCENE_NAME}/circle")
    jobs.append(
        {
            "id": f"{scene}#script-sidecar",
            "type": "script-sidecar",
            "name": "lamp_quay_sidecar",
            "target_scene_virtual_path": scene,
            "bindings": [
                {
                    "node_index": arm,
                    "slot_id": str(slot),
                    "script_virtual_path": "circle.oscript",
                    "execution_order": 0,
                }
                for arm in arms
            ],
            "depends_on": [scene, script],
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
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    parser.parse_args()
    document, arms = scene_document()
    files: dict[Path, dict] = {
        HERE / f"{SCENE_NAME}.scene.json": document,
        PROJECT / "Manifests" / f"{SCENE_NAME}.import-manifest.json": (
            manifest_document(arms)
        ),
    }
    for part in PARTS:
        files[HERE / f"{part}.omat.json"] = material_document(part)
        files[HERE / f"{part}.ogeo.json"] = geometry_document(part)
    for path, content in files.items():
        write_json(path, content)
    format_like_the_repository(list(files))
    print(f"{len(document['nodes'])} nodes, {len(document['lights']['point'])} lamps")


if __name__ == "__main__":
    main()
