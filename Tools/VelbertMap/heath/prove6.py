"""Fresh process, saves nothing: is every round 6 wall and texture the version on disk in fbx6/ and tex6/ (no mix of old and new)? -> prove6.json"""
import hashlib, json, os, sys
import unreal
sys.dont_write_bytecode = True
sys.path[:0] = ['D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath', 'D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/landmarks', 'D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap']
import heath_ue as h
F, OUT = h.HOME + '/', h.OUT
W, U = json.load(open(OUT + 'walls6.json')), json.load(open(OUT + 'walls6_u6.json'))
used = {p['mesh'] for p in json.load(open(OUT + 'wall_places6.json')) if p['mesh'][-3:] in ('_r6', '_n6')}
names = sorted(used | {n.replace('_Wall_', '_Fringe_') for n in used})
want = {'MI_VEL_StrataA': 'MI_VEL_Wall6A', 'MI_VEL_StrataB': 'MI_VEL_Wall6B'}
bad, told = [], 0
T = json.load(open(OUT + 'tricount6.json'))                # real triangles of walls6.blend; walls6.json counts polygons
state = h._state()
for n in names:
    w = W[n]
    src = OUT + 'fbx6/%s.fbx' % n
    if state.get('Meshes/' + n, state.get(F + 'Meshes/' + n)) != hashlib.sha1(open(src, 'rb').read()).hexdigest():
        bad.append((n, 'not from the newest file'))
    if os.path.getmtime(h.disk(F + 'Meshes/' + n)) < os.path.getmtime(src):
        bad.append((n, 'asset older than its source'))
    m = unreal.load_asset(F + 'Meshes/' + n)
    tris = m.get_num_triangles(0)
    if not 0.97 * T[n] <= tris <= T[n]:
        bad.append((n, 'triangles', tris, T[n]))
    if abs(U[n]['tris'] - w['tris']) > 0.03 * w['tris'] and not 0.97 * U[n]['tris'] <= tris <= U[n]['tris']:
        told += 1                                             # the count alone tells new from old
    x = m.get_bounding_box()
    got = [x.min.x, x.min.y, x.min.z, x.max.x, x.max.y, x.max.z]
    if max(abs(a - b) for a, b in zip(got, w['min'] + w['max'])) > 2:
        bad.append((n, 'bounds', got, w['min'] + w['max']))
    slots = [(str(s.get_editor_property('material_slot_name')), s.get_editor_property('material_interface')) for s in m.static_materials]
    exp = [q for q in w['slots'] if not (q == 'MI_VEL_StrataB' and w.get('sheet') == 'A')]
    if [s for s, _ in slots] != exp or any(i is None or i.get_name() != want.get(s, s) for s, i in slots):
        bad.append((n, 'slots', [(s, i.get_name() if i else None) for s, i in slots], exp))
for k in ('BC', 'N', 'ORM'):
    a = 'Textures/T_VEL_Heath_Mats_' + k
    if state.get(a, state.get(F + a)) != hashlib.sha1(open(OUT + 'tex6/T_VEL_Heath_Mats_%s.png' % k, 'rb').read()).hexdigest():
        bad.append((a, 'not from the newest file'))
ge = unreal.MaterialEditingLibrary
for mi, k, v in (('MI_VEL_Cap', 'GroundShift', 360.0), ('MI_VEL_Lip', 'GroundShift', 360.0), ('MI_VEL_Lip', 'MossAmount', 0.60)):
    q = ge.get_material_instance_scalar_parameter_value(unreal.load_asset(F + 'Materials/' + mi), k)
    if abs(q - v) > 0.01:
        bad.append((mi, k, q, v))
json.dump(dict(meshes=len(names), told_by_count=told, bad=bad), open(OUT + 'prove6.json', 'w'), indent=1)
h.log('PROVE meshes', len(names), 'of which the triangle count alone shows the new version', told, 'bad', len(bad), bad[:6])
