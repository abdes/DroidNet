"""Blender script: paints the picture of the loading screen of the TowerDefence example.

From the examples project root, after `TowerDefence.py` and `TowerDefenceCity.py`:

    blender --background --factory-startup --python Tools/Generators/TowerDefencePicture.py -- Content/SourceMedia/DCC/TowerDefence Content/SourceMedia/Images/TowerDefence/CityLoading.png

It puts the city together from its models, and looks at it from the sea, with a
fire behind it. The picture is wider than most windows are: what counts is in
the middle.
"""

import random
import sys
from pathlib import Path

import bpy
from mathutils import Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))

import tower_defence_city as city


def link(made):
    bpy.context.scene.collection.objects.link(made)
    return made


class Models:
    """Reads each model once, and puts it down as often as it is wanted."""

    def __init__(self, folder):
        self.folder = folder
        self.groups = {}

    def put(self, name, x, y, z=0.0, turn=0.0, size=1.0):
        if name not in self.groups:
            bpy.ops.import_scene.gltf(filepath=str(self.folder / f"{name}.glb"))
            group = bpy.data.collections.new(name)
            for made in list(bpy.context.selected_objects):
                for owner in made.users_collection:
                    owner.objects.unlink(made)
                group.objects.link(made)
            self.groups[name] = group
        place = bpy.data.objects.new(name, None)
        place.instance_type = "COLLECTION"
        place.instance_collection = self.groups[name]
        place.location = (x, y, z)
        place.rotation_euler = (0.0, 0.0, turn)
        place.scale = (size,) * 3
        link(place)


def lamp(kind, at, energy, color, size=0.5):
    data = bpy.data.lights.new("Lamp", kind)
    data.energy, data.color = energy, color
    if kind == "POINT":
        data.shadow_soft_size = size
    made = bpy.data.objects.new("Lamp", data)
    made.location = at
    return link(made)


def surface(name, color, roughness, glow=0.0, noise=0.0):
    made = bpy.data.materials.new(name)
    made.use_nodes = True
    nodes, links = made.node_tree.nodes, made.node_tree.links
    shader = nodes["Principled BSDF"]
    shader.inputs["Base Color"].default_value = (*color, 1.0)
    shader.inputs["Roughness"].default_value = roughness
    if glow:
        shader.inputs["Emission Color"].default_value = (*color, 1.0)
        shader.inputs["Emission Strength"].default_value = glow
    if noise:
        waves = nodes.new("ShaderNodeTexNoise")
        waves.inputs["Scale"].default_value = 0.8
        bump = nodes.new("ShaderNodeBump")
        bump.inputs["Strength"].default_value = noise
        links.new(waves.outputs["Fac"], bump.inputs["Height"])
        links.new(bump.outputs["Normal"], shader.inputs["Normal"])
    return made


def sky():
    """Dark above, and red where the fire is."""
    world = bpy.data.worlds.new("Sky")
    world.use_nodes = True
    nodes, links = world.node_tree.nodes, world.node_tree.links
    where = nodes.new("ShaderNodeTexCoord")
    split = nodes.new("ShaderNodeSeparateXYZ")
    ramp = nodes.new("ShaderNodeValToRGB")
    steps = ramp.color_ramp.elements
    steps[0].position, steps[0].color = 0.0, (0.55, 0.10, 0.015, 1.0)
    steps[1].position, steps[1].color = 0.34, (0.004, 0.006, 0.020, 1.0)
    middle = steps.new(0.13)
    middle.color = (0.10, 0.014, 0.012, 1.0)
    links.new(where.outputs["Generated"], split.inputs["Vector"])
    links.new(split.outputs["Z"], ramp.inputs["Fac"])
    links.new(ramp.outputs["Color"], nodes["Background"].inputs["Color"])
    nodes["Background"].inputs["Strength"].default_value = 0.8
    bpy.context.scene.world = world


def build(folder):
    models = Models(folder)
    models.put("Streets", 0, 0)
    for house in city.houses():
        models.put(house.model, house.x, house.y, 0, house.turn, house.size)
    models.put("Church", *city.CHURCH)
    models.put("CityGate", *city.GATE)
    models.put("Lighthouse", *city.OLD_LIGHT, 0, -1.45)
    for x, y, turn in city.CRANES:
        models.put("Crane", x, y, 0, turn)
    for x, y, turn in city.BOATS:
        models.put("Boat", x, y, city.SEA_LEVEL + 0.1, turn)
    for x, y in city.LAMPS:
        models.put("StreetLamp", x, y)
        lamp("POINT", (x, y, 2.6), 260, (1.0, 0.58, 0.25))

    bpy.ops.mesh.primitive_plane_add(size=900, location=(0, 0, city.SEA_LEVEL))
    bpy.context.object.data.materials.append(
        surface("Water", (0.010, 0.022, 0.035), 0.12, noise=0.35)
    )
    # The fire itself stands behind the houses, and its sparks fly over them.
    rng = random.Random(3)
    for x in (-26, -4, 20, 38):
        lamp("POINT", (x, 46, 14), 16000, (1.0, 0.30, 0.06), 6.0)
    ember = surface("Ember", (1.0, 0.42, 0.10), 1.0, glow=5.0)
    for _ in range(170):
        bpy.ops.mesh.primitive_ico_sphere_add(
            subdivisions=1,
            radius=rng.uniform(0.03, 0.10),
            location=(rng.uniform(-50, 50), rng.uniform(-14, 42), rng.uniform(6, 30)),
        )
        bpy.context.object.data.materials.append(ember)
    moon = lamp("SUN", (0, 0, 50), 0.35, (0.45, 0.60, 1.0))
    moon.rotation_euler = (0.9, 0.2, 0.5)
    sky()


def paint(path):
    scene = bpy.context.scene
    camera = link(bpy.data.objects.new("Camera", bpy.data.cameras.new("Camera")))
    camera.data.lens, camera.data.clip_end = 40, 2000
    camera.location = (0.0, -70.0, 6.5)
    way = Vector((0.0, 6.0, 5.2)) - camera.location
    camera.rotation_euler = way.to_track_quat("-Z", "Y").to_euler()
    scene.camera = camera
    scene.render.resolution_x, scene.render.resolution_y = city.PICTURE_SIZE
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGB"
    scene.view_settings.exposure = 0.25
    scene.render.filepath = str(path)
    bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    models_folder, picture = map(Path, sys.argv[sys.argv.index("--") + 1 :][:2])
    bpy.ops.wm.read_factory_settings(use_empty=True)
    build(models_folder.resolve())
    paint(picture.resolve())
