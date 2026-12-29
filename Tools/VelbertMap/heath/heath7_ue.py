"""Round 7 into Unreal: walls _n7, oaks, torn paving, and the look of the cap. HEATH7=trial writes everything to Heath/TrialR7 (own instances of the cap); HEATH7=live to the live folder (window only).
Resumable by the hash of each source, as heath6_ue.py. Report: round7_ue_<mode>.json"""
import json
import os
import sys
import time

import unreal

sys.dont_write_bytecode = True
sys.path[:0] = ['D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath', 'D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/landmarks', 'D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap']
import heath_ue as h  # noqa: E402

MODE, LIVE, OUT = os.environ.get('HEATH7', 'trial'), h.HOME, h.OUT
if MODE == 'trial':
    h.HOME += '/TrialR7'
F = h.HOME + '/'
W7, X7 = json.load(open(OUT + 'walls7.json')), json.load(open(OUT + 'extra7.json'))
SHIFT = json.load(open(OUT + 'cap7.json'))                 # {'GroundShift': cm inland}
MINE = {'MI_VEL_Cap', 'MI_VEL_Wall6A', 'MI_VEL_Wall6B'}
_save = h.save


def save(o):
    n = o.get_outermost().get_name().rsplit('/', 1)[-1]
    if not (n in MINE or n.endswith('_n7') or n.replace('BP_', 'SM_', 1) in X7):
        raise RuntimeError('an older asset would be saved: ' + n)
    _save(o)


h.save = save
left, new, rep = [], [], {}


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


T = lambda n, k: unreal.load_asset(LIVE + '/Textures/T_VEL_Heath_%s_%s' % (n, k))      # noqa: E731
L = lambda n, own=False: unreal.load_asset((F if own else LIVE + '/') + 'Materials/' + n)      # noqa: E731
step('Materials/MI_VEL_Cap', [json.dumps(SHIFT)], lambda: h.instance('MI_VEL_Cap', L('M_VEL_Cap'), None, dict(GroundShift=SHIFT['GroundShift'])))
for s in 'AB':                                                # same values as round 6, only the turf's place of colour moves with the cap
    par, vec = dict(GroundShift=SHIFT['GroundShift'], TopShade=0.85, RimShade=0.7, DustAmount=0.25), dict(RockTint=(0.86, 0.835, 0.80))
    step('Materials/MI_VEL_Wall6' + s, [json.dumps([par, vec])], lambda: h.instance('MI_VEL_Wall6' + s, L('M_VEL_Rock'), {k: T('Strata' + s, k) for k in ('BC', 'N', 'ORM')}, par, vec))
mi = {'MI_VEL_StrataA': L('MI_VEL_Wall6A', True), 'MI_VEL_StrataB': L('MI_VEL_Wall6B', True), 'MI_VEL_Cap': L('MI_VEL_Cap', True), 'MI_VEL_Lip': L('MI_VEL_Lip'), 'MI_VEL_Mats': L('MI_VEL_Mats')}
loose = {'MI_VEL_StrataA': L('MI_VEL_StrataA'), 'MI_VEL_Wood': L('MI_VEL_Wood')}
if not all(mi.values()) or not all(loose.values()):
    raise RuntimeError('a material is missing')


def close(n, r, w):
    if r and (r['hulls'] != w['hulls'] or max(abs(a - b) for k in ('min', 'max') for a, b in zip(r[k], w[k])) > 2):
        h.fail('differs from Blender', n, r, w)
    if r and (not 0.97 * w['real'] <= r['tris'][0] <= w['real'] or r['slots'] != [q for q in w['slots'] if not (q == 'MI_VEL_StrataB' and w.get('sheet') == 'A')]):
        h.fail('triangles or slots', n, r, w['real'], w['slots'])


unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
used = sorted({p['mesh'] for p in json.load(open(OUT + 'wall_places7.json')) if p['mesh'].endswith('_n7')})
for n in used:
    w, f, src = W7[n], n.replace('_Wall_', '_Fringe_'), OUT + 'fbx7/%s.fbx'

    def wall():
        rep[n] = h.mesh(src % n, n, mi, [(1620 / w['real'], 0.42), (420 / w['real'], 0.14)])
        close(n, rep[n], w)

    def fringe():
        rep[f] = h.mesh(src % f, f, mi, [(0.5, 0.10)], collision=False, df=False)
        close(f, rep[f], W7[f])
    step('Meshes/' + n, [src % n], wall)
    step('Meshes/' + f, [src % f], fringe)
    bp = n.replace('SM_', 'BP_', 1)
    step(bp, ['v1'], lambda: h.blueprint(bp, dict(Rock=dict(mesh=unreal.load_asset(F + 'Meshes/' + n)), Fringe=dict(mesh=unreal.load_asset(F + 'Meshes/' + f), solid=False, shadow=False, draw=16000))))
for n, w in X7.items():
    src, oak = OUT + 'fbx7/%s.fbx' % n, 'Oak' in n

    def piece():
        rep[n] = h.mesh(src, n, loose, [(0.5, 0.35), (0.22, 0.16), (0.10, 0.07)] if oak else [(0.4, 0.14)])
        close(n, rep[n], w)
    step('Meshes/' + n, [src], piece)
    bp = n.replace('SM_', 'BP_', 1)
    step(bp, ['v1'], lambda: h.blueprint(bp, {'Wood' if oak else 'Rock': dict(mesh=unreal.load_asset(F + 'Meshes/' + n), draw=0 if oak else 16000)}))
unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
p = OUT + 'round7_ue_%s.json' % MODE
old = json.load(open(p))['meshes'] if os.path.exists(p) else {}
h.write_report('round7_ue_%s.json' % MODE, dict(meshes=dict(old, **rep), new=new, left=left))
h.log('R7', MODE, 'written', len(new), 'LEFT', len(left), left[:6], 'problems', len(h.failures))
