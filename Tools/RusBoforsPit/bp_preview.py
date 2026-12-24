"""Workbench preview of the production meshes with the gun: Saved/RusBoforsPit/production/preview_*.png"""
import bpy, os, math
from mathutils import Vector
P = "D:/UE5Projects/RTS_Survival/Saved/RusBoforsPit/production/"
GUN = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/InfantryAnimations/TeamWeaponCrew/D_Refined/PitSources/RusBoforsPit/gun.obj"
COL = {"BP_Conc": (.42, .41, .38, 1), "BP_ConcDark": (.27, .27, .25, 1), "BP_Steel": (.16, .2, .15, 1), "BP_Brass": (.7, .5, .15, 1), "BP_Paint": (.55, .04, .03, 1), "BP_Wood": (.35, .24, .13, 1)}
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
def load(n):
    before = set(bpy.data.objects); bpy.ops.import_scene.fbx(filepath=P + n + ".fbx")
    new = [o for o in bpy.data.objects if o not in before]
    for o in new:
        if o.name.startswith("UCX"): o.hide_render = True
    return [o for o in new if not o.name.startswith("UCX")]
sets = {n: load(n) for n in ("SM_RusBoforsPit", "SM_RusBoforsPit_At66", "SM_RusBoforsPit_At33")}
tt = load("SM_RusBoforsPit_Turntable")
bpy.ops.wm.obj_import(filepath=GUN, forward_axis="Y", up_axis="Z"); gun = bpy.context.selected_objects
sz = max(max(o.dimensions) for o in gun)
for o in gun:
    if sz > 50: o.scale = [v * .01 for v in o.scale]
yaw = math.radians(-25)
for o in tt + gun:
    o.location.z += .70; o.rotation_mode = "XYZ"; o.rotation_euler.z += yaw
for m in bpy.data.materials:
    m.diffuse_color = COL.get(m.name.split(".")[0], (.2, .25, .17, 1))
bpy.ops.mesh.primitive_plane_add(size=40)
sc.render.engine = "BLENDER_WORKBENCH"; s = sc.display.shading; s.light = "STUDIO"; s.color_type = "MATERIAL"; s.show_cavity = True; s.show_shadows = True
sc.render.resolution_x, sc.render.resolution_y = 1000, 700
cam = bpy.data.objects.new("c", bpy.data.cameras.new("c")); sc.collection.objects.link(cam); sc.camera = cam; cam.data.lens = 40
def shot(name, which, loc, at):
    for n, os_ in sets.items():
        for o in os_: o.hide_render = n != which
    cam.location = loc; cam.rotation_euler = (Vector(at) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
    sc.render.filepath = P + "preview_" + name + ".png"; bpy.ops.render.render(write_still=True)
shot("rts", "SM_RusBoforsPit", (8.5, -8, 10.5), (0, 0, .4)); shot("low", "SM_RusBoforsPit", (12, -4, 3.6), (0, 0, .7))
shot("rear", "SM_RusBoforsPit", (-9, 5, 6.5), (0, 0, .6)); shot("crate", "SM_RusBoforsPit", (-3.6, 4.6, 3.8), (-1, 1, .9))
shot("at66", "SM_RusBoforsPit_At66", (8.5, -8, 9.5), (0, 0, .4)); shot("at33", "SM_RusBoforsPit_At33", (8.5, -8, 9.5), (0, 0, .4))
