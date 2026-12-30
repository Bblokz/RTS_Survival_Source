"""Shared render kit for the Purple Death faction sketches (Blender 4.0, Cycles on the processor, metres, Z up).

A sketch script:

    import sys; sys.path.insert(0, r"D:\\UE5Projects\\RTS_Survival\\Saved\\PurpleFaction\\concepts")
    from kit import *

    def build():                     # make ONE unit around the origin, facing +X
        b = L.Body((-4, -4, -0.3), (4, 4, 4), 0.06)       # organism_lib sculpting grid (smooth, fused flesh)
        b.ellipsoid((0, 0, 1), (1.5, 1.0, 0.8))
        b.tube([(0, 0, 1), (2, 0, 0)], [0.5, 0.08], k=0.3)
        b.mould(0.08, L.Noise(3, 1.2))
        sculpt("body", b, flesh())

    sketch(r"...\\out.png", build, size=5)   # size = rough largest dimension of the unit in metres

It renders the game camera (large) with a closer three-quarter view as an inset.
Run: blender.exe --background -t 3 --python my_sketch.py
"""
import math
import os
import random
import subprocess
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector

ENV = r"D:\Blender\BlenderProjects\BlenderTanks\CustomMapItems\Environment"
sys.path.insert(0, os.path.join(ENV, "ParisOrganisms"))
import organism_lib as L  # noqa: E402

MAGICK = r"C:\Program Files\ImageMagick-7.1.2-Q16-HDRI\magick.exe"


# ------------------------------------------------------------------ materials
def plain(colour, rough=0.8, metal=0.0, name="Plain"):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    s = m.node_tree.nodes["Principled BSDF"]
    s.inputs["Base Color"].default_value = (*colour, 1)
    s.inputs["Roughness"].default_value = rough
    s.inputs["Metallic"].default_value = metal
    return m


def flesh(tone=(0.026, 0.010, 0.026), ridge=(0.075, 0.016, 0.075), rough=0.3, bump=0.35, scale=2.2, name="Flesh"):
    """Plum-black wet skin with raised vein lines. No glow."""
    m = plain(tone, rough, 0.15, name)
    t = m.node_tree
    s = t.nodes["Principled BSDF"]
    where = t.nodes.new("ShaderNodeNewGeometry")
    warp = t.nodes.new("ShaderNodeTexNoise")
    warp.inputs["Scale"].default_value = scale * 0.6
    add = t.nodes.new("ShaderNodeVectorMath")
    t.links.new(where.outputs["Position"], warp.inputs["Vector"])
    t.links.new(where.outputs["Position"], add.inputs[0])
    t.links.new(warp.outputs["Color"], add.inputs[1])
    cells = t.nodes.new("ShaderNodeTexVoronoi")
    cells.feature = "DISTANCE_TO_EDGE"
    cells.inputs["Scale"].default_value = scale
    t.links.new(add.outputs[0], cells.inputs["Vector"])
    vein = t.nodes.new("ShaderNodeMapRange")
    vein.inputs[1].default_value, vein.inputs[2].default_value = 0.0, 0.12
    vein.inputs[3].default_value, vein.inputs[4].default_value = 1.0, 0.0
    t.links.new(cells.outputs["Distance"], vein.inputs[0])
    mix = t.nodes.new("ShaderNodeMix")
    mix.data_type = "RGBA"
    mix.inputs[6].default_value = (*tone, 1)
    mix.inputs[7].default_value = (*ridge, 1)
    t.links.new(vein.outputs[0], mix.inputs[0])
    t.links.new(mix.outputs[2], s.inputs["Base Color"])
    b = t.nodes.new("ShaderNodeBump")
    b.inputs["Strength"].default_value, b.inputs["Distance"].default_value = bump, 0.08
    t.links.new(vein.outputs[0], b.inputs["Height"])
    t.links.new(b.outputs[0], s.inputs["Normal"])
    return m


def bone():
    return plain((0.22, 0.18, 0.14), 0.45, 0.0, "Bone")


def steel(colour=(0.09, 0.095, 0.075)):
    return plain(colour, 0.55, 0.6, "Steel")


def tear():
    """The only thing that may glow: the faint star-shaped 'shoot here' wound."""
    m = plain((0.05, 0.005, 0.07), 0.3, 0.0, "Tear")
    s = m.node_tree.nodes["Principled BSDF"]
    s.inputs["Emission Color"].default_value = (0.42, 0.05, 0.55, 1)
    s.inputs["Emission Strength"].default_value = 0.9
    return m


# ------------------------------------------------------------------ geometry
def assign(obj, mat):
    obj.data.materials.clear()
    obj.data.materials.append(mat)
    return obj


def sculpt(name, body, mat):
    body.flush_vessels()
    points, quads = body.mesh()
    return assign(L.new_object(name, points, quads), mat)


def solid(kind, at, size, mat, rot=(0, 0, 0)):
    """kind: box, cyl, ball, cone. size = full extents (x, y, z). rot in degrees."""
    if kind == "box":
        bpy.ops.mesh.primitive_cube_add(size=1, location=at)
    elif kind == "cyl":
        bpy.ops.mesh.primitive_cylinder_add(radius=0.5, depth=1, location=at, vertices=24)
    elif kind == "cone":
        bpy.ops.mesh.primitive_cone_add(radius1=0.5, depth=1, location=at, vertices=16)
    else:
        bpy.ops.mesh.primitive_ico_sphere_add(radius=0.5, subdivisions=3, location=at)
    o = bpy.context.object
    o.scale = size
    o.rotation_euler = [math.radians(v) for v in rot]
    return assign(o, mat)


def strand(points, radii, mat, name="Strand"):
    """Cheap tapering tube through points (tendrils, legs, roots)."""
    curve = bpy.data.curves.new(name, "CURVE")
    curve.dimensions, curve.bevel_depth, curve.bevel_resolution, curve.use_fill_caps = "3D", 1.0, 3, True
    spline = curve.splines.new("BEZIER")
    spline.bezier_points.add(len(points) - 1)
    for p, at, r in zip(spline.bezier_points, points, radii):
        p.co, p.radius = at, r
        p.handle_left_type = p.handle_right_type = "AUTO"
    o = bpy.data.objects.new(name, curve)
    bpy.context.collection.objects.link(o)
    o.data.materials.append(mat)
    return o


def swarm(count, shape, sizes=(0.03, 0.09), mat=None, seed=1, stretch=(1.6, 0.7, 0.7)):
    """Many small instanced motes. shape(rng) returns one (x, y, z) position."""
    rng = random.Random(seed)
    mat = mat or flesh(rough=0.35, bump=0.0, name="Mote")
    bpy.ops.mesh.primitive_ico_sphere_add(radius=1, subdivisions=1)
    base = bpy.context.object
    mesh = base.data
    mesh.materials.append(mat)
    bpy.data.objects.remove(base)
    for _ in range(count):
        o = bpy.data.objects.new("Mote", mesh)
        s = rng.uniform(*sizes)
        o.location = shape(rng)
        o.scale = [s * v for v in stretch]
        o.rotation_euler = (rng.uniform(0, 6.3), rng.uniform(0, 6.3), rng.uniform(0, 6.3))
        bpy.context.collection.objects.link(o)


def haze(at, size, density=0.6, colour=(0.10, 0.015, 0.13), noise=1.2, seed=0.0):
    """A soft volume puff (ellipsoid with noisy density). Use a few, not dozens: volumes are slow on the processor."""
    o = solid("ball", at, size, plain((0, 0, 0), name="HazeHolder"))
    m = bpy.data.materials.new("Haze")
    m.use_nodes = True
    t = m.node_tree
    t.nodes.remove(t.nodes["Principled BSDF"])
    vol = t.nodes.new("ShaderNodeVolumePrincipled")
    vol.inputs["Color"].default_value = (*colour, 1)
    where = t.nodes.new("ShaderNodeNewGeometry")
    offset = t.nodes.new("ShaderNodeVectorMath")
    offset.inputs[1].default_value = (seed, seed * 2, seed * 3)
    n = t.nodes.new("ShaderNodeTexNoise")
    n.inputs["Scale"].default_value, n.inputs["Detail"].default_value = noise, 4
    ramp = t.nodes.new("ShaderNodeMapRange")
    ramp.inputs[1].default_value, ramp.inputs[2].default_value = 0.45, 0.65
    ramp.inputs[4].default_value = density * 4
    t.links.new(where.outputs["Position"], offset.inputs[0])
    t.links.new(offset.outputs[0], n.inputs["Vector"])
    t.links.new(n.outputs[0], ramp.inputs[0])
    t.links.new(ramp.outputs[0], vol.inputs["Density"])
    t.links.new(vol.outputs[0], t.nodes["Material Output"].inputs["Volume"])
    return assign(o, m)


def load_blend(folder, name, at=(0, 0, 0), yaw=0.0, scale=1.0, mat=None):
    """Existing body as a kitbash part. folder: 'ParisOrganisms' or 'ParisDeathSpines'; name e.g. 'SM_PD_Tendril'."""
    with bpy.data.libraries.load(os.path.join(ENV, folder, "Work", name + ".blend")) as (src, dst):
        dst.objects = [name] if name in src.objects else list(src.objects)[:1]
    obj = dst.objects[0]
    bpy.context.collection.objects.link(obj)
    obj.matrix_world = (Matrix.Translation(at) @ Matrix.Rotation(math.radians(yaw), 4, "Z") @ Matrix.Scale(scale, 4))
    return assign(obj, mat or flesh())


# ------------------------------------------------------------------ scene and render
def _ground(cover):
    bpy.ops.mesh.primitive_plane_add(size=300, location=(0, 0, -0.02))
    plane = bpy.context.object
    m = plain((0.07, 0.06, 0.05), 0.9, name="Street")
    t = m.node_tree
    s = t.nodes["Principled BSDF"]
    where = t.nodes.new("ShaderNodeNewGeometry")
    brick = t.nodes.new("ShaderNodeTexBrick")
    brick.inputs["Scale"].default_value = 2.2
    brick.inputs["Color1"].default_value = (0.085, 0.072, 0.058, 1)
    brick.inputs["Color2"].default_value = (0.05, 0.043, 0.036, 1)
    brick.inputs["Mortar"].default_value = (0.028, 0.024, 0.02, 1)
    noise = t.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 0.2
    mix = t.nodes.new("ShaderNodeMix")
    mix.data_type, mix.blend_type = "RGBA", "OVERLAY"
    mix.inputs["Factor"].default_value = 0.8
    t.links.new(where.outputs["Position"], brick.inputs["Vector"])
    t.links.new(where.outputs["Position"], noise.inputs["Vector"])
    t.links.new(brick.outputs[0], mix.inputs[6])
    t.links.new(noise.outputs[0], mix.inputs[7])
    t.links.new(mix.outputs[2], s.inputs["Base Color"])
    assign(plane, m)
    if cover:
        bpy.ops.mesh.primitive_circle_add(radius=cover, vertices=96, fill_type="NGON", location=(0, 0, 0))
        patch = bpy.context.object
        for i, v in enumerate(patch.data.vertices):
            v.co *= 1 + 0.07 * math.sin(i * 0.33) + 0.04 * math.sin(i * 0.9)
        assign(patch, flesh(tone=(0.014, 0.007, 0.016), ridge=(0.032, 0.01, 0.036), rough=0.55, bump=0.5, scale=1.3,
                            name="Cover"))


def _scale_props(half):
    """A 6 x 3 m tank block and four 1.8 m men for scale, in front of the unit (towards -Y)."""
    olive = plain((0.13, 0.13, 0.10), 0.7, 0.2, "TankOlive")
    cloth = plain((0.17, 0.15, 0.11), 0.9, name="Cloth")
    x, y = -half - 4.2, -half * 0.3 - 1.0
    solid("box", (x, y, 1.0), (5.9, 2.9, 1.3), olive)
    for side in (-1.35, 1.35):
        solid("box", (x, y + side, 0.45), (6.1, 0.55, 0.9), plain((0.04, 0.038, 0.034), 0.8, name="Track"))
    solid("box", (x + 0.2, y, 2.05), (2.6, 2.0, 0.8), olive)
    solid("box", (x + 3.0, y, 2.1), (3.4, 0.16, 0.16), olive)
    for n in range(4):
        mx, my = half + 1.4 + n * 0.9, -half * 0.3 - 1.5 + 0.4 * (n % 2)
        solid("cyl", (mx, my, 0.75), (0.45, 0.35, 1.5), cloth)
        solid("ball", (mx, my, 1.65), (0.36, 0.36, 0.36), cloth)


def _camera(target, distance, pitch, yaw, lens):
    data = bpy.data.cameras.new("Camera")
    data.lens = lens
    cam = bpy.data.objects.new("Camera", data)
    bpy.context.collection.objects.link(cam)
    a, e = math.radians(yaw), math.radians(pitch)
    cam.location = Vector(target) + Vector((math.cos(a) * math.cos(e), math.sin(a) * math.cos(e), math.sin(e))) * distance
    cam.rotation_euler = (Vector(target) - cam.location).to_track_quat("-Z", "Y").to_euler()
    bpy.context.scene.camera = cam


def _render(path, w, h, samples):
    scene = bpy.context.scene
    scene.render.resolution_x, scene.render.resolution_y = w, h
    scene.cycles.samples = samples
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


def sketch(out, build, size=5.0, height=None, cover=None, props=True):
    """size: largest dimension of the unit (m). height: its height (m). cover: radius of growth under it (0 = none)."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    build()
    half = size / 2
    height = height if height is not None else size * 0.4
    _ground(half * 1.25 if cover is None else cover)
    if props:
        _scale_props(half)
    sun = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", "SUN"))
    sun.data.energy, sun.data.angle, sun.data.color = 3.4, 0.03, (1.0, 0.92, 0.82)
    sun.rotation_euler = (math.radians(46), 0, math.radians(35))
    bpy.context.collection.objects.link(sun)
    world = bpy.data.worlds.new("World")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.62, 0.72, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = 0.55
    scene.world = world
    scene.render.engine = "CYCLES"
    scene.cycles.device, scene.cycles.use_denoising = "CPU", True
    scene.cycles.volume_step_rate, scene.cycles.volume_max_steps = 2.0, 128
    scene.view_settings.view_transform = "Filmic"
    scene.view_settings.exposure = 0.25
    os.makedirs(os.path.dirname(out), exist_ok=True)
    main, inset = out + ".main.png", out + ".inset.png"
    wide = max(size * 3.6, 24)
    _camera((-0.5, -half * 0.2, height * 0.25), wide, 54, -90, 50)
    _render(main, 1280, 800, 32)
    _camera((0, 0, height * 0.45), max(size, height) * 2.4 + 2, 24, -52, 60)
    _render(inset, 520, 390, 32)
    subprocess.run([MAGICK, main, "(", inset, "-bordercolor", "#c9c2b4", "-border", "3", ")", "-gravity", "NorthEast",
                    "-geometry", "+10+10", "-composite", out], check=True)
    os.remove(main)
    os.remove(inset)
    print("SKETCH", out)
