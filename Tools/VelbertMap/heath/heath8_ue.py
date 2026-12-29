"""Round 8 into Unreal. HEATH8=trial: Heath/TrialR8 with three strengths of the broom and oak materials. HEATH8=live (window only): same names as today, strength from pick8.json {"broom": 1..3, "oak": 1..3}.
Changes in the live folder: 4 broom meshes, 3 crusts, the material slot of 3 oaks; new MI_VEL_Broom, MI_VEL_Oak. Resumable. Report: round8_ue_<mode>.json"""
import json
import os
import sys
import time

import unreal

sys.dont_write_bytecode = True
sys.path[:0] = ['D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath', 'D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/landmarks', 'D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap']
import heath_ue as h  # noqa: E402

MODE, LIVE, OUT = os.environ.get('HEATH8', 'trial'), h.HOME, h.OUT
if MODE == 'trial':
    h.HOME += '/TrialR8'
F, W = h.HOME + '/', json.load(open(OUT + 'round8.json'))
BROOM, OAK = {1: 1.5, 2: 2.2, 3: 3.0}, {1: 0.72, 2: 0.52, 3: 0.36}          # times the tint of MI_VEL_Plants and MI_VEL_Wood
OAKS = ['SM_VEL_Tree_Oak_' + q for q in 'abc']
mel, left, new, rep, tints = unreal.MaterialEditingLibrary, [], [], {}, {}
_save = h.save


def save(o):
    n = o.get_outermost().get_name().rsplit('/', 1)[-1]
    if not (n in W or n in OAKS or n.startswith(('MI_VEL_Broom', 'MI_VEL_Oak'))):
        raise RuntimeError('another asset would be saved: ' + n)
    _save(o)


h.save = save


def step(asset, sources, make):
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


def tinted(name, source, names, k, hue):
    """Copy of a live instance; the named colours times k and a hue."""
    p, src = F + 'Materials/' + name, unreal.load_asset(LIVE + '/Materials/' + source)

    def make():
        mi = unreal.load_asset(p) if h.EAL.does_asset_exist(p) else h.EAL.duplicate_asset(LIVE + '/Materials/' + source, p)
        for q in names:
            c = mel.get_material_instance_vector_parameter_value(src, q)
            v = [a * k * b for a, b in zip((c.r, c.g, c.b), hue)]
            mel.set_material_instance_vector_parameter_value(mi, q, unreal.LinearColor(*v, 1.0))
            tints[name + ' ' + q] = [round(a, 3) for a in v]
        mel.update_material_instance(mi)
        save(mi)
    step('Materials/' + name, [json.dumps([source, names, k, hue])], make)


pick = {'broom': 2, 'oak': 2} if MODE == 'trial' else json.load(open(OUT + 'pick8.json'))
for i in (1, 2, 3) if MODE == 'trial' else (0,):
    tinted('MI_VEL_Broom%s' % (i or ''), 'MI_VEL_Plants', ('TintA', 'TintB'), BROOM[i or pick['broom']], (1.0, 0.97, 0.88))
    tinted('MI_VEL_Oak%s' % (i or ''), 'MI_VEL_Wood', ('RockTint',), OAK[i or pick['oak']], (1.0, 0.95, 0.87))
s = str(pick['broom']) if MODE == 'trial' else ''
mats = {'MI_VEL_Plants': unreal.load_asset(F + 'Materials/MI_VEL_Broom' + s), 'MI_VEL_RadCrust': unreal.load_asset(LIVE + '/Materials/MI_VEL_RadCrust')}
if not all(mats.values()):
    raise RuntimeError('a material is missing')
unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
for n, w in W.items():
    src = OUT + 'fbx8/%s.fbx' % n

    def piece():
        r = rep[n] = h.mesh(src, n, mats, [] if w['kind'] == 'plant' else [(0.4, 0.14), (0.15, 0.05)], collision=False, df=False)
        if not r or max(abs(a - b) for k in ('min', 'max') for a, b in zip(r[k], w[k])) > 2 or not 0.97 * w['real'] <= r['tris'][0] <= w['real'] or r['slots'] != w['slots']:
            h.fail('differs from Blender', n, r, w)
    step('Meshes/' + n, [src, 'm' + s], piece)
unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
if MODE == 'live':
    oak = unreal.load_asset(F + 'Materials/MI_VEL_Oak')
    for n in OAKS:
        def paint():
            m = unreal.load_asset(F + 'Meshes/' + n)
            if [str(q.get_editor_property('material_slot_name')) for q in m.static_materials] != ['MI_VEL_Wood']:
                h.fail('slots', n)
                return
            m.set_material(0, oak)
            save(m)
        step('Meshes/' + n, ['oak round 8', json.dumps(OAK[pick['oak']])], paint)
h.write_report('round8_ue_%s.json' % MODE, dict(meshes=rep, tints=tints, new=new, left=left))
h.log('R8', MODE, 'written', len(new), 'LEFT', len(left), left[:6], 'problems', len(h.failures), tints)
