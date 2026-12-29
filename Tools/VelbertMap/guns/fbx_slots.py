"""Reads every exported FBX back and writes fbx_slots.json: triangles per material name. ue_build.py compares the imported sections with it. Run after vg_export.py.

    blender -b --factory-startup -P fbx_slots.py
"""
import bpy,glob,json,os
import numpy as np
out={}
for p in sorted(glob.glob('V:/RR_Velbert/guns/fbx/SM_VEL_GUN_*.fbx')):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=p)
    n=os.path.basename(p)[:-4]
    me=next(o for o in bpy.data.objects if o.type=='MESH' and not o.name.startswith('UCX')).data
    m=np.zeros(len(me.polygons),np.int32); me.polygons.foreach_get('material_index',m)
    out[n]={me.materials[i].name.split('.')[0]:int(k) for i,k in enumerate(np.bincount(m,minlength=len(me.materials))) if k}
json.dump(out,open('V:/RR_Velbert/guns/fbx_slots.json','w'),indent=1)
print('SLOTS',len(out)); print('SLOTS',{k:v for k,v in out.items() if 'Grave' in k or 'Place3' in k})
