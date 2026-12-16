"""Blender (4.0, background) builder for the Rifle-Grenade Gunner's sandbag ring (FieldKit_RifleGrenadeGunner.md).

Models a filled sandbag: a pillow with a flattened bottom, a flat sewn seam at one end, a gathered and tied neck with a
small tuft at the other, and cloth wrinkles. In the middle stands an opened round hatch (coaming, dark hole, hinge,
lid with bolts and an ivory inner face, colours in vertex colour, its own material slot) that the rifleman rises from. Three seeded variants are stacked in three layers that step inward as they
rise (7, 7 and 6 bags), then decimated and exported as one FBX with one UV set: each bag maps the 0-1 burlap tile
round its body (u along the bag, v round it).
  blender.exe -b --python build_sandbag_ring.py -- <out.fbx>
Units: metres in Blender, so the FBX arrives in Unreal in centimetres at scale 1. The ring's base is at z 0, centred on
the origin.
"""
import math
import random
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector, noise

OUT = sys.argv[sys.argv.index("--") + 1] if "--" in sys.argv else "C:/temp/sandbag_ring.fbx"
LENGTH, WIDTH, HEIGHT = 0.56, 0.30, 0.21
# (bag count, centre radius, base height, yaw offset degrees, inward tilt degrees)
LAYERS = [(7, 0.54, 0.0, 0.0, 0.0), (7, 0.52, 0.115, 360 / 14, 4.0), (6, 0.50, 0.23, 9.0, 8.0)]
DECIMATE_RATIO = 0.3  # owner 2026-12-16: keep the ring near 3,500 triangles


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def make_bag(seed):
    rng = random.Random(seed)
    mesh = bpy.data.meshes.new(f"Bag{seed}")
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    # More loops along the bag so the neck and seam can be shaped.
    bmesh.ops.subdivide_edges(bm, edges=[e for e in bm.edges if abs((e.verts[0].co - e.verts[1].co).x) > 0.5],
                              cuts=3, use_grid_fill=True)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(f"Bag{seed}", mesh)
    bpy.context.collection.objects.link(obj)
    obj.scale = (LENGTH, WIDTH, HEIGHT)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.transform_apply(scale=True)
    subsurf = obj.modifiers.new("Subsurf", "SUBSURF")
    subsurf.levels = 2
    bpy.ops.object.modifier_apply(modifier=subsurf.name)
    shape_bag(obj, rng)
    set_uvs(obj)
    decimate = obj.modifiers.new("Decimate", "DECIMATE")
    decimate.ratio = DECIMATE_RATIO
    bpy.ops.object.modifier_apply(modifier=decimate.name)
    bpy.ops.object.shade_smooth()
    obj.select_set(False)
    return obj


def shape_bag(obj, rng):
    half = LENGTH / 2
    offset = Vector((rng.uniform(0, 100), rng.uniform(0, 100), rng.uniform(0, 100)))
    neck_twist = rng.uniform(0, math.tau)
    for vertex in obj.data.vertices:
        co = vertex.co.copy()
        t = co.x / half  # -1 seam end .. +1 tied end
        y, z = co.y, co.z
        # Filled cloth: flat underside, domed top that sags a little in the middle.
        if z < 0:
            z *= 0.45
        else:
            z *= 1.0 - 0.08 * (1 - t * t)
        if t < -0.82:
            # Sewn end: pressed flat into a seam that sticks out a little.
            f = (-t - 0.82) / 0.18
            z *= 1 - 0.85 * f
            y *= 1 + 0.08 * f
            co.x -= 0.02 * f
        elif t > 0.7:
            # Tied end: gathered into a neck, then a short tuft past the tie.
            f = (t - 0.7) / 0.3
            neck = 1 - 0.78 * math.sin(min(f, 0.75) / 0.75 * math.pi / 2)
            if f > 0.75:
                neck = 0.22 + 0.5 * (f - 0.75) / 0.25
            angle = math.atan2(z, y)
            crease = 1 + 0.12 * f * math.sin(angle * 7 + neck_twist)
            y *= neck * crease
            z = z * neck * crease + 0.02 * f
            co.x += 0.03 * f
        # Wrinkles and lumps of the fill.
        n = noise.noise(co * 9 + offset)
        lump = noise.noise(co * 3 + offset * 2)
        scale = 1 + 0.035 * n + 0.05 * lump
        vertex.co = Vector((co.x, y * scale, z * scale))


def set_uvs(obj):
    mesh = obj.data
    uv = mesh.uv_layers.new(name="UVMap")
    half = LENGTH / 2
    for poly in mesh.polygons:
        coords = []
        for loop_index in poly.loop_indices:
            co = mesh.vertices[mesh.loops[loop_index].vertex_index].co
            u = co.x / LENGTH + 0.5
            v = (math.atan2(co.z, co.y) / math.tau) % 1.0
            coords.append([u, v])
        # Faces across the seam under the bag wrap; keep them continuous.
        vs = [c[1] for c in coords]
        if max(vs) - min(vs) > 0.5:
            for c in coords:
                if c[1] < 0.5:
                    c[1] += 1.0
        for loop_index, (u, v) in zip(poly.loop_indices, coords):
            uv.data[loop_index].uv = (u, v)


def build_ring(variants):
    rng = random.Random(16)
    parts = []
    for count, radius, base, yaw_offset, tilt in LAYERS:
        for index in range(count):
            source = rng.choice(variants)
            angle = math.radians(yaw_offset + 360.0 * index / count + rng.uniform(-3, 3))
            bag = source.copy()
            bag.data = source.data.copy()
            bpy.context.collection.objects.link(bag)
            yaw = angle + math.pi / 2 + math.radians(rng.uniform(-4, 4))
            flip = math.pi if rng.random() < 0.5 else 0.0
            # Bag long axis along the ring; the upper layers lean in like a real stacked ring.
            rotation = (Matrix.Rotation(yaw, 4, "Z") @ Matrix.Rotation(math.radians(-tilt), 4, "X")
                        @ Matrix.Rotation(flip, 4, "Z")
                        @ Matrix.Rotation(math.radians(rng.uniform(-3, 3)), 4, "X")
                        @ Matrix.Rotation(math.radians(rng.uniform(-2, 2)), 4, "Y"))
            squash = rng.uniform(0.92, 1.05)
            location = Vector((radius * math.cos(angle), radius * math.sin(angle), base + HEIGHT * 0.45 * squash))
            bag.matrix_world = Matrix.Translation(location) @ rotation @ Matrix.Diagonal(
                (rng.uniform(0.95, 1.05), rng.uniform(0.95, 1.05), squash, 1.0))
            parts.append(bag)
    for variant in variants:
        bpy.data.objects.remove(variant)
    bpy.ops.object.select_all(action="DESELECT")
    for part in parts:
        part.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    ring = bpy.context.view_layer.objects.active
    ring.name = "SM_RifleGrenadeGunner_Sandbags"
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    lowest = min(v.co.z for v in ring.data.vertices)
    for vertex in ring.data.vertices:
        vertex.co.z -= lowest
    material = bpy.data.materials.new("M_RifleGrenadeGunner_Sandbags")
    ring.data.materials.append(material)
    return ring


# The opened hatch the rifleman climbs out of (owner 2026-12-16), in the ring's middle; the deck is about DECK_Z above
# the ring's base. Hinge at the rear (-X); the lid stands open, leaning back against the top bags.
DECK_Z = 0.06
OPENING_RADIUS = 0.27
COAMING_RADIUS = 0.32
COAMING_TOP = DECK_Z + 0.08
LID_RADIUS = 0.30
LID_OPEN_DEGREES = 103.0
PAINT = (0.065, 0.065, 0.05)      # weathered field-grey steel (vertex colour, linear)
IVORY = (0.20, 0.18, 0.13)       # lid inner face, as German hatches were painted inside
DARK = (0.012, 0.011, 0.010)     # the hole under him
METAL = (0.035, 0.035, 0.032)     # hinge, handle and bolts


def add_part(parts, maker, colour, matrix=Matrix.Identity(4)):
    mesh = bpy.data.meshes.new("HatchPart")
    bm = bmesh.new()
    maker(bm)
    bmesh.ops.transform(bm, matrix=matrix, verts=bm.verts)
    bm.to_mesh(mesh)
    bm.free()
    attribute = mesh.color_attributes.new("Col", "FLOAT_COLOR", "CORNER")
    for item in attribute.data:
        item.color = (*colour, 1.0)
    obj = bpy.data.objects.new("HatchPart", mesh)
    bpy.context.collection.objects.link(obj)
    parts.append(obj)
    return obj


def cylinder(radius, depth, segments=18, radius_top=None):
    return lambda bm: bmesh.ops.create_cone(bm, cap_ends=True, segments=segments, radius1=radius,
                                            radius2=radius if radius_top is None else radius_top, depth=depth)


def tube(outer, inner, depth, segments=20):
    def make(bm):
        bmesh.ops.create_circle(bm, cap_ends=False, segments=segments, radius=outer)
        bmesh.ops.create_circle(bm, cap_ends=False, segments=segments, radius=inner)
        rings = [v for v in bm.verts]
        outer_ring, inner_ring = rings[:segments], rings[segments:]
        for verts in (outer_ring, inner_ring):
            for v in verts:
                v.co.z = -depth / 2
        top_outer = [bm.verts.new((v.co.x, v.co.y, depth / 2)) for v in outer_ring]
        top_inner = [bm.verts.new((v.co.x, v.co.y, depth / 2)) for v in inner_ring]
        for i in range(segments):
            j = (i + 1) % segments
            bm.faces.new((outer_ring[i], outer_ring[j], top_outer[j], top_outer[i]))
            bm.faces.new((inner_ring[j], inner_ring[i], top_inner[i], top_inner[j]))
            bm.faces.new((top_outer[i], top_outer[j], top_inner[j], top_inner[i]))
            bm.faces.new((outer_ring[j], outer_ring[i], inner_ring[i], inner_ring[j]))
    return make


def build_hatch():
    parts = []
    T = Matrix.Translation
    # Coaming: the raised ring round the opening, from below the deck to 8 cm above it, with a lip on top.
    coaming_depth = COAMING_TOP
    add_part(parts, tube(COAMING_RADIUS, OPENING_RADIUS, coaming_depth), PAINT, T((0, 0, coaming_depth / 2)))
    add_part(parts, tube(COAMING_RADIUS + 0.02, OPENING_RADIUS, 0.02), PAINT, T((0, 0, COAMING_TOP - 0.01)))
    # The dark hole: just under the lip, so his legs vanish into it.
    add_part(parts, cylinder(OPENING_RADIUS, 0.01, 20), DARK, T((0, 0, COAMING_TOP - 0.035)))
    # Hinge block at the rear of the coaming.
    hinge = Vector((-COAMING_RADIUS - 0.01, 0, COAMING_TOP + 0.015))
    add_part(parts, cylinder(0.025, 0.22, 12), METAL, T(hinge) @ Matrix.Rotation(math.pi / 2, 4, "X"))
    for side in (-1, 1):
        add_part(parts, lambda bm: bmesh.ops.create_cube(bm, size=1.0), PAINT,
                 T(hinge + Vector((0.035, side * 0.08, -0.01))) @ Matrix.Diagonal((0.07, 0.04, 0.03, 1)))
    # The lid, built closed (lying on the coaming, its rear edge at the hinge) then swung open about the hinge.
    open_lid = (T(hinge) @ Matrix.Rotation(math.radians(-LID_OPEN_DEGREES), 4, "Y") @ T(-hinge))
    lid_centre = Vector((hinge.x + LID_RADIUS + 0.01, 0, COAMING_TOP + 0.03))
    add_part(parts, cylinder(LID_RADIUS, 0.03, 20), PAINT, open_lid @ T(lid_centre))
    # Raised outer rim and a centre boss on the outer (top, when closed) face.
    add_part(parts, tube(LID_RADIUS, LID_RADIUS - 0.03, 0.02), PAINT, open_lid @ T(lid_centre + Vector((0, 0, 0.022))))
    add_part(parts, cylinder(0.07, 0.025, 16, 0.05), PAINT, open_lid @ T(lid_centre + Vector((0, 0, 0.025))))
    for index in range(6):
        angle = math.tau * index / 6
        bolt = lid_centre + Vector((0.2 * math.cos(angle), 0.2 * math.sin(angle), 0.02))
        add_part(parts, cylinder(0.012, 0.015, 6), METAL, open_lid @ T(bolt))
    # Ivory inner face, and the grab handle on it.
    add_part(parts, cylinder(LID_RADIUS - 0.03, 0.004, 20), IVORY, open_lid @ T(lid_centre - Vector((0, 0, 0.017))))
    for side in (-1, 1):
        add_part(parts, cylinder(0.01, 0.05, 8), METAL, open_lid @ T(lid_centre + Vector((0, side * 0.08, -0.04))))
    add_part(parts, cylinder(0.01, 0.17, 8), METAL,
             open_lid @ T(lid_centre + Vector((0, 0, -0.065))) @ Matrix.Rotation(math.pi / 2, 4, "X"))
    bpy.ops.object.select_all(action="DESELECT")
    for part in parts:
        part.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    hatch = bpy.context.view_layer.objects.active
    hatch.name = "Hatch"
    hatch.data.materials.append(bpy.data.materials.new("M_RifleGrenadeGunner_Hatch"))
    # Flat shading for the steel, smooth would smear the hard edges.
    for poly in hatch.data.polygons:
        poly.use_smooth = False
    hatch.data.uv_layers.new(name="UVMap")
    return hatch


def main():
    clear_scene()
    variants = [make_bag(seed) for seed in (1, 2, 3)]
    ring = build_ring(variants)
    # Sandbags get white vertex colour so a shared colour attribute does not darken them.
    colours = ring.data.color_attributes.new("Col", "FLOAT_COLOR", "CORNER")
    for item in colours.data:
        item.color = (1, 1, 1, 1)
    hatch = build_hatch()
    bpy.ops.object.select_all(action="DESELECT")
    ring.select_set(True)
    hatch.select_set(True)
    bpy.context.view_layer.objects.active = ring
    bpy.ops.object.join()
    ring = bpy.context.view_layer.objects.active
    triangles = sum(len(p.vertices) - 2 for p in ring.data.polygons)
    dims = ring.dimensions
    print(f"SANDBAG_RING triangles {triangles} size {dims.x:.3f} x {dims.y:.3f} x {dims.z:.3f} m")
    bpy.ops.export_scene.fbx(filepath=OUT, use_selection=True, apply_unit_scale=True, apply_scale_options="FBX_SCALE_UNITS",
                             axis_forward="-Y", axis_up="Z", mesh_smooth_type="FACE", use_tspace=True, colors_type="LINEAR",
                             bake_space_transform=True, add_leaf_bones=False)
    bpy.ops.wm.save_as_mainfile(filepath=OUT.replace(".fbx", ".blend"))
    print("SANDBAG_RING exported", OUT)


main()
