"""Builds the stands of the trench positions (ARTSTrenchModification) and exports one FBX per stand.

  SM_TrenchPosition_GunPost       squared timber post with braces and a top plate at 93 cm (the MG 42's rig at two thirds), on a 16 cm duckboard for its gunner
  SM_TrenchPosition_GunPost_Sov   round log post with a log-slice top at 53 cm and stake braces (the DShK), on the same duckboard
  SM_TrenchPosition_Step          plank step of 120 cm, top at 12 cm: the Panzerschreck's own stand and its man stand on it
  SM_TrenchPosition_MortarBed     plank bed sunk into the floor, top at 2 cm: the 8 cm mortar's base plate
  SM_TrenchPosition_ScissorScope  wooden tripod with a steel scissor scope (Scherenfernrohr) looking over the rim at 165 cm

Origin: on the trench floor, on the trench centreline, where the post stands. +X is the way the position faces.
Units: centimetres (scene scale 0.01). Wood faces use the Soviet trench wood atlas (sov_trench_wood_regions.json),
slot SovTrench_Wood; steel parts use slot TrenchPosition_Steel. Heights match TrenchModificationTypes.cpp.

Run: blender.exe -b --python blender_generate_trench_positions.py
"""
import json
import math
import os
import random

import bmesh
import bpy
from mathutils import Vector

OUT_DIR = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/GerDefenses/TrenchPositions/Exports'
REGIONS_PATH = ('D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/SovietsStuff/FieldTrenches/Textures/'
                'sov_trench_wood_regions.json')
WOOD = 'SovTrench_Wood'
STEEL = 'TrenchPosition_Steel'
PLANK_STRIP_CM = 160.0
LOG_STRIP_CM = 300.0
GUN_POST_TOP = 93.0
GUN_POST_SOV_TOP = 53.0
# Where on the German post the braces end and its two steel straps sit, as parts of its height.
BRACE_TOP = 0.72
STRAP_LOW = 0.36
STRAP_HIGH = 0.79
# The duckboard the machine gunner stands on: it brings his hands up to the grips of a gun that clears the bags.
FIRE_STEP_TOP = 16.0
# Across the trench it reaches from wall to wall (the walls stand at 82.5 cm); along it, it stops short of the next
# cover sockets, so the soldiers beside the gun keep the floor.
FIRE_STEP_HALF_ACROSS = 78.0
FIRE_STEP_HALF_ALONG = 60.0
STEP_TOP = 12.0
# The Panzerschreck's man stands on its step, 30 cm in front of the stand, and turns with the tube.
STEP_HALF_SIZE = 60.0
MORTAR_BED_TOP = 2.0
SUNK = 12.0
RNG = random.Random(1942)

with open(REGIONS_PATH) as handle:
    REGIONS = {name: tuple(values) for name, values in json.load(handle).items()}
STEEL_UV = (0.0, 0.0, 1.0, 1.0)


class Stand:
    def __init__(self, name):
        self.name = name
        self.bm = bmesh.new()
        self.uv = self.bm.loops.layers.uv.new('UVMap')
        self.materials = [WOOD, STEEL]

    def polygon(self, points, material, uvs):
        verts = [self.bm.verts.new(point) for point in points]
        face = self.bm.faces.new(verts)
        face.material_index = self.materials.index(material)
        for loop, uv in zip(face.loops, uvs):
            loop[self.uv].uv = uv

    def window(self, prefix, count, length_cm, strip_cm):
        """A window of one grain strip whose v extent shows length_cm of wood."""
        u0, v0, u1, v1 = REGIONS['%s_%d' % (prefix, RNG.randrange(count))]
        extent = min(v1 - v0, (v1 - v0) * length_cm / strip_cm)
        start = RNG.uniform(v0, v1 - extent)
        return u0, start, u1, start + extent

    def box(self, start, end, width, depth, material=WOOD, roll=0.0):
        """A squared beam or plank from start to end; its grain runs along it."""
        start, end = Vector(start), Vector(end)
        axis = end - start
        length = axis.length
        axis.normalize()
        helper = Vector((0.0, 0.0, 1.0)) if abs(axis.z) < 0.9 else Vector((1.0, 0.0, 0.0))
        side_a = axis.cross(helper).normalized()
        side_b = axis.cross(side_a).normalized()
        if roll:
            side_a, side_b = (side_a * math.cos(roll) + side_b * math.sin(roll),
                              side_b * math.cos(roll) - side_a * math.sin(roll))
        corners = [side_a * (width * 0.5 * sa) + side_b * (depth * 0.5 * sb)
                   for sa, sb in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        ring0 = [start + corner for corner in corners]
        ring1 = [end + corner for corner in corners]
        centre = (start + end) * 0.5
        for k in range(4):
            k1 = (k + 1) % 4
            u0, v0, u1, v1 = (self.window('plank', 6, length, PLANK_STRIP_CM) if material == WOOD else STEEL_UV)
            quad = [ring0[k], ring0[k1], ring1[k1], ring1[k]]
            uvs = [(u0, v0), (u1, v0), (u1, v1), (u0, v1)]
            self._outward(quad, uvs, centre)
            self.polygon(quad, material, uvs)
        for ring, outward in ((ring0, -axis), (ring1, axis)):
            u0, v0, u1, v1 = REGIONS['end_%d' % RNG.randrange(4)] if material == WOOD else STEEL_UV
            points = list(ring)
            uvs = [(u0, v0), (u1, v0), (u1, v1), (u0, v1)]
            normal = (points[1] - points[0]).cross(points[2] - points[1])
            if normal.dot(outward) < 0.0:
                points.reverse()
                uvs.reverse()
            self.polygon(points, material, uvs)

    def prism(self, start, end, radius, sides=8, material=WOOD, radius_end=None):
        """Round wood or a steel tube from start to end."""
        start, end = Vector(start), Vector(end)
        axis = end - start
        length = axis.length
        axis.normalize()
        helper = Vector((0.0, 0.0, 1.0)) if abs(axis.z) < 0.9 else Vector((1.0, 0.0, 0.0))
        side_a = axis.cross(helper).normalized()
        side_b = axis.cross(side_a).normalized()
        radius_end = radius if radius_end is None else radius_end
        ring0, ring1 = [], []
        for k in range(sides):
            angle = 2.0 * math.pi * k / sides
            offset = side_a * math.cos(angle) + side_b * math.sin(angle)
            ring0.append(start + offset * radius)
            ring1.append(end + offset * radius_end)
        u0, v0, u1, v1 = self.window('log', 4, length, LOG_STRIP_CM) if material == WOOD else STEEL_UV
        centre = (start + end) * 0.5
        for k in range(sides):
            k1 = (k + 1) % sides
            ua = u0 + (u1 - u0) * k / sides
            ub = u0 + (u1 - u0) * (k + 1) / sides
            quad = [ring0[k], ring0[k1], ring1[k1], ring1[k]]
            uvs = [(ua, v0), (ub, v0), (ub, v1), (ua, v1)]
            self._outward(quad, uvs, centre)
            self.polygon(quad, material, uvs)
        e0, f0, e1, f1 = REGIONS['end_%d' % RNG.randrange(4)] if material == WOOD else STEEL_UV
        cu, cv, hu, hv = (e0 + e1) * 0.5, (f0 + f1) * 0.5, (e1 - e0) * 0.45, (f1 - f0) * 0.45
        for ring, outward in ((ring0, -axis), (ring1, axis)):
            points = list(ring)
            uvs = [(cu + hu * math.cos(2.0 * math.pi * k / sides), cv + hv * math.sin(2.0 * math.pi * k / sides))
                   for k in range(sides)]
            normal = (points[1] - points[0]).cross(points[2] - points[1])
            if normal.dot(outward) < 0.0:
                points.reverse()
                uvs.reverse()
            self.polygon(points, material, uvs)

    @staticmethod
    def _outward(quad, uvs, centre):
        normal = (quad[1] - quad[0]).cross(quad[2] - quad[1])
        mid = sum(quad, Vector()) / 4.0
        if normal.dot(mid - centre) < 0.0:
            quad.reverse()
            uvs.reverse()

    def finish(self):
        mesh = bpy.data.meshes.new(self.name)
        self.bm.to_mesh(mesh)
        self.bm.free()
        for material_name in self.materials:
            material = bpy.data.materials.get(material_name) or bpy.data.materials.new(material_name)
            mesh.materials.append(material)
        obj = bpy.data.objects.new(self.name, mesh)
        bpy.context.scene.collection.objects.link(obj)
        return obj


def add_duckboard(stand, top, half_across, half_along):
    """Planks across the trench on two bearers along it, top at `top`."""
    plank = 4.0
    pitch = 13.0
    for side in (-1, 1):
        x = side * (half_across - 14.0)
        stand.box((x, -half_along, (top - plank) * 0.5), (x, half_along, (top - plank) * 0.5), 9.0, top - plank)
    count = int((half_along * 2.0 - 12.0) // pitch) + 1
    for index in range(count):
        y = (index - (count - 1) * 0.5) * pitch
        stand.box((-half_across, y, top - plank * 0.5), (half_across, y, top - plank * 0.5), 12.0, plank)


def build_gun_post():
    stand = Stand('SM_TrenchPosition_GunPost')
    plate = 5.0
    # The post, sunk into the floor, and the plate the gun's rig stands on.
    stand.box((0, 0, -SUNK), (0, 0, GUN_POST_TOP - plate), 15.0, 15.0)
    stand.box((-21, 0, GUN_POST_TOP - plate * 0.5), (21, 0, GUN_POST_TOP - plate * 0.5), 42.0, plate)
    # Two cleats under the plate and four braces down to the floor.
    for side in (-1, 1):
        stand.box((-19, side * 12.0, GUN_POST_TOP - plate - 3.0), (19, side * 12.0, GUN_POST_TOP - plate - 3.0),
                  6.0, 6.0)
    for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        stand.box((dx * 30.0, dy * 30.0, -4.0), (dx * 6.0, dy * 6.0, GUN_POST_TOP * BRACE_TOP), 6.0, 8.0)
    # Steel straps round the post.
    for z in (GUN_POST_TOP * STRAP_LOW, GUN_POST_TOP * STRAP_HIGH):
        stand.box((0, 0, z), (0, 0, z + 3.0), 16.6, 16.6, STEEL)
    add_duckboard(stand, FIRE_STEP_TOP, FIRE_STEP_HALF_ACROSS, FIRE_STEP_HALF_ALONG)
    return stand.finish()


def build_gun_post_sov():
    stand = Stand('SM_TrenchPosition_GunPost_Sov')
    slice_height = 7.0
    stand.prism((0, 0, -SUNK), (0, 0, GUN_POST_SOV_TOP - slice_height), 10.0, 8, WOOD, 9.0)
    # A slice of a thick log as the top the rig stands on.
    stand.prism((0, 0, GUN_POST_SOV_TOP - slice_height), (0, 0, GUN_POST_SOV_TOP), 22.0, 10)
    for index in range(3):
        angle = math.radians(60.0 + 120.0 * index)
        out = Vector((math.cos(angle), math.sin(angle), 0.0))
        stand.prism(out * 34.0 + Vector((0, 0, -6.0)), out * 7.0 + Vector((0, 0, 40.0)), 4.0, 6)
    add_duckboard(stand, FIRE_STEP_TOP, FIRE_STEP_HALF_ACROSS, FIRE_STEP_HALF_ALONG)
    return stand.finish()


def build_step():
    stand = Stand('SM_TrenchPosition_Step')
    add_duckboard(stand, STEP_TOP, STEP_HALF_SIZE, STEP_HALF_SIZE)
    return stand.finish()


def build_mortar_bed():
    stand = Stand('SM_TrenchPosition_MortarBed')
    plank = 5.0
    for index in range(5):
        y = -30.0 + index * 15.0
        stand.box((-36, y, MORTAR_BED_TOP - plank * 0.5), (36, y, MORTAR_BED_TOP - plank * 0.5), plank, 14.0)
    # Kerb logs that keep the base plate from walking under recoil.
    for side in (-1, 1):
        stand.prism((side * 38.0, -34, 3.0), (side * 38.0, 34, 3.0), 4.5, 6)
    # A stack of two ammunition crates beside the bed, out of the crew's way.
    stand.box((-18, -44, 9.0), (18, -44, 9.0), 18.0, 14.0)
    return stand.finish()


def build_scissor_scope():
    stand = Stand('SM_TrenchPosition_ScissorScope')
    head = Vector((0.0, 0.0, 122.0))
    for index in range(3):
        angle = math.radians(90.0 + 120.0 * index)
        foot = Vector((math.cos(angle) * 30.0, math.sin(angle) * 30.0, -4.0))
        stand.box(foot, head, 4.0, 5.0)
    # Tripod head, the scope's pivot and its two periscope arms, opened to a narrow V over the rim.
    stand.prism(head, head + Vector((0, 0, 6.0)), 6.0, 8, STEEL)
    stand.prism(head + Vector((0, 0, 6.0)), head + Vector((0, 0, 14.0)), 2.5, 6, STEEL)
    pivot = head + Vector((0.0, 0.0, 14.0))
    stand.box(pivot + Vector((-3, -7, 0)), pivot + Vector((-3, 7, 0)), 5.0, 6.0, STEEL)
    for side in (-1, 1):
        base = pivot + Vector((0.0, side * 5.0, 0.0))
        top = pivot + Vector((0.0, side * 9.0, 32.0))
        stand.prism(base, top, 2.6, 8, STEEL, 2.2)
        # The objective housing looks forward at the top of each arm.
        stand.prism(top + Vector((-2.0, 0, 0)), top + Vector((7.0, 0, 0)), 3.0, 8, STEEL)
        # Eyepiece at the bottom, towards the observer.
        stand.prism(base + Vector((-3.0, 0, 0)), base + Vector((-10.0, 0, 0)), 1.6, 6, STEEL)
    return stand.finish()


def export(obj):
    os.makedirs(OUT_DIR, exist_ok=True)
    for other in bpy.context.scene.objects:
        other.select_set(other == obj)
    bpy.context.view_layer.objects.active = obj
    path = os.path.join(OUT_DIR, obj.name + '.fbx')
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={'MESH'},
                             global_scale=1.0, apply_unit_scale=True, apply_scale_options='FBX_SCALE_ALL',
                             axis_forward='X', axis_up='Z', mesh_smooth_type='FACE', use_tspace=True,
                             add_leaf_bones=False, bake_anim=False)
    low = [min(v.co[i] for v in obj.data.vertices) for i in range(3)]
    high = [max(v.co[i] for v in obj.data.vertices) for i in range(3)]
    tris = sum(len(p.vertices) - 2 for p in obj.data.polygons)
    print('[TrenchPositions] exported', path, 'tris', tris, 'min', [round(c, 1) for c in low],
          'max', [round(c, 1) for c in high])


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = 'METRIC'
    scene.unit_settings.scale_length = 0.01
    scene.unit_settings.length_unit = 'CENTIMETERS'
    for build in (build_gun_post, build_gun_post_sov, build_step, build_mortar_bed, build_scissor_scope):
        export(build())
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(os.path.dirname(OUT_DIR), 'SM_TrenchPositions.blend'))


main()
