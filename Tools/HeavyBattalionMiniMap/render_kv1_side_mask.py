"""Blender job: orthographic side-view silhouette of the project's KV-1 (reference for the minimap icon proportions).

Run:  blender.exe -b "D:/Blender/BlenderProjects/BlenderTanks/(KADO-3D)/(RUSSIAN)/KV-1/KV1.blend" --python render_kv1_side_mask.py
Writes Reference/kv1_side_mask.png (white silhouette, transparent) and Reference/kv1_side_shaded.png (Workbench shading).
Never saves the .blend. Note: in KV1.blend the turret mesh sits at the world origin (inside the hull; UE attaches it by
socket), so these renders show the hull and running gear only. Turret: x -175..117, 97 cm tall, ring centre about
x +38 on the hull (front = +X, screen right); its long barrel is the F-32/ZiS-5, the icon draws the short L-11. The icon script (make_heavy_battalion_minimap_icon.py) does not need Blender; the mask is only
used to check that the drawn proportions match the real tank.
"""
import os

import bpy
import mathutils

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "Reference")
RES = 1024


def mesh_bounds():
    lo = mathutils.Vector((1e9, 1e9, 1e9))
    hi = -lo
    for obj in bpy.context.scene.objects:
        if obj.type != "MESH" or obj.hide_render:
            continue
        for corner in obj.bound_box:
            world = obj.matrix_world @ mathutils.Vector(corner)
            lo = mathutils.Vector(map(min, lo, world))
            hi = mathutils.Vector(map(max, hi, world))
    return lo, hi


def setup_camera(lo, hi):
    centre = (lo + hi) / 2
    cam_data = bpy.data.cameras.new("IconCam")
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = max(hi.x - lo.x, hi.z - lo.z) * 1.08
    cam = bpy.data.objects.new("IconCam", cam_data)
    bpy.context.scene.collection.objects.link(cam)
    # Looking along +Y from the -Y side: +X is screen right.
    cam.location = (centre.x, lo.y - 2000.0, centre.z)
    cam.rotation_euler = (1.5707963, 0.0, 0.0)
    cam_data.clip_end = 10000.0
    bpy.context.scene.camera = cam


def render(path, flat):
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.render.resolution_x = RES
    scene.render.resolution_y = RES
    scene.render.film_transparent = True
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    shading = scene.display.shading
    shading.light = "FLAT" if flat else "STUDIO"
    shading.color_type = "SINGLE"
    shading.single_color = (1.0, 1.0, 1.0) if flat else (0.8, 0.8, 0.8)
    shading.show_shadows = False
    shading.show_cavity = not flat
    scene.view_settings.view_transform = "Standard"
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


def main():
    os.makedirs(OUT, exist_ok=True)
    lo, hi = mesh_bounds()
    print("KV1_BOUNDS", tuple(round(v, 1) for v in lo), tuple(round(v, 1) for v in hi))
    setup_camera(lo, hi)
    render(os.path.join(OUT, "kv1_side_mask.png"), True)
    render(os.path.join(OUT, "kv1_side_shaded.png"), False)


main()
