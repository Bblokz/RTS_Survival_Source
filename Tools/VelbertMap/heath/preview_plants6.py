"""A stand of round 6 plants from the game camera, on Blender's stand-in ground: stand_heath, stand_straw, stand_fern and each piece from above. args: <prefix>"""
import math, random, sys, json
import bpy
import numpy as np
from mathutils import Matrix
s = open('D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath/preview6.py', encoding='utf-8').read()
s = s.replace("exec(compile(s, 'preview6', 'exec'))", "")
exec(compile(s, 'p6', 'exec'))
src = globals()['s']
src = src[:src.index('def main():')]
exec(compile(src, 'pw', 'exec'), globals())
prefix = sys.argv[sys.argv.index('--') + 1]
for o in list(bpy.data.objects): bpy.data.objects.remove(o)
plant_material(bpy.data.materials['MI_VEL_Mats'], 'tex6/T_VEL_Heath_Mats')
sc = bpy.context.scene
sc.render.engine = 'BLENDER_EEVEE'; sc.eevee.taa_render_samples = 16; sc.eevee.use_gtao = True; sc.eevee.use_soft_shadows = True; sc.eevee.shadow_cascade_size = '4096'
sc.render.resolution_x, sc.render.resolution_y = 1280, 720
sc.render.image_settings.file_format = 'JPEG'
r = random.Random(4)
SETS = dict(heath=dict(MatA=6, MatB=6, MatC=5, TornA=3, TornB=3, DeadA=2, DeadB=2), straw=dict(A=4, B=4, C=4, DriftA=4, DriftB=4), fern=dict(A=4, B=4, C=4, DriftA=3, DriftB=3, Dead=3))
kind = dict(heath='Heath_', straw='Straw_', fern='Fern_')
for v, per in (('heath', 15), ('straw', 12), ('fern', 9), ('all', 0)):
    for o in list(sc.collection.objects): bpy.data.objects.remove(o)
    ground(0, -120)
    h0 = float(np.load('V:/RR_Velbert/terrain/gen/height.npy')[504, 384]) / 100
    def put(n, x, y, a, k):
        o = bpy.data.objects.new('p', bpy.data.meshes['SM_VEL_Veg_' + n]); o.matrix_world = Matrix.Translation((x, y + 120, h0)) @ Matrix.Rotation(a, 4, 'Z') @ Matrix.Scale(k, 4); sc.collection.objects.link(o)
    if v == 'all':
        names = [m.name[11:] for m in bpy.data.meshes if m.name.startswith('SM_VEL_Veg_')]
        for i, n in enumerate(names): put(n, 6 - (i // 6) * 5.5, 13 - (i % 6) * 5.2, -math.pi / 2, 1)
    else:
        pool = [k for k, w in SETS[v].items() for _ in range(w)]
        for _ in range(int(per * 7.5)):
            x, y = r.uniform(-15, 15), r.uniform(-24, 24)
            if math.sin(x * 0.33 + 1) + math.sin(y * 0.27) + r.gauss(0, 0.4) < -0.45: continue            # stands with bare lanes
            put(kind[v] + r.choice(pool), x, y, -math.pi / 2 + r.gauss(0, 0.7) if v == 'straw' else r.uniform(0, 6.28), r.uniform(0.8, 1.25))
    light_rig.night()
    for q in [o for o in sc.objects if o.type == 'LIGHT']: q.data.shadow_cascade_max_distance = 120; q.data.use_contact_shadow = True
    light_rig.camera((0, 120, h0), arm_m=30, pitch=57, yaw=0)
    sc.render.filepath = OUT + 'pics/%s_%s.jpg' % (prefix, v); bpy.ops.render.render(write_still=True); print('PREVIEW', v, len(sc.collection.objects), flush=True)
