"""Fresh process, saves nothing: are the round 8 files the newest ones, with the right material, and do the Blueprints that use them spawn whole? HEATH8=trial|live -> prove8_<mode>.json"""
import hashlib, json, os, sys
import unreal
sys.dont_write_bytecode = True
sys.path[:0] = ['D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath', 'D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/landmarks', 'D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap']
import heath_ue as h
MODE, LIVE, OUT = os.environ.get('HEATH8', 'trial'), h.HOME + '/', h.OUT
F, W, bad = LIVE + ('TrialR8/' if MODE == 'trial' else ''), json.load(open(OUT + 'round8.json')), []
broom, oak = 'MI_VEL_Broom' + ('2' if MODE == 'trial' else ''), 'MI_VEL_Oak'
want = {n: (F + 'Meshes/', F + 'Materials/' + broom if w['kind'] == 'plant' else LIVE + 'Materials/MI_VEL_RadCrust') for n, w in W.items()}
if MODE == 'live':
    want.update({'SM_VEL_Tree_Oak_' + q: (F + 'Meshes/', F + 'Materials/' + oak) for q in 'abc'})
for n, (folder, mat) in want.items():
    m = unreal.load_asset(folder + n)
    if m is None:
        bad.append((n, 'missing'))
        continue
    got = [s.get_editor_property('material_interface') for s in m.static_materials]
    if len(got) != 1 or got[0] is None or got[0].get_path_name().split('.')[0] != mat:
        bad.append((n, 'material', [g and g.get_path_name() for g in got]))
    if n in W:
        t = m.get_num_triangles(0)
        if not 0.97 * W[n]['real'] <= t <= W[n]['real']:
            bad.append((n, 'triangles', t, W[n]['real']))
        if os.path.getmtime(h.disk(folder + n)) < os.path.getmtime(OUT + 'fbx8/%s.fbx' % n):
            bad.append((n, 'older than its source'))
if MODE == 'live':                                        # the classes on the map
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for c in ('BP_VEL_Veg_Broom', 'BP_VEL_RadCrust_a', 'BP_VEL_RadCrust_b', 'BP_VEL_RadCrust_c', 'BP_VEL_Tree_Oak_a', 'BP_VEL_Tree_Oak_b', 'BP_VEL_Tree_Oak_c'):
        a = eas.spawn_actor_from_class(unreal.EditorAssetLibrary.load_blueprint_class(LIVE + c), unreal.Vector(0, 0, 0))
        parts = [q for q in a.get_components_by_class(unreal.StaticMeshComponent) if q.static_mesh]
        names = sorted({q.static_mesh.get_name() for q in parts})
        if not parts or not all(q in want for q in names):
            bad.append((c, 'parts', names))
        for q in parts:
            for m in q.get_materials():
                if m is None or m.get_path_name().split('.')[0] != want.get(q.static_mesh.get_name(), (0, ''))[1]:
                    bad.append((c, 'material', m and m.get_path_name()))
        eas.destroy_actor(a)
json.dump(dict(mode=MODE, checked=sorted(want), bad=bad), open(OUT + 'prove8_%s.json' % MODE, 'w'), indent=1)
h.log('PROVE8', MODE, 'meshes', len(want), 'bad', len(bad), bad[:6])
