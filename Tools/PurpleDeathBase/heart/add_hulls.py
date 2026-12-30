"""Writes SM_PD_LivingHeart.fbx again with its collision hulls beside it (UCX_...).   blender.exe --background living_heart.blend --python add_hulls.py"""
import json, os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(HERE, "sketch"))
import bpy, numpy as np
import lib; from lib import *
OUT = r"D:\UE5Projects\RTS_Survival\Saved\PurpleFaction\base\heart"
info = json.load(open(os.path.join(OUT, "manifest.json"))); objects = [bpy.data.objects["SM_PD_LivingHeart"]]
for i, points in enumerate(info["hulls"]):
    o = L.hull("UCX_SM_PD_LivingHeart_%02d" % i, np.array(points) / 100 * (1, -1, 1), 26); o.name = "UCX_SM_PD_LivingHeart_%02d" % i; objects.append(o)
L.export_fbx(os.path.join(OUT, "fbx", "SM_PD_LivingHeart.fbx"), objects); print("HULLS_DONE", len(objects) - 1)
