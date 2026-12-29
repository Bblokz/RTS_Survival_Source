"""Run from TowFleet: blender -b --python-exit-code 1 -P bofors_carriage/build_carriage.py.

All layout dimensions are in the game's centimetres. The mount is only a
render reference. The FBX contains one skinned carriage and its armature.
"""

import json
from math import cos, hypot, pi, radians, sin, tau
from pathlib import Path

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree


HERE = Path(__file__).resolve().parent
FLEET = HERE.parent
SOURCE = FLEET.parents[2] / "Saved" / "TowFleet"
NAME = "SK_TW_Bofors_Carriage"
GUN = "SK_Bofors_WeaponSystem"
SADDLE = 51.0
RADIUS = 36.0
TRACK_HALF = 111.0
AXLE_X = {"Front": -116.0, "Rear": 116.0}
EYE = (-230.0, 0.0, 61.0)
ROOT = "B_Root"
CM = 0.01
RH_TO_UE = Matrix.Diagonal((1, -1, 1, 1))
WHEELS = {
    f"B_{axle}{side}": (x, y, RADIUS)
    for axle, x in AXLE_X.items()
    for side, y in (("Left", -TRACK_HALF), ("Right", TRACK_HALF))
}


def activate(obj):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj


def hard_edges(mesh, degrees):
    angle = radians(degrees)
    if hasattr(mesh, "set_sharp_from_angle"):
        mesh.set_sharp_from_angle(angle=angle)
    else:
        mesh.use_auto_smooth = True
        mesh.auto_smooth_angle = angle


def material(name, color, roughness, metallic=0.0, texture=None):
    mat = bpy.data.materials.new(name)
    mat.diffuse_color = (*color, 1)
    mat.use_nodes = True
    shader = mat.node_tree.nodes.get("Principled BSDF")
    shader.inputs["Base Color"].default_value = (*color, 1)
    shader.inputs["Roughness"].default_value = roughness
    shader.inputs["Metallic"].default_value = metallic
    if texture:
        nodes, links = mat.node_tree.nodes, mat.node_tree.links
        noise = nodes.new("ShaderNodeTexNoise")
        coord = nodes.new("ShaderNodeTexCoord")
        noise.inputs["Scale"].default_value = texture
        links.new(coord.outputs["Object"], noise.inputs["Vector"])
        ramp = nodes.new("ShaderNodeValToRGB")
        ramp.color_ramp.elements[0].color = (*(c * 0.74 for c in color), 1)
        ramp.color_ramp.elements[1].color = (*(c * 1.17 for c in color), 1)
        links.new(noise.outputs["Fac"], ramp.inputs["Fac"])
        links.new(ramp.outputs["Color"], shader.inputs["Base Color"])
    return mat


class Carriage:
    def __init__(self):
        self.materials = [
            material("Steel", (0.123, 0.145, 0.070), 0.62, 0.31, 0.42),
            material("Rubber", (0.035, 0.031, 0.026), 0.82, texture=1.6),
            material("DarkMetal", (0.127, 0.121, 0.098), 0.52, 0.78, 0.8),
        ]
        self.parts = []

    def mesh(self, name, verts, faces, slot=0, bone=ROOT, smooth=False):
        mesh = bpy.data.meshes.new(name)
        mesh.from_pydata(verts, [], faces)
        mesh.update()
        obj = bpy.data.objects.new(name, mesh)
        bpy.context.collection.objects.link(obj)
        obj.data.materials.append(self.materials[slot])
        for polygon in mesh.polygons:
            polygon.use_smooth = smooth and polygon.loop_total == 4
        weights = obj.vertex_groups.new(name=bone)
        weights.add(list(range(len(mesh.vertices))), 1.0, "REPLACE")
        self.parts.append(obj)
        return obj

    def plate(self, name, perimeter, low, high, slot=0, bevel=0.7):
        size = len(perimeter)
        verts = [(x, y, z) for z in (low, high) for x, y in perimeter]
        faces = [tuple(reversed(range(size))), tuple(range(size, size * 2))]
        for i in range(size):
            j = (i + 1) % size
            faces.append((i, j, j + size, i + size))
        obj = self.mesh(name, verts, faces, slot)
        self.bevel(obj, bevel)
        return obj

    @staticmethod
    def bevel(obj, width):
        if width == 0:
            return
        activate(obj)
        mod = obj.modifiers.new("Edge chamfers", "BEVEL")
        mod.width = width
        mod.segments = 1
        bpy.ops.object.modifier_apply(modifier=mod.name)

    def box(self, name, centre, size, slot=0, bevel=0.65, angle=0):
        x, y, z = centre
        a, b, c = (length * 0.5 for length in size)
        perimeter = [
            (x + u * cos(angle) - v * sin(angle), y + u * sin(angle) + v * cos(angle))
            for u, v in ((-a, -b), (a, -b), (a, b), (-a, b))
        ]
        return self.plate(name, perimeter, z - c, z + c, slot, bevel)

    def beam(self, name, start, end, width, depth, slot=0, bevel=0.75):
        delta = Vector(end) - Vector(start)
        mid = (Vector(end) + Vector(start)) * 0.5
        obj = self.box(name, (0, 0, 0), (depth, width, delta.length), slot, bevel)
        rotation = delta.to_track_quat("Z", "Y").to_matrix()
        obj.data.transform(Matrix.Translation(mid) @ rotation.to_4x4())
        return obj

    def lathe(self, name, centre, profile, segments, axis="Y", slot=0, bone=ROOT,
              caps=True, tyre=False):
        verts = []
        for row, (offset, radius) in enumerate(profile):
            for i in range(segments):
                angle = tau * i / segments
                r = radius
                if tyre and 3 <= row <= 4:
                    # Stagger the tread across the crown and leave the
                    # sidewalls round. One edge of each rib stays at full radius.
                    angle += (0.026 if row == 3 else -0.026) * sin(2 * angle) ** 2
                    if (i + row) % 4 == 0:
                        r -= 0.75
                u, v = r * cos(angle), r * sin(angle)
                point = (u, offset, -v) if axis == "Y" else (u, v, offset)
                verts.append(tuple(Vector(centre) + Vector(point)))
        # Cap winding follows the increasing axial coordinates of the profile.
        faces = []
        rows = len(profile) - int(caps)
        for row in range(rows):
            a, b = row * segments, ((row + 1) % len(profile)) * segments
            for i in range(segments):
                j = (i + 1) % segments
                faces.append((a + i, a + j, b + j, b + i))
        if caps:
            a = (len(profile) - 1) * segments
            faces += [tuple(reversed(range(segments))), tuple(range(a, a + segments))]
        obj = self.mesh(name, verts, faces, slot, bone, smooth=segments > 8)
        if tyre:
            self.tyre_uv(obj, profile, segments)
        return obj

    @staticmethod
    def tyre_uv(obj, profile, segments):
        mesh = obj.data
        uv = mesh.uv_layers.new(name="UVMap")
        lengths = [0.0]
        for a, b in zip(profile, profile[1:] + profile[:1]):
            lengths.append(lengths[-1] + hypot(b[0] - a[0], b[1] - a[1]))
        for face in mesh.polygons:
            row, i = divmod(face.index, segments)
            a, b = lengths[row], lengths[row + 1]
            start, end = i * tau * RADIUS / segments, (i + 1) * tau * RADIUS / segments
            for loop, co in zip(face.loop_indices, ((start, a), (end, a), (end, b), (start, b))):
                uv.data[loop].uv = Vector(co) / 250

    def wheel(self, bone, centre):
        x, y, z = centre
        side = 1 if y > 0 else -1
        tyre = [
            (-9.1, 23), (-10.9, 29.8), (-8.2, 35.1), (-4.2, RADIUS),
            (4.2, RADIUS), (8.2, 35.1), (10.9, 29.8), (9.1, 23),
        ]
        self.lathe("Tread and sidewall", centre, tyre, 32, slot=1, bone=bone, caps=False, tyre=True)

        def face_profile(rows):
            return rows if side > 0 else [(-offset, r) for offset, r in reversed(rows)]

        disk = [
            (-9.9, 8), (-8.7, 24.9), (8.7, 24.9), (10.5, 23.4),
            (10.5, 22.4), (6.2, 14), (8.5, 9.7),
        ]
        self.lathe("Pressed steel wheel disc", centre, face_profile(disk), 16, bone=bone)
        hub = [(7.6, 8.6), (10.8, 8.6), (12.7, 6.7), (13.5, 5.2)]
        self.lathe("Grease cap", centre, face_profile(hub), 10, slot=2, bone=bone)
        for i in range(6):
            angle = tau * i / 6
            bolt = (x + 11.6 * cos(angle), y, z + 11.6 * sin(angle))
            self.lathe("Hub nut", bolt, face_profile([(6.9, 1.65), (9, 1.65)]),
                       6, slot=2, bone=bone)

    def leaf(self, x, y, half_length, height):
        verts = []
        fractions = (-1, 0, 1) if half_length < 27 else (-1, -0.5, 0, 0.5, 1)
        for fraction in fractions:
            z = height + 8.5 * (fraction * half_length / 32) ** 2
            a = x + fraction * half_length
            verts += [(a, y - 3.2, z), (a, y + 3.2, z), (a, y + 3.2, z + 1.1),
                      (a, y - 3.2, z + 1.1)]
        faces = [(3, 2, 1, 0), tuple(range(len(verts) - 4, len(verts)))]
        for ring in range(len(fractions) - 1):
            for i in range(4):
                a, b = ring * 4 + i, ring * 4 + (i + 1) % 4
                faces.append((a, b, b + 4, a + 4))
        self.mesh("Laminated spring leaf", verts, faces, slot=2)

    def running_gear(self):
        for name, x in AXLE_X.items():
            # The fixed spring packs carry the transverse beams and spring seats.
            self.box(name + " axle beam", (x, 0, 35), (9, 185, 8), 2)
            self.box(name + " sprung crossmember", (x, 0, 46), (15, 151, 9))
            for side in (-1, 1):
                y = side * 68
                for length, z in ((32, 34.7), (26, 33.3), (19, 31.9)):
                    self.leaf(x, y, length, z)
                for offset in (-30, 30):
                    self.box("Spring hanger", (x + offset, y, 44), (8, 11, 12))
                    self.lathe("Hanger pin", (x + offset, y, 43), [(-6.2, 2.2), (6.2, 2.2)], 8, slot=2)
                self.box("U-bolt saddle", (x, y, 38), (13, 9, 2.7), 2, bevel=0)
                self.box("Stub axle housing", (x, side * 93, 36), (9, 13, 9), bevel=0)
                self.lathe("Stub axle", (x, side * 100, 36), [(-4, 4.2), (4, 4.2)], 10, slot=2)
                self.beam("Spring hanger rail", (x - 35, y, 47), (x + 35, y, 47), 8, 5)
                self.beam("Axle cradle brace", (x, side * 35, 44), (x, side * 66, 46), 8, 6)
            if name == "Front":
                self.lathe("Steering pivot boss", (x, 0, 0), [(43, 13), (49, 13), (51, 10)],
                           16, axis="Z", slot=2)

    def frame(self):
        for side in (-1, 1):
            self.box("Longitudinal channel", (0, side * 31, 39), (269, 9, 12))
            self.box("Channel flange", (0, side * 31, 45), (264, 13, 2.2))
            self.box("Channel flange", (0, side * 31, 33), (264, 13, 2.2), bevel=0)
            for x in (-65, 65):
                self.beam("Saddle diagonal brace", (x, side * 31, 42), (x * 0.42, 0, 43), 9, 6)
        for x in (-97, -27, 27, 97):
            self.box("Cross tie", (x, 0, 39.6), (9, 67, 9.2))
        self.lathe("Pedestal seating plate", (0, 0, 0),
                   [(44.5, 43.2), (46.0, 44.6), (49.8, 44.6), (SADDLE, 43.7)], 32, axis="Z")

    def outriggers(self):
        for side in (-1, 1):
            y = side
            self.box("Outrigger pivot crossmember end", (-24, 43 * y, 38.5), (14, 30, 11))
            self.lathe("Outrigger vertical hinge", (-24, 54 * y, 0),
                       [(29, 5.1), (32, 6.4), (45, 6.4), (47, 5.1)], 12, axis="Z", slot=2)
            perimeter = [(-28, 48 * y), (41, 55 * y), (58, 65 * y), (57, 74 * y), (-20, 61 * y)]
            self.plate("Folded tapered outrigger", perimeter if side > 0 else perimeter[::-1], 29, 42)
            self.beam("Outrigger lower gusset", (-22, 53 * y, 31), (46, 65 * y, 33), 9, 8)
            self.lathe("Stowed levelling jack sleeve", (53, 68 * y, 0),
                       [(27.3, 5.2), (31, 6.1), (42, 6.1), (44, 5.2)], 12, axis="Z")
            self.lathe("Stowed jack screw", (53, 68 * y, 0), [(21, 2.65), (48, 2.65)],
                       10, axis="Z", slot=2)
            self.lathe("Stowed jack foot", (53, 68 * y, 0), [(20, 7.3), (22, 7.3), (24, 4)],
                       12, axis="Z", slot=2)
            self.box("Stowage latch", (42, 46 * y, 36.9), (7, 27, 5.4), 2)

    def drawbar(self):
        for side in (-1, 1):
            y = side * 35
            self.beam("Drawbar channel", (-220, side * 3.6, 60), (-132, y, 44), 8, 9)
            self.box("Drawbar hinge lug", (-132, y, 43), (13, 12, 12))
            self.lathe("Drawbar hinge pin", (-132, y, 44), [(-7, 2.7), (7, 2.7)], 10, slot=2)
        self.beam("Drawbar tie", (-167, -22.5, 50.2), (-167, 22.5, 50.2), 5, 6)
        self.plate("Drawbar nose gusset", [(-224, -4.5), (-200, -11), (-200, 11), (-224, 4.5)],
                   58.2, 63.1)
        verts, faces = [], []
        sections, profile = 24, 6
        for i in range(sections):
            a = tau * i / sections
            for j in range(profile):
                b = tau * j / profile
                radius = 7.7 + 2.25 * cos(b)
                verts.append((EYE[0] + radius * cos(a), EYE[1] + radius * sin(a), EYE[2] + 2.25 * sin(b)))
        for i in range(sections):
            for j in range(profile):
                a, b = i * profile, ((i + 1) % sections) * profile
                k = (j + 1) % profile
                faces.append((a + j, b + j, b + k, a + k))
        self.mesh("Forged towing eye", verts, faces, slot=2, smooth=True)

    def join(self):
        # Project the hard-surface parts first. Keep each tyre as one unwrapped strip.
        hard_parts = [p for p in self.parts if not p.data.uv_layers]
        activate(hard_parts[0])
        for obj in hard_parts:
            obj.select_set(True)
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.uv.smart_project(angle_limit=radians(55), island_margin=0.002)
        bpy.ops.object.mode_set(mode="OBJECT")

        # Start from an object with the correct material order before joining.
        obj = hard_parts[0]
        for material_slot in self.materials[1:]:
            obj.data.materials.append(material_slot)
        activate(obj)
        for part in self.parts:
            part.select_set(True)
        bpy.ops.object.join()
        obj.name = NAME
        obj.data.name = NAME
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.mesh.normals_make_consistent(inside=False)
        bpy.ops.uv.select_all(action="SELECT")
        bpy.ops.uv.average_islands_scale()
        bpy.ops.uv.pack_islands(rotate=True, margin_method="FRACTION", margin=0.002)
        bpy.ops.object.mode_set(mode="OBJECT")
        hard_edges(obj.data, 52)
        obj.data.calc_loop_triangles()
        assert 4000 <= len(obj.data.loop_triangles) <= 8000, len(obj.data.loop_triangles)
        assert [mat.name for mat in obj.data.materials] == ["Steel", "Rubber", "DarkMetal"]
        return obj


def mount():
    facts = json.loads((SOURCE / "facts" / f"{GUN}.json").read_text())
    pose = json.loads((SOURCE / "poses.json").read_text())[GUN]

    def transform(row):
        from mathutils import Quaternion

        x, y, z, w = row["quat"]
        return Matrix.LocRotScale(Vector(row["at"]), Quaternion((w, x, y, z)), Vector(row["scale"]))

    matrix_by_bone = {bone: transform(rows["packed"]) @ transform(rows["ref"]).inverted()
                      for bone, rows in pose["bones"].items()}
    matrices = [matrix_by_bone.get(bone, Matrix.Identity(4)) for bone in facts["bone_names"]]
    points = [matrices[owner] @ Vector(pos) for pos, owner in zip(facts["points"], facts["bone"])]
    bottom = min(p.z for p in points)
    foot = [p for p in points if p.z - bottom < 0.001]
    foot_radius = max(hypot(p.x, p.y) for p in foot)
    lift = SADDLE - bottom
    assert 41.5 < foot_radius < 41.6 and foot_radius < 43.7
    print(f"Gun reference: foot radius {foot_radius:.3f}, bottom {bottom:.3f}, lift {lift:.3f} cm")
    verts = [(p.x, p.y, p.z + lift) for p in points]
    mesh = bpy.data.meshes.new("Bofors supplied triangles")
    mesh.from_pydata(verts, [], facts["tris"])
    mesh.update()
    gun = bpy.data.objects.new("Gun fit reference", mesh)
    bpy.context.collection.objects.link(gun)
    gun.data.materials.append(material("Gun preview", (0.115, 0.135, 0.098), 0.65, 0.22))
    gun.data.materials.append(material("Gun machined parts", (0.094, 0.095, 0.076), 0.59, 0.57))
    for polygon in gun.data.polygons:
        polygon.use_smooth = True
        polygon.material_index = int(facts["bone_names"][facts["bone"][polygon.vertices[0]]] == "B_Gun")
    hard_edges(gun.data, 48)
    return gun


def fit_and_check(obj, gun):
    mesh = obj.data
    gun_verts = [v.co for v in gun.data.vertices]
    gun_tris = [p.vertices[:] for p in gun.data.polygons]
    gun_tree = BVHTree.FromPolygons(gun_verts, gun_tris, all_triangles=True)
    group = [v.groups[0].group for v in mesh.vertices]
    root_index = obj.vertex_groups[ROOT].index
    frame_top = max(v.co.z for v in mesh.vertices if group[v.index] == root_index and abs(v.co.x) < 100)
    assert abs(frame_top - min(v.z for v in gun_verts)) < 0.001, "Saddle and mount foot must be coplanar"
    projected = [(v.x, v.y, 0) for v in gun_verts]
    plane = BVHTree.FromPolygons(projected, gun_tris, all_triangles=True)
    for bone, nominal in WHEELS.items():
        ids = np.array([v.index for v in mesh.vertices if group[v.index] == obj.vertex_groups[bone].index])
        pts = np.array([mesh.vertices[int(i)].co[:] for i in ids])
        x, y, z = nominal
        p = pts[:, (0, 2)] - (x, z)
        angle = np.arctan2(p[:, 1], p[:, 0])
        radial = np.linalg.norm(p, axis=1)
        sectors = np.floor((angle + pi) * 16 / tau).astype(int) % 16
        rim = np.array([p[np.flatnonzero(sectors == s)[np.argmax(radial[sectors == s])]] for s in range(16)])
        equation = np.c_[2 * rim, np.ones(len(rim))]
        dx, dz, offset = np.linalg.lstsq(equation, (rim ** 2).sum(axis=1), rcond=None)[0]
        radius = (offset + dx ** 2 + dz ** 2) ** 0.5
        tyre_points = pts[radial > 27]
        fit_y = (tyre_points[:, 1].min() + tyre_points[:, 1].max()) * 0.5
        print(f"{bone}: centre ({x + dx:.3f}, {fit_y:.3f}, {z + dz:.3f}), "
              f"radius {radius:.3f}, 16-sector spread {np.ptp(np.linalg.norm(rim - (dx, dz), axis=1)):.3f} cm")
        assert max(abs(dx), abs(dz), abs(fit_y - y), abs(radius - RADIUS)) < 0.1

        # A conservative test for every yaw angle. The entire wheel fits inside
        # this upright XY cylinder even when it spins or moves up and down.
        wheel_radius_xy = max(hypot(hypot(px - x, pz - z), py - y) for px, py, pz in pts)
        # BVH nearest on projected triangles. Supplying the centre above the
        # plane also lets us recover the horizontal distance to a triangle.
        nearest = plane.find_nearest(Vector((x, y, 1)))[0]
        clearance = hypot(nearest.x - x, nearest.y - y) - wheel_radius_xy
        print(f"  conservative mount clearance at any yaw: {clearance:.2f} cm")
        assert clearance > 0, f"{bone} sweep reaches the mount"

        # Check the mesh itself at both front steering stops and full compression.
        local_index = {int(i): j for j, i in enumerate(ids)}
        wheel_tris = [tuple(local_index[i] for i in tri.vertices) for tri in mesh.loop_triangles
                      if tri.vertices[0] in local_index]
        for angle in ((-30, 0, 30) if "Front" in bone else (0,)):
            rotate = Matrix.Rotation(radians(angle), 3, "Z")
            pivot = Vector(nominal)
            for travel in (0, 9):
                moved = [pivot + rotate @ (Vector(p) - pivot) + Vector((0, 0, travel)) for p in pts]
                wheel_tree = BVHTree.FromPolygons(moved, wheel_tris, all_triangles=True)
                assert not wheel_tree.overlap(gun_tree), (bone, angle, travel)

    eye = np.array(EYE)
    pts = np.array([v.co[:] for v in mesh.vertices])
    # Fit the fore half of the largest ring (well ahead of the joining gusset).
    radius = np.linalg.norm(pts[:, :2] - eye[:2], axis=1)
    cluster = pts[(pts[:, 0] < eye[0] - 0.1) & (radius > 9.9) & (radius < 10)]
    eq = np.c_[2 * cluster[:, :2], np.ones(len(cluster))]
    measured = np.linalg.lstsq(eq, (cluster[:, :2] ** 2).sum(axis=1), rcond=None)[0][:2]
    ring_z = pts[pts[:, 0] < eye[0] - 0.1, 2]
    fitted_eye = (*measured, (ring_z.min() + ring_z.max()) * 0.5)
    print("Tow eye fore rim bounds:", cluster.min(axis=0), cluster.max(axis=0))
    print("Tow eye fitted centre:", np.round(fitted_eye, 3))
    assert np.linalg.norm(np.array(fitted_eye) - eye) < 0.01
    print("Tow eye nearest vertex:", np.linalg.norm(pts - eye, axis=1).min())


def render():
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 24
    scene.cycles.use_denoising = True
    scene.render.image_settings.file_format = "PNG"
    scene.render.resolution_x = 1140
    scene.render.resolution_y = 760
    scene.render.resolution_percentage = 100
    scene.world = bpy.data.worlds.new("Studio fill")
    scene.world.use_nodes = True
    scene.world.node_tree.nodes["Background"].inputs[0].default_value = (0.65, 0.72, 0.77, 1)
    scene.world.node_tree.nodes["Background"].inputs[1].default_value = 0.32
    scene.view_settings.view_transform = "AgX"
    bpy.ops.mesh.primitive_plane_add(size=25000, location=(0, 0, -0.08))
    bpy.context.object.data.materials.append(material("Studio floor", (0.32, 0.34, 0.35), 0.9))

    def light(name, pos, watts, size, target, color):
        data = bpy.data.lights.new(name, "AREA")
        # Light energy is scaled for distances expressed in centimetres.
        data.energy, data.shape, data.size, data.color = watts, "DISK", size, color
        lamp = bpy.data.objects.new(name, data)
        scene.collection.objects.link(lamp)
        lamp.location = pos
        lamp.rotation_euler = (Vector(target) - lamp.location).to_track_quat("-Z", "Y").to_euler()

    light("Key", (-255, -345, 470), 4700000, 420, (0, 0, 55), (1, 0.89, 0.75))
    light("Rim", (170, 265, 290), 3500000, 290, (0, 0, 50), (0.77, 0.86, 1))
    light("Fill", (305, -155, 150), 1400000, 255, (0, 0, 55), (0.85, 0.91, 1))
    camera = bpy.data.objects.new("Review camera", bpy.data.cameras.new("Review camera"))
    scene.collection.objects.link(camera)
    scene.camera = camera
    camera.data.type = "ORTHO"
    camera.data.clip_end = 35000
    for name, pos, target, scale in (
        ("side", (0, -6500, 306), (0, 0, 96), 556),
        ("top", (0, 0, 750), (0, 0, 0), 550),
        ("three_quarter", (-530, -685, 385), (-8, 0, 88), 545),
    ):
        camera.location = pos
        camera.rotation_euler = (Vector(target) - camera.location).to_track_quat("-Z", "Y").to_euler()
        camera.data.ortho_scale = scale
        scene.render.filepath = str(HERE / f"{name}.png")
        bpy.ops.render.render(write_still=True)


def export(obj):
    # FBX stores right-handed coordinates. UE 5.5 Force Front XAxis keeps
    # this Z-up, +X-front basis and ConvertPos restores the game's Y sign.
    obj.data.transform(RH_TO_UE)
    obj.data.flip_normals()
    armature = bpy.data.armatures.new("Carriage skeleton")
    rig = bpy.data.objects.new("Armature", armature)
    bpy.context.collection.objects.link(rig)
    activate(rig)
    bpy.ops.object.mode_set(mode="EDIT")
    root = armature.edit_bones.new(ROOT)
    root.head, root.tail = (0, 0, 0), (0, 12, 0)
    for name, centre in WHEELS.items():
        bone = armature.edit_bones.new(name)
        bone.head = RH_TO_UE @ Vector(centre)
        bone.tail = bone.head + Vector((0, 12, 0))
        bone.parent = root
    bpy.ops.object.mode_set(mode="OBJECT")
    obj.parent = rig
    mod = obj.modifiers.new("Carriage bones", "ARMATURE")
    mod.object = rig
    obj.select_set(True)
    path = HERE / f"{NAME}.fbx"
    bpy.ops.export_scene.fbx(
        filepath=str(path), use_selection=True, object_types={"ARMATURE", "MESH"},
        use_space_transform=False, axis_forward="-X", axis_up="Z",
        apply_unit_scale=True, apply_scale_options="FBX_SCALE_NONE",
        mesh_smooth_type="EDGE", use_triangles=True, add_leaf_bones=False, bake_anim=False,
        armature_nodetype="NULL",
    )
    return path


def verify_export(path):
    # Re-import with manual Blender axes to read the raw FBX coordinates.
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.system = "METRIC"
    bpy.context.scene.unit_settings.scale_length = CM
    bpy.ops.import_scene.fbx(filepath=str(path), use_manual_orientation=True, axis_forward="Y", axis_up="Z")
    skinned, = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    rig, = [o for o in bpy.context.scene.objects if o.type == "ARMATURE"]
    mesh = skinned.data
    assert [mat.name for mat in mesh.materials] == ["Steel", "Rubber", "DarkMetal"]
    assert len(mesh.uv_layers) == 1
    uv = np.array([loop.uv[:] for loop in mesh.uv_layers.active.data])
    assert (uv >= -0.0001).all() and (uv <= 1.0001).all()
    assert all(len(v.groups) == 1 and abs(v.groups[0].weight - 1) < 0.00001 for v in mesh.vertices)
    names = [bone.name for bone in rig.data.bones]
    assert set(names) == {ROOT, *WHEELS}
    centres = {}
    for bone in rig.data.bones:
        centre = RH_TO_UE @ rig.matrix_world @ bone.head_local
        assert (centre - Vector(WHEELS.get(bone.name, (0, 0, 0)))).length < 0.01, (bone.name, centre)
        assert (bone.parent.name if bone.parent else None) == (ROOT if bone.name != ROOT else None)
        centres[bone.name] = [round(c, 4) for c in centre]
    mesh.calc_loop_triangles()
    triangle_count = len(mesh.loop_triangles)
    assert 4000 <= triangle_count <= 8000, triangle_count
    corners = uv[np.array([t.loops[:] for t in mesh.loop_triangles])]
    a, b = corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0]
    uv_area = np.abs(a[:, 0] * b[:, 1] - a[:, 1] * b[:, 0])
    assert (uv_area > 1e-10).all(), "Degenerate UV triangle"
    activate(skinned)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.select_all(action="DESELECT")
    bpy.ops.uv.select_overlap()
    edit_mesh = bmesh.from_edit_mesh(mesh)
    layer = edit_mesh.loops.layers.uv.active
    overlaps = sum(any(loop[layer].select for loop in face.loops) for face in edit_mesh.faces)
    bpy.ops.object.mode_set(mode="OBJECT")
    assert overlaps == 0, f"{overlaps} overlapping UV triangles"
    print(f"FBX round trip: {triangle_count} triangles, {len(mesh.vertices)} vertices, {len(names)} bones")

    # Unchanged TowFleet tools can consume these local facts before UE import.
    qa = HERE / "qa"
    (qa / "facts").mkdir(parents=True, exist_ok=True)
    points = [list(RH_TO_UE @ skinned.matrix_world @ v.co) for v in mesh.vertices]
    print(f"FBX mesh bounds: {np.min(points, axis=0)}, {np.max(points, axis=0)}")
    weights = [names.index(skinned.vertex_groups[v.groups[0].group].name) for v in mesh.vertices]
    facts = {"bone_names": names, "points": points, "bone": weights,
             "tris": [list(t.vertices) for t in mesh.loop_triangles]}
    pose = {name: {"at": loc, "quat": [0, 0, 0, 1], "scale": [1, 1, 1]} for name, loc in centres.items()}
    (qa / "facts" / f"{NAME}.json").write_text(json.dumps(facts), encoding="utf-8")
    (qa / "poses.json").write_text(json.dumps({
        NAME: {"bones": {name: {"ref": row, "packed": row} for name, row in pose.items()}}
    }), encoding="utf-8")


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = CM
    scene.unit_settings.length_unit = "CENTIMETERS"
    carriage = Carriage()
    carriage.frame()
    carriage.running_gear()
    carriage.outriggers()
    carriage.drawbar()
    for bone, centre in WHEELS.items():
        carriage.wheel(bone, centre)
    obj = carriage.join()
    gun = mount()
    fit_and_check(obj, gun)
    render()
    path = export(obj)
    verify_export(path)


if __name__ == "__main__":
    main()
