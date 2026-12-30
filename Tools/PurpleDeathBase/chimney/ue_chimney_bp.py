"""BP_PD_CloudChimney (a copy of the Soviet container hut with a PDCloudChimneyComponent) and BP_PD_CloudChimneyHusk. After ue_chimney_assets.py: bash ue.sh ue_chimney_bp.py uecp
Report: Saved/PurpleFaction/base/chimney/ue_chimney_bp.log"""
import json, os, traceback
import unreal
HEAD = open('D:/UE5Projects/RTS_Survival/_AssetSource/ShieldRail/RepairBay/ue_repair_bp.py').read().split('\ndef add_component(bp):')[0]
exec(compile(HEAD, 'ue_repair_bp.py', 'exec'))
HOME = '/Game/RTS_Survival/Buildings/PurpleDeath/CloudChimney/'
HEART = '/Game/RTS_Survival/Buildings/PurpleDeath/Heart/'
SOUNDS = '/Game/RTS_Survival/Environment/PurpleDeathGrowth/Sounds/'
INFO = json.load(open('D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/base/chimney/manifest.json'))
ERRORS = []


def log(*a): unreal.log('PDCHIMNEY ' + ' '.join(str(x) for x in a))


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
    path = HOME + 'BP_PD_CloudChimneyHusk'
    if not EAL.does_asset_exist(path):
        f = unreal.BlueprintFactory(); f.set_editor_property('parent_class', unreal.Actor); unreal.AssetToolsHelpers.get_asset_tools().create_asset('BP_PD_CloudChimneyHusk', HOME[:-1], unreal.Blueprint, f)
    bp = unreal.load_asset(path); m = new_part(bp, unreal.StaticMeshComponent, 'Husk')
    m.set_editor_property('static_mesh', unreal.load_asset(HOME + 'SM_PD_CloudChimney_Husk')); m.set_collision_profile_name('NoCollision'); m.set_editor_property('can_ever_affect_navigation', False); m.set_editor_property('receives_decals', False)
    ring = new_part(bp, unreal.StaticMeshComponent, 'DeadGround'); ring.set_collision_profile_name('NoCollision')
    for k, v in dict(static_mesh=unreal.load_asset(HEART + 'SM_PD_HeartGround'), relative_scale3d=unreal.Vector(0.72, 0.72, 0.8), override_materials=[unreal.load_asset(HEART + 'Materials/MI_PD_HeartGround_Husk')], can_ever_affect_navigation=False, receives_decals=False).items(): ring.set_editor_property(k, v)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp); bad(EAL.save_loaded_asset(bp, False), 'save husk'); return bp


def chimney(husk_bp):
    path = HOME + 'BP_PD_CloudChimney'
    if os.environ.get('PDC_FRESH') and EAL.does_asset_exist(path): EAL.delete_asset(path)
    if not EAL.does_asset_exist(path): EAL.duplicate_asset(BXPS + '/RusBuildings/Rus_Bxp_ContainerHut', path)
    bp = unreal.load_asset(path); mesh = unreal.load_asset(HOME + 'SM_PD_CloudChimney')
    for n, props in {
        'BuildingMeshComponent': dict(static_mesh=mesh, override_materials=[], component_tags=['PDChimney'], receives_decals=False),
        'bpSelectionArea': dict(relative_location=unreal.Vector(0, 0, 590), relative_scale3d=unreal.Vector(1, 1, 1), box_extent=unreal.Vector(560, 520, 590)),
        'SelectedDecal': dict(relative_location=unreal.Vector(0, 0, 0), relative_scale3d=unreal.Vector(30, 760, 760)),
        'ProgressBarWidget': dict(relative_location=unreal.Vector(0, 0, 1330)),
        'Health': dict(HealthLevelsToNotifyOn=[]),
    }.items():
        obj = part(bp, n)
        if bad(obj is not None, 'part ' + n):
            for k, v in props.items(): obj.set_editor_property(k, v)
    cdo = unreal.get_default_object(bp.generated_class())
    for prop in ('NewBuildingExpansionType', 'New Building Expansion Type'):
        try: cdo.set_editor_property(prop, unreal.BuildingExpansionType.BTX_PD_CLOUD_CHIMNEY); log('type variable', cdo.get_editor_property(prop)); break
        except Exception as error: log('variable', prop, repr(error)[:120])
    # Low in the sheaf, where the columns stand close together and hardly sway.
    cdo.set_editor_property('AimOffsetPoints', [unreal.Vector(*v) for v in ((0, -40, 420), (-170, 60, 400), (180, 60, 380), (0, 90, 230))])
    part_ = new_part(bp, unreal.PDCloudChimneyComponent, 'CloudChimney'); part_.set_editor_property('HuskClass', husk_bp.generated_class())
    motion = part_.get_editor_property('Settings')
    for prop, key in (('LoopRows', 'loop'), ('ReleaseRows', 'release'), ('SleepRows', 'sleep'), ('RowsPerSecond', 'rows_per_second')): motion.set_editor_property(prop, INFO[key])
    part_.set_editor_property('Settings', motion); puffs = []
    for p in INFO['puffs']:
        x = unreal.PDChimneyPuff(); x.set_editor_property('Clip', unreal.PDChimneyClip.RELEASE if p['clip'] == 'release' else unreal.PDChimneyClip.LOOP); x.set_editor_property('Seconds', p['seconds'])
        x.set_editor_property('Place', unreal.Vector(*p['place'])); x.set_editor_property('Up', unreal.Vector(*p['up'])); puffs.append(x)
    part_.set_editor_property('Puffs', puffs)
    # Its ring of living ground is that of the Living Heart, without a beat.
    ring = new_part(bp, unreal.StaticMeshComponent, 'GroundRing', 'BuildingMeshComponent'); ring.set_collision_profile_name('NoCollision')
    for k, v in dict(static_mesh=unreal.load_asset(HEART + 'SM_PD_HeartGround'), relative_scale3d=unreal.Vector(0.72, 0.72, 0.8), component_tags=['PDWither'], can_ever_affect_navigation=False, receives_decals=False).items(): ring.set_editor_property(k, v)
    for prop, path_ in (('BreathSound', 'Sounds/S_PD_Chimney_Breath'), ('ReleaseSound', 'Sounds/S_PD_Chimney_Release'), ('FallSound', 'Sounds/S_PD_Chimney_Fall'), ('WakeSound', 'Sounds/S_PD_Chimney_Wake'), ('Concurrency', 'Sounds/SC_PD_CloudChimney'),
                        ('BreathEffect', 'Effects/NS_PD_ChimneyBreath'), ('BurstEffect', 'Effects/NS_PD_ChimneyBurst')):
        part_.set_editor_property(prop, unreal.load_asset(HOME + path_)); bad(part_.get_editor_property(prop), prop)
    part_.set_editor_property('Attenuation', unreal.load_asset(SOUNDS + 'Att_PD_Heart'))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp); EAL.save_loaded_asset(bp, False)
    graph = lambda: uecp('get_blueprint_graph', blueprint_path=path, graph_name='EventGraph', detail='full', include_unconnected_pins=True).get('nodes', [])
    nodes = graph(); init = [n for n in nodes if any(p.get('name') == 'NewBuildingExpansionType' for p in n.get('pins', []))]
    if not bad(len(init) == 1, '%d init nodes' % len(init)): return
    pins = {p['name'] for p in init[0]['pins']}; log('init pins', sorted(pins))
    for pin, value in (('NewBuildingMesh', mesh.get_path_name()), ('NewConstructionMesh', mesh.get_path_name()), ('NewBuildingExpansionType', 'BTX_PD_CloudChimney'), ('LetBuildingMeshAffectNavMesh', 'true')):
        if bad(pin in pins, 'pin ' + pin): log('pin', pin, json.dumps(uecp('set_pin_default', blueprint_path=path, graph_name='EventGraph', node_id=init[0]['id'], pin_name=pin, value=value))[:140])
    uecp('disconnect_pins', blueprint_path=path, graph_name='EventGraph', node_id=init[0]['id'], pin_name='then')
    for n in nodes:                                                                  # the hut's own death: the chimney has one in C++
        title = str(n.get('title') or n.get('name'))
        if 'Unit Dies' in title or 'OnUnitDies' in title.replace(' ', ''): log('death cut', title, json.dumps(uecp('disconnect_pins', blueprint_path=path, graph_name='EventGraph', node_id=n['id'], pin_name='then'))[:120])
    log('compile', json.dumps(uecp('compile_blueprint', blueprint_path=path))[:240]); bad(EAL.save_asset(path, False), 'save chimney')
    log('pin keys', list(nodes[0]['pins'][0].items())[:12])
    for n in graph(): log('node', n.get('title') or n.get('name'), [(p.get('name'), str(p.get('default') or p.get('default_value') or '')[:60], p.get('links') or p.get('linked_to') or p.get('connections')) for p in n.get('pins', [])][:18])


try: chimney(husk())
except Exception: ERRORS.append('x'); log('FAILED', traceback.format_exc())
log('PDC_DONE errors=%d' % len(ERRORS))
