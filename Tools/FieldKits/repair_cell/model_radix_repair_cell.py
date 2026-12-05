"""Builds the Radixite Repair Cell field-kit mesh (Docs/Units/FieldKit_RadixRepairCell.md) and exports it as FBX.

A low cell for engine decks: a steel mounting plate with bolts, a radixite glass core lying fore-aft in steel end caps
and clamp rings, a steel cage over it, a terminal box at the front end and two armoured conduits that run down to the
plate's front edge (toward the turret). Origin: plate bottom centre; +X = vehicle front; meters (UE imports as cm).
Material slots: 0 "Steel" (plate, cage, caps, conduits), 1 "RadixGlass" (core).

  D:/Blender/BlenderSoftware/4.0/blender.exe -b --factory-startup --python model_radix_repair_cell.py -- <out.fbx> [<out.blend>]
"""
import math
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

CORE_RADIUS = 0.074
CORE_LENGTH = 0.27
CAP_RADIUS = 0.088
CAP_LENGTH = 0.032
RING_RADIUS = 0.081
RING_LENGTH = 0.012
CAGE_BAR = 0.014
CAGE_HALF_X = CORE_LENGTH / 2 + CAP_LENGTH + 0.012
CAGE_HALF_Y = CAP_RADIUS + 0.020
BOX = (0.050, 0.120, 0.085)          # terminal box at the front end
CONDUIT_RADIUS = 0.010
# The plate runs from behind the cage to past the terminal box, where the conduits drop into a deck feed-through.
PLATE_BACK = -CAGE_HALF_X - 0.035
PLATE_FRONT = CAGE_HALF_X + BOX[0] + 0.075
PLATE = (PLATE_FRONT - PLATE_BACK, 2 * CAGE_HALF_Y + 0.05, 0.018)  # length, width, thickness
PLATE_CENTER_X = (PLATE_FRONT + PLATE_BACK) / 2
CORE_Z = PLATE[2] + 0.030 + CORE_RADIUS  # cradle gap below the core
CAGE_TOP = CORE_Z + CAP_RADIUS + 0.016
FEED_X = PLATE_FRONT - 0.032


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def new_material(name, color, emission=None):
    material = bpy.data.materials.new(name)
    material.use_nodes = True
    shader = material.node_tree.nodes["Principled BSDF"]
    shader.inputs["Base Color"].default_value = (*color, 1.0)
    shader.inputs["Metallic"].default_value = 0.0 if emission else 0.8
    shader.inputs["Roughness"].default_value = 0.15 if emission else 0.55
    if emission:
        shader.inputs["Emission Color"].default_value = (*emission, 1.0)
        shader.inputs["Emission Strength"].default_value = 6.0
    return material


def mesh_object(name, build, material_index=0):
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    build(bm)
    for face in bm.faces:
        face.material_index = material_index
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    return obj


def box(bm, center, size):
    matrix = Matrix.Translation(Vector(center)) @ Matrix.Diagonal((*size, 1.0))
    bmesh.ops.create_cube(bm, size=1.0, matrix=matrix)


def cylinder_x(bm, center, radius, length, segments=24):
    """Cylinder along X."""
    matrix = Matrix.Translation(Vector(center)) @ Matrix.Rotation(math.radians(90), 4, "Y")
    bmesh.ops.create_cone(bm, cap_ends=True, segments=segments, radius1=radius, radius2=radius, depth=length,
                          matrix=matrix)


def cylinder_z(bm, center, radius, length, segments=8):
    bmesh.ops.create_cone(bm, cap_ends=True, segments=segments, radius1=radius, radius2=radius, depth=length,
                          matrix=Matrix.Translation(Vector(center)))


def build_plate(bm):
    box(bm, (PLATE_CENTER_X, 0, PLATE[2] / 2), PLATE)
    # Deck feed-through flange the conduits drop into.
    cylinder_z(bm, (FEED_X, 0, PLATE[2] + 0.008), 0.040, 0.016, segments=16)
    # Bolt heads at the corners and mid sides.
    for x in (PLATE_BACK + 0.03, PLATE_CENTER_X - 0.04, PLATE_FRONT - 0.075):
        for y in (-PLATE[1] / 2 + 0.028, PLATE[1] / 2 - 0.028):
            cylinder_z(bm, (x, y, PLATE[2] + 0.005), 0.011, 0.010, segments=6)
    # Two cradle saddles under the core.
    for x in (-CORE_LENGTH / 2 + 0.03, CORE_LENGTH / 2 - 0.03):
        box(bm, (x, 0, PLATE[2] + 0.024), (0.030, 0.16, 0.048))


def build_core_steel(bm):
    for sign in (-1, 1):
        cylinder_x(bm, (sign * (CORE_LENGTH / 2 + CAP_LENGTH / 2), 0, CORE_Z), CAP_RADIUS, CAP_LENGTH, segments=24)
        # Cap boss.
        cylinder_x(bm, (sign * (CORE_LENGTH / 2 + CAP_LENGTH + 0.008), 0, CORE_Z), 0.045, 0.016, segments=10)
    for x in (-CORE_LENGTH / 4, CORE_LENGTH / 4):
        cylinder_x(bm, (x, 0, CORE_Z), RING_RADIUS, RING_LENGTH, segments=24)


def build_core_glass(bm):
    cylinder_x(bm, (0, 0, CORE_Z), CORE_RADIUS, CORE_LENGTH, segments=24)


def build_cage(bm):
    half_bar = CAGE_BAR / 2
    bottom = PLATE[2]
    post_height = CAGE_TOP - bottom
    for x in (-CAGE_HALF_X, CAGE_HALF_X):
        for y in (-CAGE_HALF_Y, CAGE_HALF_Y):
            box(bm, (x, y, bottom + post_height / 2), (CAGE_BAR, CAGE_BAR, post_height))
    # Top rails along X and across.
    for y in (-CAGE_HALF_Y, CAGE_HALF_Y):
        box(bm, (0, y, CAGE_TOP - half_bar), (2 * CAGE_HALF_X + CAGE_BAR, CAGE_BAR, CAGE_BAR))
    for x in (-CAGE_HALF_X, CAGE_HALF_X):
        box(bm, (x, 0, CAGE_TOP - half_bar), (CAGE_BAR, 2 * CAGE_HALF_Y + CAGE_BAR, CAGE_BAR))
    # Guard bars over the glass (open between them so the core shows from above and from the sides).
    for x in (-CORE_LENGTH / 4, CORE_LENGTH / 4):
        box(bm, (x, 0, CAGE_TOP - half_bar), (CAGE_BAR * 1.2, 2 * CAGE_HALF_Y, CAGE_BAR))
        for y in (-CAGE_HALF_Y, CAGE_HALF_Y):
            box(bm, (x, y, bottom + post_height / 2), (CAGE_BAR * 1.2, CAGE_BAR * 0.8, post_height))
    # Mid-height side rails.
    for y in (-CAGE_HALF_Y, CAGE_HALF_Y):
        box(bm, (0, y, CORE_Z - 0.035), (2 * CAGE_HALF_X, CAGE_BAR * 0.8, CAGE_BAR * 0.8))
    # Lifting handle on top.
    box(bm, (0, 0, CAGE_TOP + 0.022), (0.11, 0.012, 0.012))
    for x in (-0.05, 0.05):
        box(bm, (x, 0, CAGE_TOP + 0.010), (0.012, 0.012, 0.026))


def build_terminal_box(bm):
    x = CAGE_HALF_X + CAGE_BAR / 2 + BOX[0] / 2
    box(bm, (x, 0, PLATE[2] + BOX[2] / 2), BOX)
    # Lid lip and two cable glands on the front face.
    box(bm, (x, 0, PLATE[2] + BOX[2] + 0.006), (BOX[0] + 0.010, BOX[1] + 0.010, 0.012))
    for y in (-0.032, 0.032):
        cylinder_x(bm, (x + BOX[0] / 2 + 0.010, y, PLATE[2] + 0.050), 0.016, 0.020, segments=10)


def conduit(name, points):
    curve = bpy.data.curves.new(name, "CURVE")
    curve.dimensions = "3D"
    curve.bevel_depth = CONDUIT_RADIUS
    curve.bevel_resolution = 2
    curve.resolution_u = 6
    spline = curve.splines.new("BEZIER")
    spline.bezier_points.add(len(points) - 1)
    for bezier_point, point in zip(spline.bezier_points, points):
        bezier_point.co = Vector(point)
        bezier_point.handle_left_type = "AUTO"
        bezier_point.handle_right_type = "AUTO"
    obj = bpy.data.objects.new(name, curve)
    bpy.context.collection.objects.link(obj)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.convert(target="MESH")
    obj.select_set(False)
    return obj


def build_conduits():
    gland_x = CAGE_HALF_X + CAGE_BAR / 2 + BOX[0] + 0.020
    objects = []
    for index, y in enumerate((-0.032, 0.032)):
        objects.append(conduit(f"Conduit{index}", [
            (gland_x - 0.004, y, PLATE[2] + 0.050),
            (FEED_X - 0.004, y * 0.55, PLATE[2] + 0.040),
            (FEED_X, y * 0.3, PLATE[2] + 0.012),
        ]))
    return objects


def bevel(obj, width):
    modifier = obj.modifiers.new("Bevel", "BEVEL")
    modifier.width = width
    modifier.segments = 1
    modifier.limit_method = "ANGLE"
    modifier.angle_limit = math.radians(40)


def main(arguments):
    out_fbx = arguments[0]
    out_blend = arguments[1] if len(arguments) > 1 else None
    clear_scene()
    steel = new_material("Steel", (0.18, 0.19, 0.18))
    glass = new_material("RadixGlass", (0.15, 0.9, 0.35), emission=(0.2, 1.0, 0.4))

    parts = [
        mesh_object("Plate", build_plate),
        mesh_object("CoreSteel", build_core_steel),
        mesh_object("Cage", build_cage),
        mesh_object("TerminalBox", build_terminal_box),
        mesh_object("CoreGlass", build_core_glass, material_index=1),
    ]
    for part in parts[:4]:
        bevel(part, 0.003)
    parts += build_conduits()
    for part in parts:
        part.data.materials.clear()
        part.data.materials.append(steel)
        part.data.materials.append(glass)
        for polygon in part.data.polygons:
            polygon.material_index = 1 if part.name == "CoreGlass" else 0
        part.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    for part in parts:
        bpy.context.view_layer.objects.active = part
        for modifier in list(part.modifiers):
            bpy.ops.object.modifier_apply(modifier=modifier.name)
    for part in parts:
        part.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    cell = bpy.context.view_layer.objects.active
    cell.name = "SM_FieldKit_RadixRepairCell"
    # Origin at the plate's bottom centre.
    for vertex in cell.data.vertices:
        vertex.co.x -= PLATE_CENTER_X
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.normals_make_consistent(inside=False)
    bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=0.02)
    bpy.ops.object.mode_set(mode="OBJECT")
    bpy.ops.object.shade_smooth()
    cell.data.use_auto_smooth = True
    cell.data.auto_smooth_angle = math.radians(35)

    tris = sum(len(polygon.vertices) - 2 for polygon in cell.data.polygons)
    low = Vector((min(v.co.x for v in cell.data.vertices), min(v.co.y for v in cell.data.vertices),
                  min(v.co.z for v in cell.data.vertices)))
    high = Vector((max(v.co.x for v in cell.data.vertices), max(v.co.y for v in cell.data.vertices),
                   max(v.co.z for v in cell.data.vertices)))
    print(f"REPAIR_CELL_MODEL tris={tris} min={tuple(round(c, 4) for c in low)} max={tuple(round(c, 4) for c in high)}")
    if out_blend:
        bpy.ops.wm.save_as_mainfile(filepath=out_blend)
    bpy.ops.export_scene.fbx(filepath=out_fbx, use_selection=True, apply_unit_scale=True, apply_scale_options="FBX_SCALE_ALL",
                             mesh_smooth_type="FACE", add_leaf_bones=False, bake_space_transform=False,
                             object_types={"MESH"})
    print(f"REPAIR_CELL_MODEL exported {out_fbx}")


main(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else [])
