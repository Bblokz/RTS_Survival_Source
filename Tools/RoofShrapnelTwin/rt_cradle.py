"""Blender: the twin roof shrapnel cannon's cradle plate (SM_RoofShrapnelTwin_Cradle), centred on its origin, in cm,
on atlas tile 10 (dark olive) of T_RoofShrapnel_BC. Same size as concept RH_B: ties the two 0.55 slides.
Run: D:/Blender/BlenderSoftware/5/Blender5.0.exe -b --factory-startup -P rt_cradle.py"""
import os
SRC = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "RoofShrapnelHeavy", "rh_concepts.py")
exec(open(SRC).read().split("# ---------------------------------------------------------------- scene parts")[0])
OUT_DIR = "D:/UE5Projects/RTS_Survival/Saved/RoofShrapnelTwin/"
os.makedirs(OUT_DIR, exist_ok=True)
SCALE = .55
reset()
box((0, 0, 0), (10, 2 * (28 * SCALE + 4) + 40, 10), 10, .6)
bpy.ops.object.select_all(action="SELECT")
bpy.ops.export_scene.fbx(filepath=OUT_DIR + "SM_RoofShrapnelTwin_Cradle.fbx", use_selection=True, object_types={"MESH"},
                         global_scale=1.0, apply_unit_scale=True, apply_scale_options="FBX_SCALE_NONE", axis_forward="X",
                         axis_up="Z", mesh_smooth_type="FACE", use_tspace=False, bake_anim=False, use_mesh_modifiers=True)
print("RT_CRADLE written")
