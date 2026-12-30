"""Blender script: writes the models of the TowerDefence example.

From the examples project root:

    blender --background --factory-startup --python Tools/Generators/TowerDefence.py -- Content/SourceMedia/DCC/TowerDefence

It writes Island.glb, Tree.glb, Bot.glb, Tower.glb, Cannon.glb,
Lighthouse.glb and Shaft.glb. Each has as
many nodes as it has parts that move or change by themselves, and few materials
without images. A bot and the lighthouse look along -Y, which is forward in
Oxygen. Add `--preview <folder>` to render a picture of each.
"""

import math
import random
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Matrix, Vector, noise

sys.path.insert(0, str(Path(__file__).resolve().parent))

import tower_defence_layout as layout

# Name: base colour, metallic, roughness, emission and its strength.
MATERIALS = {
    "Grass": ((0.13, 0.24, 0.07), 0.0, 0.95, None),
    "Path": ((0.42, 0.31, 0.18), 0.0, 0.95, None),
    "Sand": ((0.50, 0.41, 0.26), 0.0, 0.95, None),
    "Rock": ((0.22, 0.21, 0.22), 0.0, 0.9, None),
    "Dark": ((0.01, 0.01, 0.015), 0.0, 1.0, None),
    "Bark": ((0.16, 0.09, 0.05), 0.0, 0.95, None),
    "Needles": ((0.05, 0.17, 0.09), 0.0, 0.9, None),
    "Shell": ((0.16, 0.42, 0.52), 0.35, 0.38, None),
    "Joint": ((0.10, 0.10, 0.12), 0.8, 0.45, None),
    "Eye": ((0.9, 0.95, 1.0), 0.0, 0.3, ((0.65, 0.9, 1.0), 6.0)),
    "Flame": ((1.0, 0.7, 0.3), 0.0, 0.4, ((1.0, 0.55, 0.16), 10.0)),
    "Stone": ((0.46, 0.44, 0.41), 0.0, 0.85, None),
    "Slate": ((0.17, 0.11, 0.24), 0.0, 0.6, None),
    "Wood": ((0.24, 0.14, 0.07), 0.0, 0.85, None),
    "Crystal": ((0.35, 0.8, 1.0), 0.0, 0.15, ((0.25, 0.75, 1.0), 12.0)),
    "White": ((0.80, 0.78, 0.74), 0.0, 0.7, None),
    "Red": ((0.55, 0.05, 0.04), 0.0, 0.6, None),
    "Barrel": ((0.05, 0.055, 0.07), 0.6, 0.4, None),
    "Light": ((1.0, 0.9, 0.7), 0.0, 1.0, None),
    "Window": ((1.0, 0.8, 0.45), 0.0, 0.3, ((1.0, 0.65, 0.25), 5.0)),
}


def material(name):
    found = bpy.data.materials.get(name)
    if found is not None:
        return found
    color, metallic, roughness, emission = MATERIALS[name]
    made = bpy.data.materials.new(name)
    made.use_nodes = True
    made.diffuse_color = (*color, 1.0)
    shader = made.node_tree.nodes["Principled BSDF"]
    shader.inputs["Base Color"].default_value = (*color, 1.0)
    shader.inputs["Metallic"].default_value = metallic
    shader.inputs["Roughness"].default_value = roughness
    if emission is not None:
        glow, strength = emission
        shader.inputs["Emission Color"].default_value = (*glow, 1.0)
        shader.inputs["Emission Strength"].default_value = strength
    return made


class Part:
    """One node: shapes with a material each, around the node's own origin."""

    def __init__(self, name, at=(0.0, 0.0, 0.0), parent=None):
        self.bm = bmesh.new()
        self.slots = []
        self.object = bpy.data.objects.new(name, bpy.data.meshes.new(name))
        self.object.location = at
        self.object.parent = parent
        bpy.context.scene.collection.objects.link(self.object)

    def _take(self, faces, name, smooth):
        if name not in self.slots:
            self.slots.append(name)
        for face in faces:
            face.material_index = self.slots.index(name)
            face.smooth = smooth

    def _new_faces(self, make, matrix, name, smooth, bevel):
        before = set(self.bm.faces)
        made = make()
        bmesh.ops.transform(self.bm, matrix=matrix, verts=made["verts"])
        if bevel:
            edges = {e for v in made["verts"] for e in v.link_edges}
            bmesh.ops.bevel(
                self.bm,
                geom=list(edges),
                offset=bevel,
                segments=2,
                profile=0.5,
                affect="EDGES",
                clamp_overlap=True,
            )
        self._take(set(self.bm.faces) - before, name, smooth)

    def box(self, name, at, size, bevel=0.03, turn=None):
        matrix = Matrix.Translation(at)
        if turn is not None:
            matrix = matrix @ Matrix.Rotation(turn[0], 4, turn[1])
        matrix = matrix @ Matrix.Diagonal((*size, 1.0))
        self._new_faces(
            lambda: bmesh.ops.create_cube(self.bm, size=1.0),
            matrix,
            name,
            False,
            bevel,
        )
        return self

    def cone(
        self, name, at, low, high, height, sides=12, smooth=False, bevel=0.0, turn=None
    ):
        """A cone, or a cylinder when both radii are the same. `at` is its foot."""
        matrix = Matrix.Translation(at)
        if turn is not None:
            matrix = matrix @ Matrix.Rotation(turn[0], 4, turn[1])
        matrix = matrix @ Matrix.Translation((0.0, 0.0, height / 2.0))
        self._new_faces(
            lambda: bmesh.ops.create_cone(
                self.bm,
                cap_ends=True,
                segments=sides,
                radius1=low,
                radius2=high,
                depth=height,
            ),
            matrix,
            name,
            smooth,
            bevel,
        )
        return self

    def shell(self, name, near, far, length, sides=28):
        """The side of a cone along -Y, from the origin."""
        self._new_faces(
            lambda: bmesh.ops.create_cone(
                self.bm,
                cap_ends=False,
                segments=sides,
                radius1=near,
                radius2=far,
                depth=length,
            ),
            Matrix.Rotation(math.pi / 2, 4, "X")
            @ Matrix.Translation((0.0, 0.0, length / 2.0)),
            name,
            True,
            0.0,
        )
        return self

    def ball(self, name, at, size, detail=2, smooth=True):
        size = size if isinstance(size, tuple) else (size, size, size)
        self._new_faces(
            lambda: bmesh.ops.create_icosphere(
                self.bm, subdivisions=detail, radius=1.0
            ),
            Matrix.Translation(at) @ Matrix.Diagonal((*size, 1.0)),
            name,
            smooth,
            0.0,
        )
        return self

    def rock(self, name, at, size, seed):
        """A stone with flat sides."""
        before = set(self.bm.faces)
        made = bmesh.ops.create_icosphere(self.bm, subdivisions=2, radius=1.0)
        rng = random.Random(seed)
        shift = Vector((rng.random() * 50.0, rng.random() * 50.0, 0.0))
        for vert in made["verts"]:
            vert.co *= 1.0 + 0.45 * noise.noise(vert.co * 1.1 + shift)
        bmesh.ops.transform(
            self.bm,
            matrix=Matrix.Translation(at)
            @ Matrix.Rotation(rng.random() * 6.28, 4, "Z")
            @ Matrix.Diagonal((*size, 1.0)),
            verts=made["verts"],
        )
        self._take(set(self.bm.faces) - before, name, False)
        return self

    def done(self, along=None):
        mesh = self.object.data
        bmesh.ops.recalc_face_normals(self.bm, faces=self.bm.faces)
        uv = self.bm.loops.layers.uv.new("UVMap")
        for face in self.bm.faces:
            normal = face.normal
            axis = max(range(3), key=lambda k: abs(normal[k]))
            u, v = [k for k in range(3) if k != axis]
            for loop in face.loops:
                if along is None:
                    loop[uv].uv = (loop.vert.co[u], loop.vert.co[v])
                else:
                    # Blender counts V from below, and an image from above.
                    loop[uv].uv = (0.5, 1.0 + loop.vert.co.y / along)
        self.bm.to_mesh(mesh)
        self.bm.free()
        for name in self.slots:
            mesh.materials.append(material(name))
        return self.object


# -- The island ------------------------------------------------------------------


def ground_height(x, y):
    """Flat where the game is played, and down into the sea at the shore."""
    at_edge = layout.shore(x, y)
    ripple = 0.10 * noise.noise(Vector((x * 0.35, y * 0.35, 3.0)))
    away = min(1.0, max(0.0, (layout.distance_to_path(x, y) - 1.3) / 1.5))
    height = ripple * away
    if at_edge > 0.86:
        fall = (at_edge - 0.86) / 0.14
        height -= 1.0 * fall * fall + 0.55 * max(0.0, fall - 1.0)
    return max(height, -3.5)


def beside_path(x, y):
    """Moves a point that is almost at the edge of the path onto it."""
    away = layout.distance_to_path(x, y) - layout.PATH_HALF_WIDTH
    if abs(away) > 0.31:
        return x, y
    step = 0.02
    slope = Vector(
        (
            layout.distance_to_path(x + step, y) - layout.distance_to_path(x - step, y),
            layout.distance_to_path(x, y + step) - layout.distance_to_path(x, y - step),
        )
    )
    if slope.length < 1e-6:
        return x, y
    slope.normalize()
    return x - slope.x * away, y - slope.y * away


def ground_material(x, y, steepness):
    if (
        layout.distance_to_path(x, y) < layout.PATH_HALF_WIDTH
        and layout.shore(x, y) < 0.93
    ):
        return "Path"
    at_edge = layout.shore(x, y)
    if at_edge > 0.93:
        return "Sand" if at_edge < 1.08 else "Rock"
    return "Rock" if steepness < 0.75 else "Grass"


def island():
    part = Part("Island")
    step = 0.6
    columns = int(2 * (layout.ISLAND[0] + 5.0) / step)
    rows = int(2 * (layout.ISLAND[1] + 5.0) / step)
    rng = random.Random(3)
    grid = {}
    for row in range(rows + 1):
        for column in range(columns + 1):
            x = (column - columns / 2) * step + rng.uniform(-0.15, 0.15)
            y = (row - rows / 2) * step + rng.uniform(-0.15, 0.15)
            x, y = beside_path(x, y)
            if layout.shore(x, y) < 1.22:
                grid[row, column] = part.bm.verts.new((x, y, ground_height(x, y)))
    for row in range(rows):
        for column in range(columns):
            corners = [
                grid.get((row, column)),
                grid.get((row, column + 1)),
                grid.get((row + 1, column + 1)),
                grid.get((row + 1, column)),
            ]
            if None in corners:
                continue
            a, b, c, d = corners
            pairs = (
                ((a, b, c), (a, c, d)) if (row + column) % 2 else ((a, b, d), (b, c, d))
            )
            for three in pairs:
                face = part.bm.faces.new(three)
                face.normal_update()
                middle = face.calc_center_median()
                part._take(
                    [face], ground_material(middle.x, middle.y, face.normal.z), False
                )
    part.done()

    cave = Part("Cave", (*layout.CAVE, 0.0))
    # The mouth looks along the first stretch of the path.
    ahead = Vector(layout.PATH[1]) - Vector(layout.PATH[0])
    turn = math.atan2(ahead.y, ahead.x)
    ring = 9
    for index in range(ring):
        angle = math.pi * index / (ring - 1)
        across, up = 2.1 * math.cos(angle), 2.5 * math.sin(angle)
        for depth in range(3):
            at = Vector(
                (
                    -0.3 - 1.25 * depth,
                    across * (1 + 0.1 * depth),
                    up * (1 - 0.12 * depth),
                )
            )
            at.rotate(Matrix.Rotation(turn, 3, "Z"))
            cave.rock("Rock", at, (1.05, 0.95, 0.85), index * 7 + depth)
    back = Vector((-2.2, 0.0, 0.85))
    back.rotate(Matrix.Rotation(turn, 3, "Z"))
    cave.ball("Dark", back, (1.2, 1.6, 1.5), 2)
    cave.done()

    rocks = Part("Rocks")
    placed = 0
    while placed < 46:
        angle = rng.uniform(0.0, 2 * math.pi)
        far = rng.uniform(0.95, 1.14)
        x, y = (
            far * layout.ISLAND[0] * math.cos(angle),
            far * layout.ISLAND[1] * math.sin(angle),
        )
        size = rng.uniform(0.35, 1.5)
        rocks.rock(
            "Rock",
            (x, y, ground_height(x, y)),
            (size, size * 0.8, size * 0.75),
            placed + 100,
        )
        placed += 1
    rocks.done()


def tree():
    trunk = Part("Tree")
    trunk.cone("Bark", (0, 0, -0.2), 0.17, 0.09, 1.3, 7)
    for level, (low, foot, height) in enumerate(
        ((1.05, 0.75, 1.35), (0.82, 1.5, 1.25), (0.55, 2.25, 1.2))
    ):
        trunk.cone("Needles", (0.03 * level, -0.02 * level, foot), low, 0.02, height, 8)
    trunk.done()


# -- The bot ---------------------------------------------------------------------


def bot():
    """About a metre high, looking along -Y."""
    root = bpy.data.objects.new("Bot", None)
    bpy.context.scene.collection.objects.link(root)
    body = Part("Body", (0, 0, 0.55), root)
    body.ball("Shell", (0, 0, 0), (0.27, 0.24, 0.29), 3)
    body.cone("Joint", (0, 0, -0.30), 0.17, 0.20, 0.08, 16)
    body.cone("Joint", (0, 0, 0.20), 0.12, 0.10, 0.10, 12)
    body.box("Joint", (0, 0.24, 0.02), (0.24, 0.12, 0.28), 0.03)
    body = body.done()
    head = Part("Head", (0, 0, 0.36), body)
    head.box("Shell", (0, 0, 0.13), (0.44, 0.34, 0.29), 0.09)
    head.box("Joint", (0, -0.155, 0.13), (0.34, 0.05, 0.17), 0.03)
    head.cone("Joint", (0, 0.02, 0.26), 0.014, 0.010, 0.17, 6)
    head = head.done()
    eyes = Part("Eyes", (0, -0.18, 0.13), head)
    for side in (-1, 1):
        eyes.ball("Eye", (0.085 * side, 0, 0), (0.045, 0.022, 0.055), 2)
    eyes.done()
    for side, name in ((1, "Left"), (-1, "Right")):
        leg = Part(f"Leg{name}", (0.13 * side, 0, 0.27), root)
        leg.cone("Joint", (0, 0, -0.20), 0.045, 0.05, 0.22, 8)
        leg.box("Shell", (0, -0.04, -0.225), (0.15, 0.24, 0.09), 0.03)
        leg.done()
        arm = Part(f"Arm{name}", (0.29 * side, 0, 0.10), body)
        arm.ball("Joint", (0, 0, 0), 0.06, 2)
        arm.cone("Shell", (0, 0, -0.26), 0.055, 0.045, 0.24, 8)
        arm.ball("Joint", (0, 0, -0.28), 0.05, 2)
        arm = arm.done()
        if name == "Left":
            lantern = Part("Lantern", (0.02, -0.06, -0.33), arm)
            lantern.cone("Joint", (0, 0, -0.03), 0.02, 0.075, 0.05, 8)
            lantern.cone("Flame", (0, 0, -0.17), 0.058, 0.058, 0.14, 8)
            lantern.cone("Joint", (0, 0, -0.20), 0.075, 0.07, 0.03, 8)
            lantern.done()


# -- What the player builds ----------------------------------------------------------


def tower():
    root = bpy.data.objects.new("Tower", None)
    bpy.context.scene.collection.objects.link(root)
    base = Part("Base", (0, 0, 0), root)
    base.cone("Stone", (0, 0, -0.15), 0.98, 0.88, 0.50, 10, bevel=0.04)
    base.cone("Stone", (0, 0, 0.32), 0.68, 0.56, 1.75, 10, bevel=0.03)
    base.cone("Stone", (0, 0, 2.02), 0.60, 0.80, 0.28, 10, bevel=0.03)
    for index in range(10):
        angle = 2 * math.pi * (index + 0.5) / 10
        base.box(
            "Stone",
            (0.70 * math.cos(angle), 0.70 * math.sin(angle), 2.42),
            (0.17, 0.25, 0.30),
            0.025,
            (angle, "Z"),
        )
    base.box("Wood", (0, -0.69, 0.68), (0.36, 0.14, 0.70), 0.03)
    for angle in (0.55, 2.6, 4.0):
        base.box(
            "Window",
            (0.585 * math.cos(angle), 0.585 * math.sin(angle), 1.45),
            (0.09, 0.13, 0.30),
            0.02,
            (angle, "Z"),
        )
    base.done()
    head = Part("Head", (0, 0, 2.95), root)
    head.ball("Crystal", (0, 0, 0.10), (0.22, 0.22, 0.42), 1, smooth=False)
    head.done()
    crown = Part("Crown", (0, 0, 2.28), root)
    for index in range(4):
        angle = math.pi / 4 + math.pi / 2 * index
        crown.cone(
            "Wood",
            (0.42 * math.cos(angle), 0.42 * math.sin(angle), 0),
            0.045,
            0.045,
            1.30,
            6,
        )
    crown.cone("Slate", (0, 0, 1.28), 0.86, 0.03, 0.95, 8)
    crown.ball("Flame", (0, 0, 2.27), 0.07, 2)
    crown.done()


def cannon():
    root = bpy.data.objects.new("Cannon", None)
    bpy.context.scene.collection.objects.link(root)
    base = Part("Base", (0, 0, 0), root)
    base.cone("Stone", (0, 0, -0.15), 1.02, 0.92, 0.50, 8, bevel=0.04)
    base.cone("Stone", (0, 0, 0.32), 0.80, 0.66, 0.85, 8, bevel=0.03)
    base.cone("Stone", (0, 0, 1.14), 0.74, 0.82, 0.18, 8, bevel=0.02)
    base.box("Wood", (0, -0.78, 0.60), (0.36, 0.12, 0.56), 0.03)
    base.done()
    head = Part("Head", (0, 0, 1.62), root)
    for side in (-1, 1):
        head.box("Wood", (0.36 * side, 0.05, -0.12), (0.12, 0.72, 0.52), 0.03)
    # It points along -Y, as all that looks ahead.
    ahead = (math.pi / 2, "X")
    head.cone(
        "Barrel",
        (0, 0.55, 0),
        0.34,
        0.27,
        1.45,
        12,
        smooth=True,
        bevel=0.03,
        turn=ahead,
    )
    head.cone("Barrel", (0, -0.86, 0), 0.34, 0.34, 0.20, 12, bevel=0.03, turn=ahead)
    head.ball("Barrel", (0, 0.58, 0), 0.32, 2)
    head.ball("Flame", (0, 0.92, 0), 0.08, 2)
    head.done()


def lighthouse():
    root = bpy.data.objects.new("Lighthouse", None)
    bpy.context.scene.collection.objects.link(root)
    body = Part("Building", (0, 0, 0), root)
    body.cone("Stone", (0, 0, -0.2), 2.05, 1.85, 0.75, 16, bevel=0.05)
    low, foot, level = 1.45, 0.55, 1.45
    for band in range(5):
        high = low - 0.115
        body.cone(
            "White" if band % 2 == 0 else "Red", (0, 0, foot), low, high, level, 20
        )
        low, foot = high, foot + level
    body.cone("Joint", (0, 0, foot), 0.92, 1.28, 0.22, 20, bevel=0.02)
    for index in range(12):
        angle = 2 * math.pi * index / 12
        body.cone(
            "Joint",
            (1.18 * math.cos(angle), 1.18 * math.sin(angle), foot + 0.2),
            0.025,
            0.025,
            0.5,
            5,
        )
    body.cone("Joint", (0, 0, foot + 0.68), 1.21, 1.21, 0.04, 20)
    body.cone("Joint", (0, 0, foot + 0.2), 0.60, 0.60, 0.18, 14)
    for index in range(6):
        angle = 2 * math.pi * index / 6
        body.cone(
            "Joint",
            (0.56 * math.cos(angle), 0.56 * math.sin(angle), foot + 0.36),
            0.03,
            0.03,
            1.0,
            5,
        )
    body.cone("Red", (0, 0, foot + 1.34), 0.80, 0.06, 0.75, 14)
    body.ball("Joint", (0, 0, foot + 2.12), 0.10, 2)
    body.box("Wood", (0, -1.46, 1.05), (0.72, 0.22, 1.20), 0.04)
    for index, (angle, height) in enumerate(
        ((-1.2, 2.7), (0.6, 3.6), (2.4, 4.6), (-1.9, 5.6), (1.2, 6.4))
    ):
        out = 1.40 - 0.0793 * (height - 0.55)
        body.box(
            "Window",
            (out * math.cos(angle), out * math.sin(angle), height),
            (0.14, 0.30, 0.46),
            0.03,
            (angle, "Z"),
        )
    body.done()
    lamp = Part("Lamp", (0, 0, foot + 0.82), root)
    lamp.ball("Flame", (0, 0, 0), (0.26, 0.26, 0.34), 2)
    lamp.done()


def shaft():
    """Light in the mist. An image makes it fade along the way, and shells inside each
    other make its edge soft."""
    part = Part("Shaft")
    length, shells = 24.0, 14
    for index in range(shells):
        width = ((index + 1) / shells) ** 0.8
        part.shell(
            "Light", 0.20 * width, 0.20 * width + 0.24 * length * width, length, 40
        )
    part.done(along=length)


# -- Writing --------------------------------------------------------------------------


def picture(folder, name, distance, height):
    scene = bpy.context.scene
    camera = bpy.data.objects.new("Camera", bpy.data.cameras.new("Camera"))
    scene.collection.objects.link(camera)
    target = Vector((0, 0, height))
    camera.location = target + Vector((0.55, -0.85, 0.5)).normalized() * distance
    camera.rotation_euler = (
        (target - camera.location).to_track_quat("-Z", "Y").to_euler()
    )
    camera.data.clip_end = 500.0
    sun = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", "SUN"))
    sun.data.energy = 3.0
    sun.rotation_euler = (0.7, 0.2, 0.5)
    scene.collection.objects.link(sun)
    world = bpy.data.worlds.new("World")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.25, 0.3, 0.4, 1.0)
    scene.world = world
    scene.camera = camera
    scene.render.resolution_x, scene.render.resolution_y = 720, 540
    scene.render.filepath = str(Path(folder) / f"{name}.png")
    bpy.ops.render.render(write_still=True)


def write_models(views):
    """Writes each model: how it is made, and where its picture is taken from."""
    arguments = sys.argv[sys.argv.index("--") + 1 :]
    folder = Path(arguments[0])
    preview = (
        arguments[arguments.index("--preview") + 1]
        if "--preview" in arguments
        else None
    )
    folder.mkdir(parents=True, exist_ok=True)
    for name, (build, distance, height) in views.items():
        bpy.ops.wm.read_factory_settings(use_empty=True)
        build()
        bpy.ops.export_scene.gltf(
            filepath=str(folder / f"{name}.glb"),
            export_format="GLB",
            export_yup=True,
            export_apply=True,
            export_animations=False,
            export_cameras=False,
            export_lights=False,
        )
        if preview is not None:
            picture(preview, name, distance, height)


if __name__ == "__main__":
    write_models(
        {
            "Island": (island, 62.0, 0.0),
            "Tree": (tree, 7.5, 1.7),
            "Bot": (bot, 2.9, 0.55),
            "Tower": (tower, 8.5, 2.0),
            "Cannon": (cannon, 6.5, 1.0),
            "Lighthouse": (lighthouse, 19.0, 4.6),
            "Shaft": (shaft, 40.0, 0.0),
        }
    )
