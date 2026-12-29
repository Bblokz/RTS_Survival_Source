"""Vertices, triangles, bone share and strip column of the finished meshes as numbers, for plot_moves.py. blender -b --factory-startup --python mesh_out.py"""
import os
import sys

import bpy
import numpy as np

SOURCE = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisDeathSpines/"
OUT = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/units/spines/mesh/"
os.makedirs(OUT, exist_ok=True)
for name in ("Lancet_A", "Lancet_B", "Lancet_C", "Tusk", "Scythe", "Quill", "Bulge_S", "Bulge_L"):
    with bpy.data.libraries.load(SOURCE + "Work/SM_PD_%s.blend" % name) as (src, dst):
        dst.objects = ["SM_PD_" + name]
    mesh = dst.objects[0].data
    mesh.calc_loop_triangles()
    p, t, c = np.empty(len(mesh.vertices) * 3, np.float32), np.empty(len(mesh.loop_triangles) * 3, np.int32), np.empty(len(mesh.vertices), np.float32)
    mesh.vertices.foreach_get("co", p)
    mesh.loop_triangles.foreach_get("vertices", t)
    mesh.attributes["column"].data.foreach_get("value", c)
    print("MESH", name, len(c), len(t) // 3, c.min(), c.max(), [a.name for a in mesh.attributes])
    np.savez_compressed(OUT + name + ".npz", p=p.reshape(-1, 3), t=t.reshape(-1, 3), c=c)
