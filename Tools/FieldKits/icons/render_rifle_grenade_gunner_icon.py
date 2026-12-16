"""Cycles render of the Rifle-Grenade Gunner kit's rifleman for its research icon (PBR icon pipeline, BarrageIcons
rig), with render_roof_shrapnel_icon.py's import, material and camera code (its main() is left out).

Loads the game meshes from export_rifle_grenade_gunner_icon_meshes.py (Saved/FieldKits/RifleGrenadeGunner/IconMeshes):
the rifleman at the volley's fire frame, his Schiessbecher Kar98k and a slice of the StuG III engine deck under him.
Writes a transparent PNG and <name>_points.json with the cup's muzzle and a point ahead along the rifle, in pixels.

  blender.exe -b --factory-startup --python render_rifle_grenade_gunner_icon.py -- <out_dir> [samples] [res]
"""
import json
import os
import sys
from pathlib import Path

import bpy
from bpy_extras.object_utils import world_to_camera_view
from mathutils import Vector

HERE = Path(__file__).resolve().parent
_SOURCE = (HERE / "render_roof_shrapnel_icon.py").read_text(encoding="utf-8")
shared = {"__name__": "roof_shrapnel_icon_render_helpers"}
exec(compile(_SOURCE[:_SOURCE.rindex("\nmain()")], "render_roof_shrapnel_icon.py", "exec"), shared)  # noqa: S102
lib = shared["lib"]

MESHES = "D:/UE5Projects/RTS_Survival/Saved/FieldKits/RifleGrenadeGunner/IconMeshes"
TEX = MESHES + "/tex"
shared["MESHES"] = MESHES
shared["TEX"] = TEX
# Front three-quarter from the rifleman's left, so his face, the raised rifle and the cup read; the deck slice is the
# deck is left out (roof_cut 0: the hull lands under the rig's ground catcher, and the raised rifle reads alone). target: cm in gunner space (feet at 0); scale: ortho width in metres.
shared["KITS"] = {
    "rifle": dict(azimuth=-62.0, elevation=20.0, scale=3.1, target=(25.0, 0.0, 120.0), roof_cut=0.0,
                  pivot=(0.0, 0.0, 0.0)),
}
# The exported slot textures that the rifle's master material samples as base colour. The soldier's GerSoldierAtlas is
# an ID mask (his camo is mixed in the material), so he gets a plain field-grey paint instead.
UNIFORM = (0.13, 0.135, 0.11)
TEXTURES = {
    "rifle_WeaponMesh": ("T_Ger_InfWeapons_Base_atlas", "T_Ger_InfWeapons_Normal_Atlas", 0.5, 0.3),
}
_generic_material_for = shared["material_for"]


def material_for(obj_name, label, textures, fallbacks):
    if obj_name == "rifle_soldier":
        return lib.mat_paint("FieldGrey", UNIFORM, lo=0.6, hi=0.8, wear_metal=(0.2, 0.2, 0.2))
    if obj_name in TEXTURES:
        base, normal, rough, metal = TEXTURES[obj_name]
        return shared["textured"](obj_name, os.path.join(TEX, base + ".png"), os.path.join(TEX, normal + ".png"),
                                  rough=rough, metal=metal)
    return _generic_material_for(obj_name, label, textures, fallbacks)


shared["material_for"] = material_for


def cut_roof(obj, centre, radius):
    """Keeps the deck faces with a corner within radius (xy) of his feet: the StuG's engine deck is a few large
    polygons whose centres lie outside any small radius, so the shrapnel icon's centre test drops the deck itself."""
    import bmesh
    mesh = bmesh.new()
    mesh.from_mesh(obj.data)
    doomed = [face for face in mesh.faces
              if min((Vector((v.co.x, v.co.y)) - centre).length for v in face.verts) > radius]
    bmesh.ops.delete(mesh, geom=doomed, context="FACES")
    mesh.to_mesh(obj.data)
    mesh.free()


shared["cut_roof"] = cut_roof


def write_points(out_dir, name):
    scene = bpy.context.scene
    bpy.context.view_layer.update()
    res = scene.render.resolution_x
    values = [float(v) for v in open(os.path.join(MESHES, "muzzle.txt"), encoding="utf-8").read().split()]
    # Unreal cm into the OBJ's Blender metres (x, -y, z).
    muzzle = Vector((values[0] / 100, -values[1] / 100, values[2] / 100))
    ahead = Vector((values[3] / 100, -values[4] / 100, values[5] / 100))

    def pixel(point):
        ndc = world_to_camera_view(scene, shared["BUILT"]["camera"], point)
        return [ndc.x * res, (1.0 - ndc.y) * res]

    points = {"res": res, "muzzles": [pixel(muzzle)], "forward": [pixel(ahead)]}
    with open(os.path.join(out_dir, name + "_points.json"), "w", encoding="utf-8") as handle:
        json.dump(points, handle, indent=1)
    print("RIFLE_GRENADE_ICON points", points)


def main():
    arguments = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    name = "RifleGrenadeGunner"
    lib.run(name, shared["build"]("rifle"), rim=(1.0, 0.55, 0.3))
    write_points(arguments[0], name)


main()
