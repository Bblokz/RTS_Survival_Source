"""Shared Blender parts for the world builder's button icons: one camera, one light, one set of materials.

Built on Source/Tools/BarrageIcons/pbr_icon_lib.py (same studio picture, metal and paint shaders), but without the hexagon:
the button frame of the steel UI is the frame. Two ways to place things:
  world   Z up, seen from the front left and above: ground tiles, crates, tanks.
  card    build in X right / Y up / Z to the viewer inside card(): sheets, arrows and signs that face the camera, turned
          a little so their thickness shows.
fit_camera() makes every icon fill the same share of the picture.
"""
import math
import os
import random
import sys

import bpy
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "BarrageIcons"))
import pbr_icon_lib as base  # noqa: E402

CAMERA_YAW = -28.0
CAMERA_PITCH = 34.0
FILL = 0.96
M = {}


# ------------------------------------------------------------------------------------------------------------- scene
def setup(samples, resolution, threads):
    base.SAMPLES, base.RES = samples, resolution
    scene = base.reset_scene()
    scene.render.threads_mode = 'FIXED'
    scene.render.threads = threads
    base.setup_world()
    scene.world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.38
    materials()
    return scene


def clear():
    for thing in list(bpy.data.objects):
        bpy.data.objects.remove(thing, do_unlink=True)
    for name in [c.name for c in bpy.data.collections]:
        bpy.data.collections.remove(bpy.data.collections[name])
    base.COLL = bpy.data.collections.new("Icon")
    bpy.context.scene.collection.children.link(base.COLL)


def view_matrix():
    """Turns card axes (right, up, to the viewer) into world axes."""
    return (Matrix.Rotation(math.radians(CAMERA_YAW), 4, 'Z') @ Matrix.Rotation(math.radians(90.0 - CAMERA_PITCH), 4, 'X'))


def lights():
    turn = view_matrix()
    for name, place, energy, size, color in (
            ("Key", (-4.5, 5.0, 6.5), 820, 2.0, (1.0, 0.97, 0.92)),
            ("Rim", (5.5, 2.5, -3.0), 1000, 1.6, (0.80, 0.90, 1.0)),
            ("Fill", (4.0, -3.5, 6.0), 110, 4.0, (1.0, 0.98, 0.95))):
        base.add_area(name, turn @ Vector(place), energy, size, color)


def fit_camera():
    turn = view_matrix()
    bpy.context.view_layer.update()
    graph = bpy.context.evaluated_depsgraph_get()
    back = turn.inverted()
    low, high = Vector((1e9, 1e9)), Vector((-1e9, -1e9))
    for thing in base.COLL.all_objects:
        if thing.type not in ('MESH', 'CURVE'):
            continue
        shown = thing.evaluated_get(graph)
        mesh = shown.to_mesh()
        for vertex in mesh.vertices:
            place = back @ (shown.matrix_world @ vertex.co)
            low = Vector((min(low.x, place.x), min(low.y, place.y)))
            high = Vector((max(high.x, place.x), max(high.y, place.y)))
        shown.to_mesh_clear()
    middle, size = (low + high) / 2, max(high.x - low.x, high.y - low.y)
    data = bpy.data.cameras.new("Cam")
    data.type = 'ORTHO'
    data.ortho_scale = size / FILL
    camera = bpy.data.objects.new("Cam", data)
    bpy.context.scene.collection.objects.link(camera)
    camera.matrix_world = turn @ Matrix.Translation((middle.x, middle.y, 20.0))
    bpy.context.scene.camera = camera


# --------------------------------------------------------------------------------------------------------- materials
def paint(name, color, low=0.32, high=0.5, wear=0.36, dirt=0.45, bare=(0.55, 0.55, 0.57)):
    """Enamel as on the game's vehicles: uneven, a little dirty, and with wear > 0 rubbed down to the steel in spots."""
    m, nt, b = base.new_mat(name)
    cloud = base.noise(nt, 2.6, 8.0)
    level = nt.nodes.new("ShaderNodeMapRange")
    level.inputs["From Min"].default_value, level.inputs["From Max"].default_value = 0.35, 0.65
    level.inputs["To Min"].default_value, level.inputs["To Max"].default_value = 1.0 - dirt, 1.12
    grime = nt.nodes.new("ShaderNodeMixRGB")
    grime.blend_type = 'MULTIPLY'
    grime.inputs["Fac"].default_value = 1.0
    grime.inputs["Color1"].default_value = (*color, 1)
    nt.links.new(cloud.outputs["Fac"], level.inputs["Value"])
    nt.links.new(level.outputs["Result"], grime.inputs["Color2"])
    result = grime.outputs["Color"]
    if wear:
        spots = base.noise(nt, 5.5, 10.0)
        ramp = nt.nodes.new("ShaderNodeValToRGB")
        ramp.color_ramp.elements[0].position = 1.0 - wear
        ramp.color_ramp.elements[1].position = 1.0 - wear + 0.03
        mix = nt.nodes.new("ShaderNodeMixRGB")
        mix.inputs["Color2"].default_value = (*bare, 1)
        nt.links.new(spots.outputs["Fac"], ramp.inputs["Fac"])
        nt.links.new(ramp.outputs["Color"], mix.inputs["Fac"])
        nt.links.new(result, mix.inputs["Color1"])
        nt.links.new(ramp.outputs["Color"], b.inputs["Metallic"])
        result = mix.outputs["Color"]
    nt.links.new(result, b.inputs["Base Color"])
    base.rough_from_noise(nt, b, low, high, 9.0)
    base.bump(nt, b, 0.06, 30.0)
    return m


def vertex_paint(name):
    """Ground: colour from the mesh, broken up a little."""
    m, nt, b = base.new_mat(name)
    color = nt.nodes.new("ShaderNodeVertexColor")
    color.layer_name = "Col"
    speckle = base.noise(nt, 9.0, 8.0)
    level = nt.nodes.new("ShaderNodeMapRange")
    level.inputs["To Min"].default_value = 0.62
    level.inputs["To Max"].default_value = 1.38
    mix = nt.nodes.new("ShaderNodeMixRGB")
    mix.blend_type = 'MULTIPLY'
    mix.inputs["Fac"].default_value = 1.0
    nt.links.new(speckle.outputs["Fac"], level.inputs["Value"])
    nt.links.new(color.outputs["Color"], mix.inputs["Color1"])
    nt.links.new(level.outputs["Result"], mix.inputs["Color2"])
    nt.links.new(mix.outputs["Color"], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.85
    base.bump(nt, b, 0.35, 22.0)
    return m


def materials():
    M["steel"] = base.mat_metal("Steel", (0.86, 0.87, 0.90), 0.28, 0.44)
    M["dark"] = base.mat_metal("Dark", (0.34, 0.36, 0.40), 0.28, 0.45)
    M["brass"] = base.mat_metal("Brass", (0.95, 0.66, 0.25), 0.2, 0.34, 0.01)
    M["red"] = paint("Red", (0.62, 0.022, 0.014))
    M["blue"] = paint("Blue", (0.035, 0.20, 0.62))
    M["green"] = paint("Green", (0.09, 0.42, 0.05))
    M["white"] = paint("White", (0.62, 0.60, 0.53), wear=0.0)
    M["yellow"] = paint("Yellow", (0.85, 0.43, 0.02), wear=0.0)
    M["paper"] = paint("Paper", (0.74, 0.64, 0.44), 0.7, 0.85, wear=0.0, dirt=0.3)
    M["ink"] = paint("Ink", (0.06, 0.065, 0.07), 0.6, 0.8, wear=0.0)
    M["folder"] = paint("Folder", (0.42, 0.22, 0.07), 0.5, 0.7, wear=0.0)
    M["olive"] = paint("Olive", (0.17, 0.18, 0.07), 0.45, 0.6)
    M["rubber"] = paint("Rubber", (0.045, 0.045, 0.05), 0.5, 0.65, wear=0.40)
    M["wood"] = base.mat_wood("Wood", (0.52, 0.27, 0.09))
    M["darkwood"] = base.mat_wood("DarkWood", (0.26, 0.12, 0.04))
    M["canvas"] = paint("Canvas", (0.58, 0.52, 0.36), 0.8, 0.95, wear=0.0)
    M["sack"] = paint("Sack", (0.44, 0.32, 0.16), 0.8, 0.95, wear=0.0)
    M["fir"] = paint("Fir", (0.035, 0.16, 0.035), 0.6, 0.8, wear=0.0)
    M["roof"] = paint("Roof", (0.40, 0.07, 0.03), 0.5, 0.7, wear=0.0)
    M["ground"] = vertex_paint("Ground")
    M["glow"] = base.mat_emit("Glow", (1.0, 0.42, 0.04), 1.0)
    M["sun"] = base.mat_emit("Sun", (1.0, 0.60, 0.10), 0.75)
    M["glass"] = paint("Glass", (0.03, 0.05, 0.08), 0.1, 0.2)


# ---------------------------------------------------------------------------------------------------------- geometry
def finish(thing, mat, smooth=35.0):
    thing.data.materials.append(mat if not isinstance(mat, str) else M[mat])
    if thing.type == 'MESH':
        for polygon in thing.data.polygons:
            polygon.use_smooth = True
        thing.data.use_auto_smooth = True
        thing.data.auto_smooth_angle = math.radians(smooth)
    return thing


def added(mat, bevel=0.0, smooth=35.0):
    thing = bpy.context.active_object
    base.rehome(thing)
    finish(thing, mat, smooth)
    if bevel:
        edge = thing.modifiers.new("Bevel", 'BEVEL')
        edge.width, edge.segments = bevel, 3
        edge.limit_method = 'ANGLE'
    return thing


def box(size, at=(0, 0, 0), mat="steel", turn=(0, 0, 0), bevel=0.03):
    bpy.ops.mesh.primitive_cube_add(size=1, location=at, rotation=[math.radians(a) for a in turn])
    thing = bpy.context.active_object
    thing.data.transform(Matrix.Diagonal((*size, 1)))
    return added(mat, bevel)


def rod(radius, length, at=(0, 0, 0), mat="steel", turn=(0, 0, 0), bevel=0.0, top=None, sides=48):
    bpy.ops.mesh.primitive_cone_add(vertices=sides, radius1=radius, radius2=radius if top is None else top, depth=length,
                                    location=at, rotation=[math.radians(a) for a in turn])
    return added(mat, bevel)


def ball(radius, at=(0, 0, 0), mat="steel", squash=(1, 1, 1)):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=48, ring_count=24, radius=radius, location=at)
    thing = bpy.context.active_object
    thing.data.transform(Matrix.Diagonal((*squash, 1)))
    return added(mat, smooth=80)


def ring(radius, thick, at=(0, 0, 0), mat="brass", turn=(0, 0, 0)):
    thing = base.torus("Ring", radius, thick, at, M[mat], [math.radians(a) for a in turn])
    return thing


def lathe(profile, at=(0, 0, 0), mat="steel", turn=(0, 0, 0), smooth=40.0):
    thing = base.lathe("Lathe", profile, M[mat], 64, smooth)
    thing.location = at
    thing.rotation_euler = [math.radians(a) for a in turn]
    return thing


def plate(outlines, depth, at=(0, 0, 0), mat="steel", turn=(0, 0, 0), bevel=0.02):
    """Extruded flat shape in the XY plane; outlines after the first are holes."""
    if not isinstance(outlines[0][0], (list, tuple)):
        outlines = [outlines]
    curve = bpy.data.curves.new("Plate", 'CURVE')
    curve.dimensions, curve.fill_mode = '2D', 'BOTH'
    curve.extrude, curve.bevel_depth, curve.bevel_resolution = max(depth / 2 - bevel, 0.001), bevel, 3
    curve.offset = -bevel
    for outline in outlines:
        spline = curve.splines.new('POLY')
        spline.points.add(len(outline) - 1)
        for point, (x, y) in zip(spline.points, outline):
            point.co = (x, y, 0, 1)
        spline.use_cyclic_u = True
    thing = bpy.data.objects.new("Plate", curve)
    base.link(thing)
    thing.location = at
    thing.rotation_euler = [math.radians(a) for a in turn]
    curve.materials.append(M[mat] if isinstance(mat, str) else mat)
    return thing


def circle(radius, count=64, at=(0, 0)):
    return [(at[0] + radius * math.cos(2 * math.pi * i / count), at[1] + radius * math.sin(2 * math.pi * i / count))
            for i in range(count)]


def star(radius, inner=0.42, points=5):
    return [((radius if i % 2 == 0 else radius * inner) * math.sin(math.pi * i / points),
             (radius if i % 2 == 0 else radius * inner) * math.cos(math.pi * i / points)) for i in range(points * 2)]


def cog(radius, teeth=8, depth=0.24):
    shape = []
    for tooth in range(teeth):
        for part, reach in ((-0.30, 1 - depth), (-0.20, 1.0), (0.20, 1.0), (0.30, 1 - depth)):
            angle = 2 * math.pi * (tooth + part) / teeth
            shape.append((radius * reach * math.sin(angle), radius * reach * math.cos(angle)))
    return shape[::-1]


def arrow(length, width, head, head_width):
    """Points up, middle at the origin."""
    half, body = length / 2, width / 2
    return [(-body, -half), (body, -half), (body, half - head), (head_width / 2, half - head), (0, half),
            (-head_width / 2, half - head), (-body, half - head)]


def arc_arrow(radius, width, start, end, head, head_width, steps=40):
    """A bent arrow from angle start to angle end in degrees, counted from +X towards +Y; the head comes after end."""
    way = 1 if end > start else -1
    outer, inner = [], []
    for step in range(steps + 1):
        angle = math.radians(start + (end - start) * step / steps)
        outer.append(((radius + width / 2) * math.cos(angle), (radius + width / 2) * math.sin(angle)))
        inner.append(((radius - width / 2) * math.cos(angle), (radius - width / 2) * math.sin(angle)))
    angle = math.radians(end)
    out = Vector((math.cos(angle), math.sin(angle)))
    along = Vector((-math.sin(angle), math.cos(angle))) * way
    tip = [tuple(out * (radius + head_width / 2)), tuple(out * radius + along * head), tuple(out * (radius - head_width / 2))]
    return outer + tip + inner[::-1]


def card(parts, yaw=20.0, pitch=-8.0, roll=0.0, at=(0, 0, 0), scale=1.0):
    """Turns parts that were built facing the viewer into the world."""
    holder = bpy.data.objects.new("Card", None)
    base.link(holder)
    for part in parts:
        if part.parent is None:
            part.parent = holder
    holder.matrix_world = (view_matrix() @ Matrix.Translation(at) @ Matrix.Rotation(math.radians(yaw), 4, 'Y')
                           @ Matrix.Rotation(math.radians(pitch), 4, 'X') @ Matrix.Rotation(math.radians(roll), 4, 'Z')
                           @ Matrix.Scale(scale, 4))
    return holder


def group(parts, at=(0, 0, 0), turn=(0, 0, 0), scale=1.0):
    holder = bpy.data.objects.new("Group", None)
    base.link(holder)
    for part in parts:
        if part.parent is None:
            part.parent = holder
    holder.location = at
    holder.rotation_euler = [math.radians(a) for a in turn]
    holder.scale = (scale,) * 3
    return holder


GRASS, SOIL, ROCK, SNOW = (0.13, 0.27, 0.035), (0.20, 0.09, 0.03), (0.27, 0.22, 0.17), (0.80, 0.82, 0.85)


def ground(height, color=None, half=1.0, bottom=-0.42, count=72):
    """A square cut out of the map. height(x, y) and color(x, y, z, steepness) use -1..1."""
    def tint(x, y, z, steep):
        return ROCK if steep > 0.9 else GRASS
    color = color or tint
    vertices, faces, colors = [], [], []
    step = 2.0 / count
    for row in range(count + 1):
        for column in range(count + 1):
            x, y = -1 + column * step, -1 + row * step
            z = height(x, y)
            steep = math.hypot(height(x + 0.02, y) - height(x - 0.02, y), height(x, y + 0.02) - height(x, y - 0.02)) / 0.04
            vertices.append((x * half, y * half, z))
            colors.append(color(x, y, z, steep))
    wide = count + 1
    for row in range(count):
        for column in range(count):
            first = row * wide + column
            faces.append((first, first + 1, first + wide + 1, first + wide))
    mesh = bpy.data.meshes.new("Ground")
    top_faces = len(faces)
    edge = ([column for column in range(wide)] + [row * wide + count for row in range(1, wide)]
            + [count * wide + column for column in range(count - 1, -1, -1)] + [row * wide for row in range(count - 1, 0, -1)])
    for layer in (0, 1):
        for index in edge:
            x, y, z = vertices[index]
            vertices.append((x, y, z if layer == 0 else bottom))
            colors.append(SOIL)
    begin, size = wide * wide, len(edge)
    for index in range(size):
        after = (index + 1) % size
        faces.append((begin + index, begin + size + index, begin + size + after, begin + after))
    mesh.from_pydata(vertices, [], faces)
    layer = mesh.color_attributes.new("Col", 'FLOAT_COLOR', 'POINT')
    for index, value in enumerate(colors):
        layer.data[index].color = (*value, 1)
    thing = bpy.data.objects.new("Ground", mesh)
    base.link(thing)
    finish(thing, "ground", 50)
    for polygon in mesh.polygons[top_faces:]:
        polygon.use_smooth = False
    return thing


def bump(x, y, at=(0, 0), radius=0.8, height=0.8, sharp=2.0):
    """A round hill for height functions."""
    reach = min(math.hypot(x - at[0], y - at[1]) / radius, 1.0)
    return height * (0.5 + 0.5 * math.cos(math.pi * reach)) ** (sharp / 2)


# ----------------------------------------------------------------------------------------------------- shared objects
def crate(size=1.0, at=(0, 0, 0), turn=0.0):
    """Wooden ammunition crate standing on its place."""
    half, board = size / 2, size * 0.13
    parts = [box((size * 0.92,) * 3, (0, 0, half), "wood", bevel=0.01)]
    for a in (-1, 1):
        for b in (-1, 1):
            parts.append(box((size, board, board), (0, a * (half - board / 2), half + b * (half - board / 2)), "darkwood"))
            parts.append(box((board, size, board), (a * (half - board / 2), 0, half + b * (half - board / 2)), "darkwood"))
            parts.append(box((board, board, size), (a * (half - board / 2), b * (half - board / 2), half), "darkwood"))
    return group(parts, at, (0, 0, turn))


def fir(height=1.6, at=(0, 0, 0), radius=0.5):
    parts = [rod(height * 0.05, height * 0.3, (0, 0, height * 0.12), "darkwood")]
    for level in range(3):
        low = height * (0.2 + 0.23 * level)
        wide = radius * (1.0 - 0.25 * level)
        parts.append(rod(wide, height * 0.36, (0, 0, low + height * 0.18), "fir", top=0.0, sides=14))
    return group(parts, at)


def token(mat, at=(0, 0, 0), scale=1.0):
    """A turned piece from a map table that stands for one player."""
    profile = [(0.0, 1.62), (0.14, 1.60), (0.25, 1.52), (0.31, 1.38), (0.30, 1.24), (0.22, 1.11), (0.15, 1.05), (0.31, 1.0),
               (0.31, 0.93), (0.17, 0.88), (0.19, 0.6), (0.30, 0.32), (0.47, 0.22), (0.50, 0.17), (0.50, 0.02), (0.0, 0.0)]
    return group([lathe(profile, (0, 0, 0), mat)], at, scale=scale)


def tank(at=(0, 0, 0), turn=0.0, hull="olive", mark="yellow", scale=1.0):
    """A sloped medium tank of no exact type; the front looks along -Y."""
    parts = []
    side = [(-1.15, 0.30), (-0.95, 0.12), (0.95, 0.12), (1.15, 0.32), (0.98, 0.62), (-0.55, 0.64)]
    body = plate([(-a, b) for a, b in side][::-1], 0.86, (0, 0, 0), hull, (90, 0, 90), 0.03)
    parts.append(body)
    for way in (-1, 1):
        track = [(-1.05, 0.10), (-0.85, -0.06), (0.85, -0.06), (1.05, 0.10), (1.08, 0.30), (0.95, 0.42), (-0.95, 0.42), (-1.08, 0.30)]
        parts.append(plate(track, 0.30, (way * 0.60, 0, 0), "rubber", (90, 0, 90), 0.03))
        for wheel in range(5):
            parts.append(rod(0.165, 0.34, (way * 0.60, -0.76 + 0.38 * wheel, 0.15), hull, (0, 90, 0), 0.02))
        parts.append(box((0.34, 2.05, 0.05), (way * 0.60, 0.0, 0.47), hull, bevel=0.02))
    parts.append(lathe([(0.0, 0.42), (0.30, 0.42), (0.42, 0.34), (0.55, 0.05), (0.52, 0.0), (0.0, 0.0)], (0, -0.12, 0.62), hull))
    parts.append(rod(0.16, 0.05, (0.08, 0.02, 1.06), hull, bevel=0.015))
    parts.append(rod(0.075, 0.85, (0, -0.95, 0.84), hull, (90, 0, 0)))
    parts.append(rod(0.11, 0.18, (0, -1.38, 0.84), hull, (90, 0, 0), 0.02))
    if mark:
        parts.append(plate(star(0.30), 0.05, (0.50, -0.10, 0.84), mark, (62, 0, 90), 0.008))
        parts.append(plate(star(0.30), 0.05, (-0.50, -0.10, 0.84), mark, (62, 0, -90), 0.008))
    return group(parts, at, (0, 0, turn), scale)
