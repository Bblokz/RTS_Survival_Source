"""Builds the lamp beam meshes (owner, 2026-12-15: Sperber kit on the Panthers, beam on the Sd.Kfz. 7 searchlight truck).

Writes to Saved/ClaudeExports/LampBeams/final:
  SM_SperberLamp.fbx           FG 1250 style infrared lamp on a cupola post, with a sight tube and its fake beam;
                               origin at the foot of the post, beam along +X. Slots: SperberHousing, SperberLens,
                               SperberBeam.
  SM_SearchlightBeam.fbx       the truck's beam alone; origin at the lamp lens, along +X. Slot: SearchlightBeam.
  placements.json              the lamp's place on every Panther turret mesh (Unreal mesh space, cm), measured here on
                               the exported turrets (ue_export_lamp_hosts.py).
  preview_<turret>.png         the lamp on each turret, for a look before the import.
Beam UVs: V = 0 at the lens (the FBX import flips it; M_ZeissIRBeam reads V = 1 at the lens).
Run: Blender5.0.exe -b --factory-startup -P build_lamp_beams.py
"""
import json
import math
import os

import bmesh
import bpy
from mathutils import Matrix, Vector

SOURCE = "D:/UE5Projects/RTS_Survival/Saved/ClaudeExports/LampBeams/source/"
OUT_DIR = "D:/UE5Projects/RTS_Survival/Saved/ClaudeExports/LampBeams/final/"
TURRET_MESHES_ROOT = "/Game/RTS_Survival/Blueprints/"
# Cupola centre (Blender metres, X forward, +Y = the turret's left in Unreal) read off top renders of each turret.
CUPOLAS = {
    "SK_PantherD_Turret": {"centre": (-0.436, 0.341), "asset": TURRET_MESHES_ROOT +
                           "Turrets/German/Heavy/PantherTurrets/PantherD/Meshes/SK_PantherD_Turret"},
    "SM_PantherG_Turret": {"centre": (-0.34, 0.355), "asset": TURRET_MESHES_ROOT +
                           "Turrets/German/Heavy/PantherTurrets/PantherG/Meshes/SM_PantherG_Turret"},
    "SK_PantherII_Turret_SD": {"centre": (-0.109, 0.232), "asset": TURRET_MESHES_ROOT +
                               "GroundVehicles/TrackBasedVehicle/Ger_Heavy/PantherII/StrikeDivision/"
                               "SK_PantherII_Turret_SD"},
}
CUPOLA_RADIUS = 0.24
# The lamp leans down a little so the beam reads on the ground ahead of the tank.
LAMP_PITCH_DOWN_DEGREES = 3.0
# Beams: (radius at the lens, radius at the far end, length), outer soft cone first, then the brighter core.
SPERBER_BEAMS = ((0.135, 1.25, 9.0), (0.09, 0.5, 5.5))
SEARCHLIGHT_BEAMS = ((0.23, 2.4, 26.0), (0.15, 0.9, 16.0))
BEAM_SEGMENTS = 24
BEAM_RINGS = 10
LENS_X = 0.157
DRUM_RADIUS = 0.15
DRUM_CENTRE = Vector((0.0, 0.0, 0.29))


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def material(name, colour, emission=0.0):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    shader = mat.node_tree.nodes["Principled BSDF"]
    shader.inputs["Base Color"].default_value = (*colour, 1.0)
    shader.inputs["Roughness"].default_value = 0.55
    if emission:
        shader.inputs["Emission Color"].default_value = (*colour, 1.0)
        shader.inputs["Emission Strength"].default_value = emission
    return mat


def cylinder_x(name, radius, x0, x1, centre_yz=(0.0, 0.0), segments=24, cap=True):
    """Cylinder along X from x0 to x1."""
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=cap, segments=segments, radius1=radius, radius2=radius, depth=x1 - x0)
    bmesh.ops.rotate(bm, verts=bm.verts, cent=(0, 0, 0), matrix=Matrix.Rotation(math.radians(90), 3, "Y"))
    bmesh.ops.translate(bm, verts=bm.verts, vec=((x0 + x1) / 2, centre_yz[0], centre_yz[1]))
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    return obj


def cylinder_z(name, radius, z0, z1, centre_xy=(0.0, 0.0), segments=16):
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, segments=segments, radius1=radius, radius2=radius, depth=z1 - z0)
    bmesh.ops.translate(bm, verts=bm.verts, vec=(centre_xy[0], centre_xy[1], (z0 + z1) / 2))
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    return obj


def box(name, low, high):
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    size = Vector(high) - Vector(low)
    bmesh.ops.scale(bm, vec=size, verts=bm.verts)
    bmesh.ops.translate(bm, verts=bm.verts, vec=(Vector(low) + Vector(high)) / 2)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    return obj


def lens_disc(name, radius, x, centre_yz):
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_circle(bm, cap_ends=True, segments=24, radius=radius)
    bmesh.ops.rotate(bm, verts=bm.verts, cent=(0, 0, 0), matrix=Matrix.Rotation(math.radians(90), 3, "Y"))
    bmesh.ops.translate(bm, verts=bm.verts, vec=(x, centre_yz[0], centre_yz[1]))
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    return obj


def beam_cones(name, start_x, centre_yz, cones):
    """Open cones along +X, normals out, UV U around, V from 0 at the lens to 1 at the far end."""
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")
    for radius_start, radius_end, length in cones:
        rings = []
        for ring in range(BEAM_RINGS + 1):
            along = ring / BEAM_RINGS
            radius = radius_start + (radius_end - radius_start) * along
            verts = []
            for segment in range(BEAM_SEGMENTS):
                angle = 2 * math.pi * segment / BEAM_SEGMENTS
                verts.append(bm.verts.new((start_x + length * along, centre_yz[0] + radius * math.cos(angle),
                                           centre_yz[1] + radius * math.sin(angle))))
            rings.append(verts)
        for ring in range(BEAM_RINGS):
            for segment in range(BEAM_SEGMENTS):
                nxt = (segment + 1) % BEAM_SEGMENTS
                face = bm.faces.new((rings[ring][segment], rings[ring][nxt], rings[ring + 1][nxt],
                                     rings[ring + 1][segment]))
                coords = ((segment, ring), (segment + 1, ring), (segment + 1, ring + 1), (segment, ring + 1))
                for loop, (u, v) in zip(face.loops, coords):
                    loop[uv_layer].uv = (u / BEAM_SEGMENTS, v / BEAM_RINGS)
    bm.normal_update()
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    for poly in obj.data.polygons:
        poly.use_smooth = True
    return obj


def join(objects, name, slot_material):
    for obj in objects:
        obj.data.materials.clear()
        obj.data.materials.append(slot_material)
        if not obj.data.uv_layers:
            obj.data.uv_layers.new(name="UVMap")
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    bpy.ops.object.join()
    joined = bpy.context.view_layer.objects.active
    joined.name = name
    return joined


def build_sperber_lamp():
    housing = material("SperberHousing", (0.09, 0.095, 0.08))
    lens = material("SperberLens", (1.0, 0.09, 0.03), emission=6.0)
    beam = material("SperberBeam", (1.0, 0.09, 0.03), emission=1.0)
    drum_yz = (DRUM_CENTRE.y, DRUM_CENTRE.z)
    parts = [
        cylinder_z("Base", 0.065, 0.0, 0.03),
        cylinder_z("Post", 0.026, 0.03, 0.14),
        box("YokeBar", (-0.04, -0.18, 0.12), (0.04, 0.18, 0.15)),
        box("YokeLeft", (-0.035, 0.155, 0.12), (0.035, 0.18, 0.33)),
        box("YokeRight", (-0.035, -0.18, 0.12), (0.035, -0.155, 0.33)),
        cylinder_x("Drum", DRUM_RADIUS, -0.13, 0.13, drum_yz),
        cylinder_x("Rim", DRUM_RADIUS + 0.012, 0.12, LENS_X - 0.002, drum_yz),
        cylinder_x("RearCap", 0.11, -0.2, -0.13, drum_yz),
        cylinder_x("Sight", 0.034, -0.15, 0.2, (-0.235, 0.33)),
        cylinder_x("SightEyepiece", 0.042, -0.2, -0.15, (-0.235, 0.33)),
        cylinder_x("SightHood", 0.042, 0.18, 0.23, (-0.235, 0.33), cap=False),
        box("SightBracket", (-0.03, -0.235, 0.27), (0.03, -0.175, 0.31)),
    ]
    housing_obj = join(parts, "SperberHousing_Part", housing)
    lens_obj = join([lens_disc("Lens", DRUM_RADIUS - 0.012, LENS_X, drum_yz)], "SperberLens_Part", lens)
    beam_obj = join([beam_cones("Beam", LENS_X + 0.002, drum_yz, SPERBER_BEAMS)], "SperberBeam_Part", beam)
    lamp = join_keep_slots([housing_obj, lens_obj, beam_obj], "SM_SperberLamp")
    return lamp


def join_keep_slots(objects, name):
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    bpy.ops.object.join()
    joined = bpy.context.view_layer.objects.active
    joined.name = name
    return joined


def build_searchlight_beam():
    beam = material("SearchlightBeam", (1.0, 0.92, 0.75), emission=1.0)
    return join([beam_cones("Beam", 0.0, (0.0, 0.0), SEARCHLIGHT_BEAMS)], "SM_SearchlightBeam", beam)


def export_fbx(obj, path):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    # apply_unit_scale already writes Blender metres as FBX centimetres; global_scale must stay 1 (100 gave 100x meshes
    # that the Zeiss import had to scale back). X stays forward.
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, apply_unit_scale=True, global_scale=1.0,
                             apply_scale_options="FBX_SCALE_NONE", axis_forward="-Z", axis_up="Y",
                             mesh_smooth_type="FACE", use_tspace=True, add_leaf_bones=False, bake_anim=False)


def measure_cupola(turret):
    """Cupola top: a high percentile of the vertex heights inside the cupola circle (skips periscope tips)."""
    centre = CUPOLAS[turret]["centre"]
    bpy.ops.import_scene.fbx(filepath=SOURCE + turret + ".fbx")
    heights = []
    for obj in [o for o in bpy.data.objects if o.type == "MESH"]:
        evaluated = obj.evaluated_get(bpy.context.evaluated_depsgraph_get())
        mesh = evaluated.to_mesh()
        for vertex in mesh.vertices:
            p = obj.matrix_world @ vertex.co
            if math.hypot(p.x - centre[0], p.y - centre[1]) <= CUPOLA_RADIUS:
                heights.append(p.z)
        evaluated.to_mesh_clear()
    heights.sort()
    top = heights[int(len(heights) * 0.9)] if heights else 0.0
    return Vector((centre[0], centre[1], top)), len(heights)


def preview(turret, lamp_location):
    scene = bpy.context.scene
    lamp = bpy.data.objects.get("SM_SperberLamp")
    lamp.location = lamp_location
    lamp.rotation_euler = (0.0, math.radians(LAMP_PITCH_DOWN_DEGREES), 0.0)
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.color_type = "MATERIAL"
    scene.render.resolution_x = 900
    scene.render.resolution_y = 600
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    scene.collection.objects.link(cam)
    scene.camera = cam
    cam.location = lamp_location + Vector((-3.2, 3.4, 2.0))
    direction = lamp_location + Vector((1.5, 0, -0.4)) - cam.location
    cam.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    scene.render.filepath = OUT_DIR + "preview_" + turret + ".png"
    bpy.ops.render.render(write_still=True)


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    reset()
    export_fbx(build_searchlight_beam(), OUT_DIR + "SM_SearchlightBeam.fbx")
    reset()
    export_fbx(build_sperber_lamp(), OUT_DIR + "SM_SperberLamp.fbx")
    placements = {}
    for turret, spec in CUPOLAS.items():
        reset()
        top, count = measure_cupola(turret)
        build_sperber_lamp()
        preview(turret, top)
        # Unreal mesh space: centimetres, Y flipped (the Unreal FBX export mirrors Y into Blender).
        placements[turret] = {"asset": spec["asset"], "location_cm": [round(top.x * 100, 2), round(-top.y * 100, 2),
                                                                       round(top.z * 100, 2)],
                              "pitch_degrees": -LAMP_PITCH_DOWN_DEGREES, "cupola_vertices": count}
        print("LAMP_BEAMS placement", turret, placements[turret])
    with open(OUT_DIR + "placements.json", "w") as handle:
        json.dump(placements, handle, indent=1)
    print("LAMP_BEAMS done")


main()
