"""Wall kit into Unreal: textures, M_VEL_Rock, instances, meshes with hulls and LODs. Report: walls_ue.json
Resumable: only what changed, and never a file that another process holds; run again until 'LEFT 0'."""
import json
import sys
import time

import unreal

sys.dont_write_bytecode = True
sys.path[:0] = ['D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath', 'D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/landmarks', 'D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap']
import heath_ue as h  # noqa: E402

left, new = [], []
F = h.HOME + '/'


def step(asset, sources, make):
    """Runs make() if the asset is out of date and free."""
    key = h.todo(F + asset, *sources)
    if key is None:
        return
    if key == 'held':
        left.append(asset)
        return
    t0 = time.time() - 2
    make()
    h.done(F + asset, key, t0)
    new.append(asset)


for n in ('StrataA', 'StrataB', 'Scree', 'Plants'):
    for k in ('BC', 'N', 'ORM'):
        png = h.OUT + 'tex/T_VEL_Heath_%s_%s.png' % (n, k)
        step('Textures/T_VEL_Heath_%s_%s' % (n, k), [png], (lambda: h.plant_textures((k,))) if n == 'Plants' else (lambda: h.texture(png, 'T_VEL_Heath_%s_%s' % (n, k), k)))
T = lambda n, k: unreal.load_asset(F + 'Textures/T_VEL_Heath_%s_%s' % (n, k))      # noqa: E731
code = json.dumps([h.SHADE, h.SCALARS, h.VECTORS, 'GroundShift 2', 'LZ 1'])
step('Materials/M_VEL_Rock', [code], lambda: h.rock_master(T('StrataA', 'BC'), T('StrataA', 'N'), T('StrataA', 'ORM')))
m = unreal.load_asset(F + 'Materials/M_VEL_Rock')
# loose stones, banks and rims are darker and mossier than the fresh faces of the walls; only the walls shift their ground colour
LOOK = dict(StrataA=(dict(MossAmount=1.0, TopShade=0.45), dict(RockTint=(0.68, 0.66, 0.62))), StrataB=(dict(MossAmount=1.0, TopShade=0.45), dict(RockTint=(0.72, 0.68, 0.62))), Scree=(dict(DustAmount=0.35, ContactHeight=12.0), {}),
            WallA=(dict(GroundShift=450.0, TopShade=0.85, RimShade=0.7, DustAmount=0.25), dict(RockTint=(0.86, 0.835, 0.80))), WallB=(dict(GroundShift=450.0, TopShade=0.85, RimShade=0.7, DustAmount=0.25), dict(RockTint=(0.86, 0.835, 0.80))))
for n, (par, vec) in LOOK.items():
    t = n.replace('Wall', 'Strata')
    step('Materials/MI_VEL_' + n, [json.dumps([par, vec])], lambda: h.instance('MI_VEL_' + n, m, {k: T(t, k) for k in ('BC', 'N', 'ORM')}, par, vec))
PL = (dict(RootOcclusion=0.35, Specular=0.14, WindSpeed=1.0, WindStrength=6.0), dict(TintA=(0.86, 0.83, 0.78), TintB=(1.10, 1.05, 0.98)))
step('Materials/MI_VEL_Plants', [json.dumps(PL)], lambda: h.instance('MI_VEL_Plants', h.plant_master(), {'Atlas': T('Plants', 'BC'), 'AtlasNormal': T('Plants', 'N'), 'ORM': T('Plants', 'ORM')}, *PL))
mi = {n: unreal.load_asset(F + 'Materials/' + n) for n in ('MI_VEL_StrataA', 'MI_VEL_StrataB', 'MI_VEL_Scree', 'MI_VEL_Plants')}
want = json.load(open(h.OUT + 'walls.json'))
rep = {}


def wall_lods(tris):
    """A wall piece is 0.27 of the screen at the widest play zoom (52 m): 1,500 triangles there, under 400 from about 100 m."""
    return [(1500 / tris, 0.42), (380 / tris, 0.14)]


unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
for n, w in want.items():
    fbx = h.OUT + 'fbx/%s.fbx' % n

    def go():
        if w.get('fringe'):
            rep[n] = h.mesh(fbx, n, mi, [(0.45, 0.10)], collision=False, df=False)
            return
        r = rep[n] = h.mesh(fbx, n, mi, wall_lods(w['tris']) if '_Wall_' in n else [(0.5, 0.35), (0.2, 0.16), (0.08, 0.07)] if w['tris'] > 2000 else [(0.4, 0.12)] if w['tris'] > 600 else [])
        if r and (r['hulls'] != w['hulls'] or max(abs(a - b) for k in ('min', 'max') for a, b in zip(r[k], w[k])) > 2):
            h.fail('differs from Blender', n, r, w)
    step('Meshes/' + n, [fbx], go)
unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
M = F + 'Meshes/'
wall = {'MI_VEL_StrataA': unreal.load_asset(F + 'Materials/MI_VEL_WallA'), 'MI_VEL_StrataB': unreal.load_asset(F + 'Materials/MI_VEL_WallB')}


def old_lods(me):
    return me.get_num_lods() != 3 or me.get_num_triangles(1) > 1650 or me.get_num_triangles(2) > 420


def dress(me):
    for i, q in enumerate(me.get_editor_property('static_materials')):
        w = wall.get(q.material_interface.get_name()) if q.material_interface else None
        if w:
            me.set_material(i, w)
    if old_lods(me):
        h.set_lods(me, wall_lods(me.get_num_triangles(0)))
    h.save(me)
    rep.setdefault(me.get_name(), {})['lods'] = [me.get_num_triangles(i) for i in range(me.get_num_lods())]


for n in want:                                                          # wall faces get their own two instances
    if '_Wall_' in n and h.EAL.does_asset_exist(M + n) and all(wall.values()):
        held = h.todo(M + n, 'dress') == 'held'                             # before loading: a loaded package is held by this process itself
        me = unreal.load_asset(M + n)
        if old_lods(me) or any(q.material_interface and q.material_interface.get_name() in wall for q in me.get_editor_property('static_materials')):
            if held:                                                    # not through step(): the note about the FBX stays valid
                left.append('Meshes/' + n)
            else:
                dress(me)
                new.append('Meshes/' + n)
for n in want:                                                          # an existing Blueprint finds a new mesh by its path: nothing to do
    bp = n.replace('SM_', 'BP_', 1)
    if '_Fringe_' in n or h.EAL.does_asset_exist(F + bp):
        continue
    c = dict(Rock=dict(mesh=unreal.load_asset(M + n)))
    f = n.replace('_Wall_', '_Fringe_')
    if f != n:
        c['Fringe'] = dict(mesh=unreal.load_asset(M + f), solid=False, shadow=False, draw=16000)
    h.blueprint(bp, c)
h.write_report('walls_ue.json', dict(meshes=rep, new=new, left=left, mb=h.disk_mb()))
h.log('MB', h.disk_mb(), 'written', len(new), 'LEFT', len(left), left[:6])
