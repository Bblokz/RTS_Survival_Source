"""Fresh process: loads every class of placement.json, spawns one of each in the commandlet's empty world and measures it; nothing is saved. Report: verify_ue.json"""
import json
import sys

import unreal

sys.dont_write_bytecode = True
OUT = 'V:/RR_Velbert/heath/'
EAL = unreal.EditorAssetLibrary
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
acts = json.load(open(OUT + 'placement_r6.json'))['actors']
kinds = sorted({a['class'] for a in acts})
rep, bad = {}, []
for i, c in enumerate(kinds):
    cls = EAL.load_blueprint_class(c.split('.')[0])
    if not cls:
        bad.append(['no class', c])
        continue
    X = 6000.0 * i
    a = eas.spawn_actor_from_class(cls, unreal.Vector(X, 0, 0))
    comps = a.get_components_by_class(unreal.StaticMeshComponent) + a.get_components_by_class(unreal.InstancedStaticMeshComponent)
    r = dict(cls=cls.get_name(), base=cls.get_super_class().get_name() if hasattr(cls, 'get_super_class') else '', tick=a.is_actor_tick_enabled(), comps=[])
    for k in comps:
        m = k.static_mesh
        if m is None:
            continue
        mats = [k.get_material(j) for j in range(k.get_num_materials())]
        if any(q is None or 'WorldGrid' in q.get_name() for q in mats):
            bad.append(['material', c, k.get_name()])
        r['comps'].append([k.get_name(), m.get_name(), str(k.get_collision_profile_name()), str(k.get_collision_enabled()), k.get_editor_property('can_ever_affect_navigation'), k.get_editor_property('cast_shadow'), [q.get_name() if q else None for q in mats]])
    if not r['comps'] and 'Veg_' not in c:
        bad.append(['no mesh', c])
    if '_Wall_' in c:                                       # does the wall stop a line along the whole piece, from lip to foot?
        mesh = next(k for k in comps if k.get_name().startswith('Rock')).static_mesh
        L = mesh.get_bounding_box().max.x
        miss = 0
        for f in ((0.15, 0.5, 0.8) if 'Out45' in c else (0.15, 0.5, 0.85)):     # a 45 degree corner ends at 0.83 of its width
            for z in (-60.0, -300.0, -700.0):
                hit = unreal.SystemLibrary.line_trace_single_by_profile(world, unreal.Vector(X + L * f, 1500, z), unreal.Vector(X + L * f, -900, z), 'Pawn', False, [], unreal.DrawDebugTrace.NONE, True)
                miss += hit is None
        r['miss'] = miss
        top = unreal.SystemLibrary.line_trace_single_by_profile(world, unreal.Vector(X + L * 0.5, -200, 500), unreal.Vector(X + L * 0.5, -200, -500), 'Pawn', False, [], unreal.DrawDebugTrace.NONE, True)
        r['top_z'] = round(top.to_tuple()[4].z, 1) if top else None
        if miss and '_End' not in c:
            bad.append(['holes in the hull', c, miss])
    rep[c.split('.')[-1]] = r
    eas.destroy_actor(a)
json.dump(dict(classes=rep, bad=bad), open(OUT + 'verify_r6.json', 'w'), indent=1)
unreal.log_warning('HEATH VERIFY classes %d bad %d %s' % (len(rep), len(bad), bad[:12]))
