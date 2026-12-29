"""Fresh process, saves nothing: is every round 7 mesh the version of fbx7/, with the right slots, materials and Blueprint, and does each class spawn whole? HEATH7=trial|live -> prove7_<mode>.json"""
import hashlib, json, os, sys
import unreal
sys.dont_write_bytecode = True
sys.path[:0] = ['D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath', 'D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/landmarks', 'D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap']
import heath_ue as h
MODE, LIVE, OUT = os.environ.get('HEATH7', 'trial'), h.HOME + '/', h.OUT
F = LIVE + ('TrialR7/' if MODE == 'trial' else '')
W, X = json.load(open(OUT + 'walls7.json')), json.load(open(OUT + 'extra7.json'))
used = sorted({p['mesh'] for p in json.load(open(OUT + 'wall_places7.json')) if p['mesh'].endswith('_n7')})
own = {'MI_VEL_StrataA': 'MI_VEL_Wall6A', 'MI_VEL_StrataB': 'MI_VEL_Wall6B', 'MI_VEL_Cap': 'MI_VEL_Cap'}
bad, state = [], h._state()
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
for n in used + [u.replace('_Wall_', '_Fringe_') for u in used] + sorted(X):
    w, src, wall = W.get(n) or X[n], OUT + 'fbx7/%s.fbx' % n, n.endswith('_n7')
    if state.get(F + 'Meshes/' + n) != hashlib.sha1(open(src, 'rb').read()).hexdigest() or os.path.getmtime(h.disk(F + 'Meshes/' + n)) < os.path.getmtime(src):
        bad.append((n, 'not from the newest file'))
    m = unreal.load_asset(F + 'Meshes/' + n)
    t = m.get_num_triangles(0)
    if not 0.97 * w['real'] <= t <= w['real']:
        bad.append((n, 'triangles', t, w['real']))
    if wall and '_Wall_' in n and m.get_num_lods() != 3:
        bad.append((n, 'levels', m.get_num_lods()))
    slots = [(str(s.get_editor_property('material_slot_name')), s.get_editor_property('material_interface')) for s in m.static_materials]
    if [s for s, _ in slots] != [q for q in w['slots'] if not (q == 'MI_VEL_StrataB' and w.get('sheet') == 'A')]:
        bad.append((n, 'slots', [s for s, _ in slots]))
    for s, i in slots:
        name = own.get(s, s) if wall else s
        home = F if wall and s in own else LIVE
        if i is None or i.get_path_name() != home + 'Materials/%s.%s' % (name, name):
            bad.append((n, s, i and i.get_path_name()))
for n in used + sorted(X):
    p = F + n.replace('SM_', 'BP_', 1)
    a = eas.spawn_actor_from_class(unreal.EditorAssetLibrary.load_blueprint_class(p), unreal.Vector(0, 0, 0))
    got = sorted(c.static_mesh.get_name() for c in a.get_components_by_class(unreal.StaticMeshComponent) if c.static_mesh)
    if got != sorted([n] + ([n.replace('_Wall_', '_Fringe_')] if '_Wall_' in n else [])) or a.is_actor_tick_enabled():
        bad.append((p, 'parts', got))
    eas.destroy_actor(a)
q = unreal.MaterialEditingLibrary.get_material_instance_scalar_parameter_value(unreal.load_asset(F + 'Materials/MI_VEL_Cap'), 'GroundShift')
if abs(q - json.load(open(OUT + 'cap7.json'))['GroundShift']) > 0.1:
    bad.append(('MI_VEL_Cap', q))
json.dump(dict(mode=MODE, meshes=2 * len(used) + len(X), bad=bad), open(OUT + 'prove7_%s.json' % MODE, 'w'), indent=1)
h.log('PROVE7', MODE, 'meshes', 2 * len(used) + len(X), 'classes', len(used) + len(X), 'bad', len(bad), bad[:6])
