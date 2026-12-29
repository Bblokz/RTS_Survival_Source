"""Climbable Berlin ruins C1-C6: imports their meshes and makes their Blueprints (BP_BerlinRuin_C*).

    sh Source/Tools/BerlinMap/ruinkit/run_climbable_ruin_build.sh          (DebugGame commandlet, CLIMB_ONLY=C1,C2 for some)

1. Import of BerlinRuinKit/Model/Climbable/FBX (legacy importer, as b_slabs_import.py): walls into RuinKit/Meshes, floors, stairs
   and walk surfaces into RuinKit/Meshes/Climbable. CLIMB_IMPORT=0 skips it.
2. ruin_blueprints_build.run(only the C pieces): the kit's own Blueprint, holes, tank breach and falling sections.
3. The floors on top: drawn meshes, URuinWalkMeshComponent per zone and UClimbableRuinComponent with the zones of climbable.json.
Idempotent; touches no other piece and no map. Docs/Environment/BerlinRuinKit.md, "Climbable ruins".
"""
import json
import os

import unreal

TOOLS = 'D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/ruinkit/'
MODEL = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinRuinKit/Model/Climbable/'
KIT = '/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/'
WALLS, PARTS = KIT + 'Meshes', KIT + 'Meshes/Climbable'
LOOK = KIT + 'Falls/DA_BerlinWallFall'
FLOOR_TAG = 'ClimbableRuinFloor'
EAL = unreal.EditorAssetLibrary


def log(message):
    unreal.log_warning('BERLIN_CLIMB ' + message)


def load_script(name, path):
    space = {'__name__': name}
    exec(compile(open(path, encoding='utf-8').read(), path, 'exec'), space)
    return space


def import_meshes(rows):
    library = load_script('b_slabs_library', TOOLS + 'b_slabs_import.py')
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
    try:
        for row in rows.values():
            for name in row['meshes']:
                library['MODEL'], library['HOME'] = MODEL + 'FBX/', WALLS if name == row['wall'] else PARTS
                library['import_mesh'](name)
                info = library['finish_mesh'](name)
                log('mesh ' + json.dumps({k: info[k] for k in ('mesh', 'convex', 'bounds', 'verts', 'materials')}))
                if '_Walk_' in name:
                    keep_exact_hulls(library['HOME'] + '/' + name)
    finally:
        unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')


def keep_exact_hulls(path):
    mesh = unreal.load_asset(path)
    body = mesh.get_editor_property('body_setup')
    body.set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
    EAL.save_loaded_asset(mesh, False)


def box(pair):
    out = unreal.Box(unreal.Vector(*pair[0]), unreal.Vector(*pair[1]))
    out.set_editor_property('is_valid', True)
    return out


def cover_point(entry):
    point = unreal.RTSLocalCoverPoint()
    yaw = unreal.MathLibrary.make_rot_from_x(unreal.Vector(entry['normal'][0], entry['normal'][1], 0.0))
    point.set_editor_property('local_transform', unreal.Transform(unreal.Vector(*entry['at']), yaw, unreal.Vector(1, 1, 1)))
    point.set_editor_property('cover_type', getattr(unreal.RTSCoverType, entry['type']))
    return point


def zone_of(entry):
    zone = unreal.ClimbableRuinZone()
    zone.set_editor_property('mesh_names', entry['meshes'])
    zone.set_editor_property('walk_mesh_name', entry['walk'])
    zone.set_editor_property('stand_box', box(entry['stand']))
    zone.set_editor_property('supports', [unreal.Vector2D(*s) for s in entry['supports']])
    zone.set_editor_property('support_z', float(entry['support_z']))
    zone.set_editor_property('falls_with', entry['falls_with'])
    zone.set_editor_property('tanks_break_it', bool(entry['tanks']))
    zone.set_editor_property('cover_points', [cover_point(c) for c in entry['cover']])
    return zone


def add_floors(kit, row):
    name = 'BP_BerlinRuin_' + row['piece']
    bp = unreal.load_asset(KIT + 'Blueprints/' + name)
    named = kit['_named'](bp)
    actor, root = named['__actor__'][0], named['__root__'][0]
    wanted = {}
    for zone in row['zones']:
        wanted.update({mesh: unreal.StaticMeshComponent for mesh in zone['meshes']})
        wanted[zone['walk']] = unreal.RuinWalkMeshComponent
    for old in [n for n in named if n.startswith('SM_BerlinClimb_') and n not in wanted]:
        kit['_delete_component'](bp, actor, named[old][0])
    for part, cls in wanted.items():
        if part not in named:
            kit['_add_component'](bp, root, cls, part)
    if 'ClimbableRuin' not in named:
        kit['_add_component'](bp, actor, unreal.ClimbableRuinComponent, 'ClimbableRuin')
    named = kit['_named'](bp)
    for part, cls in wanted.items():
        comp = named[part][1]
        comp.set_editor_property('static_mesh', unreal.load_asset(PARTS + '/' + part))
        comp.set_editor_property('mobility', unreal.ComponentMobility.MOVABLE)
        if cls is unreal.StaticMeshComponent:
            comp.set_editor_property('component_tags', [FLOOR_TAG])
            comp.set_editor_property('can_ever_affect_navigation', False)
            comp.set_editor_property('receives_decals', False)
            comp.set_editor_property('generate_overlap_events', False)
            comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    ruin = named['ClimbableRuin'][1]
    ruin.set_editor_property('zones', [zone_of(z) for z in row['zones']])
    ruin.set_editor_property('interior_boxes', [box(b) for b in row['interior']])
    ruin.set_editor_property('look', unreal.load_asset(LOOK))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    saved = EAL.save_loaded_asset(bp, False)
    log(f'{name} zones={len(row["zones"])} cover={sum(len(z["cover"]) for z in row["zones"])} parts={len(wanted)} saved={saved}')


def run():
    only = [c for c in os.environ.get('CLIMB_ONLY', '').split(',') if c]
    with open(MODEL + 'climbable.json') as handle:
        rows = {k: v for k, v in json.load(handle).items() if not only or k in only}
    if os.environ.get('CLIMB_IMPORT') != '0':
        import_meshes(rows)
    kit = load_script('berlin_ruin_library', TOOLS + 'ruin_blueprints_build.py')
    report = kit['run']([row['piece'] for row in rows.values()], shared=False)
    for piece, info in report['blueprints'].items():
        log(f'{piece}: {info.get("error") or "built, nav boxes %d" % len(info["nav_boxes"])}')
    for row in rows.values():
        add_floors(kit, row)
    log('done')


if __name__ == '__main__':
    run()
