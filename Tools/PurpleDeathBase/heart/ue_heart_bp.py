"""BP_PD_Heart (a copy of the Soviet container hut with a PDHeartComponent) and BP_PD_HeartHusk. After ue_heart_assets.py: bash ue.sh ue_heart_bp.py uecp
Report: Saved/PurpleFaction/base/heart/ue_heart_bp.log"""
import json, os, traceback
import unreal
HEAD = open('D:/UE5Projects/RTS_Survival/_AssetSource/ShieldRail/RepairBay/ue_repair_bp.py').read().split('\ndef add_component(bp):')[0]
exec(compile(HEAD, 'ue_repair_bp.py', 'exec'))
HOME = '/Game/RTS_Survival/Buildings/PurpleDeath/Heart/'
EGGS = '/Game/RTS_Survival/Buildings/PurpleDeath/Egg/'
SOUNDS = '/Game/RTS_Survival/Environment/PurpleDeathGrowth/Sounds/'
INFO = json.load(open('D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/base/heart/manifest.json'))
ERRORS = []


def log(*a): unreal.log('PDHEART ' + ' '.join(str(x) for x in a))


def bad(ok, what):
    if not ok: ERRORS.append(what); log('ERROR', what)
    return ok


def new_part(bp, cls, name, parent=None):
    if part(bp, name) is None:
        handles = SDS.k2_gather_subobject_data_for_blueprint(bp); root = handles[0]
        for h in handles if parent else ():
            o = SLIB.get_object_for_blueprint(SDS.k2_find_subobject_data_from_handle(h), bp)
            if o is not None and o.get_name().split('_GEN_VARIABLE')[0] == parent: root = h
        handle, _ = SDS.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=root, new_class=cls, blueprint_context=bp)); SDS.rename_subobject(handle, unreal.Text(name))
    bad(part(bp, name) is not None, 'new part ' + name); return part(bp, name)


def husk():
    path = HOME + 'BP_PD_HeartHusk'
    if not EAL.does_asset_exist(path):
        f = unreal.BlueprintFactory(); f.set_editor_property('parent_class', unreal.Actor); unreal.AssetToolsHelpers.get_asset_tools().create_asset('BP_PD_HeartHusk', HOME[:-1], unreal.Blueprint, f)
    bp = unreal.load_asset(path); m = new_part(bp, unreal.StaticMeshComponent, 'Husk')
    m.set_editor_property('static_mesh', unreal.load_asset(HOME + 'SM_PD_LivingHeart_Husk')); m.set_collision_profile_name('NoCollision'); m.set_editor_property('can_ever_affect_navigation', False); m.set_editor_property('receives_decals', False)
    ring = new_part(bp, unreal.StaticMeshComponent, 'DeadGround'); ring.set_collision_profile_name('NoCollision')
    for k, v in dict(static_mesh=unreal.load_asset(HOME + 'SM_PD_HeartGround'), override_materials=[unreal.load_asset(HOME + 'Materials/MI_PD_HeartGround_Husk')], can_ever_affect_navigation=False, receives_decals=False).items(): ring.set_editor_property(k, v)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp); bad(EAL.save_loaded_asset(bp, False), 'save husk'); return bp


def heart(husk_bp):
    path = HOME + 'BP_PD_Heart'
    if os.environ.get('PDH_FRESH') and EAL.does_asset_exist(path): EAL.delete_asset(path)
    if not EAL.does_asset_exist(path): EAL.duplicate_asset(BXPS + '/RusBuildings/Rus_Bxp_ContainerHut', path)
    bp = unreal.load_asset(path); mesh = unreal.load_asset(HOME + 'SM_PD_LivingHeart')
    for n, props in {
        'BuildingMeshComponent': dict(static_mesh=mesh, override_materials=[], component_tags=['PDBeat']),
        'bpSelectionArea': dict(relative_location=unreal.Vector(0, 0, 430), relative_scale3d=unreal.Vector(1, 1, 1), box_extent=unreal.Vector(800, 760, 430)),
        'SelectedDecal': dict(relative_location=unreal.Vector(0, 0, 0), relative_scale3d=unreal.Vector(30, 1080, 1080)),
        'ProgressBarWidget': dict(relative_location=unreal.Vector(0, 0, 1080)),
        'Health': dict(HealthLevelsToNotifyOn=[]),
    }.items():
        obj = part(bp, n)
        if bad(obj is not None, 'part ' + n):
            for k, v in props.items(): obj.set_editor_property(k, v)
    cdo = unreal.get_default_object(bp.generated_class())
    for prop in ('NewBuildingExpansionType', 'New Building Expansion Type'):
        try: cdo.set_editor_property(prop, unreal.BuildingExpansionType.BTX_PD_HEART); log('type variable', cdo.get_editor_property(prop)); break
        except Exception as error: log('variable', prop, repr(error)[:120])
    # The chambers and not the ground under them: shells have to clear the cups and the bowl.
    cdo.set_editor_property('AimOffsetPoints', [unreal.Vector(*v) for v in ((-60, 60, 380), (0, -50, 430), (200, 0, 350), (-200, 280, 250))])
    beat = new_part(bp, unreal.PDHeartComponent, 'Heart'); beat.set_editor_property('HuskClass', husk_bp.generated_class())
    for name, m, at, tags in [('GroundRing', 'SM_PD_HeartGround', (0, 0, 0), ['PDBeat']), ('BowlLoad', 'SM_PD_HeartLoad', (0, 0, 0), ['PDBeat'])] + [('Egg_%d' % (i + 1), 'ABC'[i], at, ['PDBeat', 'PDEgg']) for i, at in enumerate(INFO['eggs'])]:
        egg = 'PDEgg' in tags; c = new_part(bp, unreal.PDEggComponent if egg else unreal.StaticMeshComponent, name, 'BuildingMeshComponent'); c.set_collision_profile_name('NoCollision')
        if egg:                                                                      # the shared egg; its material knows how this cup sinks
            skin = unreal.load_asset(EGGS + 'Materials/MI_PD_Egg_Heart' + m); bad(skin, 'egg material ' + m); c.set_editor_property('override_materials', [skin])
        shape = unreal.load_asset(EGGS + 'SM_PD_Egg' if egg else HOME + m); bad(shape, 'mesh of ' + name)
        for k, v in dict(static_mesh=shape, relative_location=unreal.Vector(*at), component_tags=tags, can_ever_affect_navigation=False, receives_decals=False).items(): c.set_editor_property(k, v)
    for prop, name in (('ForeSound', 'Fore'), ('MainSound', 'Main'), ('OpenSound', 'Open'), ('LastSqueezeSound', 'LastSqueeze'), ('SinkSound', 'Sink')):
        beat.set_editor_property(prop, unreal.load_asset(HOME + 'Sounds/S_PD_Heart_' + name)); bad(beat.get_editor_property(prop), 'sound ' + name)
    beat.set_editor_property('Attenuation', unreal.load_asset(SOUNDS + 'Att_PD_Heart')); beat.set_editor_property('Concurrency', unreal.load_asset(HOME + 'Sounds/SC_PD_LivingHeart'))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp); EAL.save_loaded_asset(bp, False)
    graph = lambda: uecp('get_blueprint_graph', blueprint_path=path, graph_name='EventGraph', detail='full', include_unconnected_pins=True).get('nodes', [])
    nodes = graph(); init = [n for n in nodes if any(p.get('name') == 'NewBuildingExpansionType' for p in n.get('pins', []))]
    if not bad(len(init) == 1, '%d init nodes' % len(init)): return
    pins = {p['name'] for p in init[0]['pins']}; log('init pins', sorted(pins))
    for pin, value in (('NewBuildingMesh', mesh.get_path_name()), ('NewConstructionMesh', mesh.get_path_name()), ('NewBuildingExpansionType', 'BTX_PD_Heart'), ('LetBuildingMeshAffectNavMesh', 'true')):
        if bad(pin in pins, 'pin ' + pin): log('pin', pin, json.dumps(uecp('set_pin_default', blueprint_path=path, graph_name='EventGraph', node_id=init[0]['id'], pin_name=pin, value=value))[:140])
    uecp('disconnect_pins', blueprint_path=path, graph_name='EventGraph', node_id=init[0]['id'], pin_name='then')
    for n in nodes:                                                                  # the hut's own death: the heart has one in C++
        title = str(n.get('title') or n.get('name'))
        if 'Unit Dies' in title or 'OnUnitDies' in title.replace(' ', ''): log('death cut', title, json.dumps(uecp('disconnect_pins', blueprint_path=path, graph_name='EventGraph', node_id=n['id'], pin_name='then'))[:120])
    log('compile', json.dumps(uecp('compile_blueprint', blueprint_path=path))[:240]); bad(EAL.save_asset(path, False), 'save heart')
    log('pin keys', list(nodes[0]['pins'][0].items())[:12])
    for n in graph(): log('node', n.get('title') or n.get('name'), [(p.get('name'), str(p.get('default') or p.get('default_value') or '')[:60], p.get('links') or p.get('linked_to') or p.get('connections')) for p in n.get('pins', [])][:18])


try: heart(husk())
except Exception: ERRORS.append('x'); log('FAILED', traceback.format_exc())
log('PDH_DONE errors=%d' % len(ERRORS))
