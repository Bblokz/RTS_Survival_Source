"""Imports and builds the crewed Soviet Bofors pit (design A "Zvezda"). Safe to run again; every step replaces its own assets.
Headless, DebugGame, BpGeneratorUltimate enabled:  UnrealEditor-Win64-DebugGame-Cmd.exe <uproject> -run=pythonscript -script=<this>
  -unattended -nullrhi -nosplash -nosound -DisablePlugins=Fab      BPBUILD lines in the log; env BP_STEPS=material,mesh,clip,socket,turret,wreck,bxp
Not touched: the shared turret RTS_BP_EmbTurret_Bofors (weapon platform, Rus HQ truck); the pit gets its own copy.
No shared asset changes: the pit's copy of the gun mesh carries the PitOrigin socket (the crew's frame, gun space at 1:1)."""
import json, os, runpy
import unreal
B = '/Game/RTS_Survival/Blueprints/'
X = B + 'Buildings/BuildingExpansions/'
HOME = X + 'RusBoforsPit/'
SRC = 'D:/UE5Projects/RTS_Survival/Saved/RusBoforsPit/production/'
GUN = B + 'Turrets/EmbeddedTurrets/Bofors/'
CREW = B + 'Squads/SquadUnits/Anims/TeamWeaponAnims/Crew/'
KIT = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/InfantryAnimations/TeamWeaponCrew/D_Refined/Accepted/'
SOLDIER = B + 'Squads/SquadUnits/SkeletonsRus/RusSoldier/SK_RussianSoldier'
CREW_ABP = B + 'Squads/TeamWeapons/Soviet/B4_203MM/Pit/AnimBp_B4Pit_Crew'
CLIP_MESH = X + 'GerPits/Meshes/SM_GerPit_Clip_37'
RUNNER = 'Anim_RusBoforsPit_Runner_Loop'
LOADER = 'Montage_RusBoforsPit_Loader_Reload'
TURRET = HOME + 'Turrets/RTS_BP_EmbTurret_RusBoforsPit'
WRECK = HOME + 'BP_RusBoforsPit_Destroyed'
BXP = X + 'RusBunkers/Rus_BXP_Bofors'
PIT_GUN = HOME + 'Meshes/SK_RusBoforsPit_Gun'
PAINT = HOME + 'Materials/M_RusBoforsPit_Paint'
DECK = 70.0
SLOTS = {'BP_Conc': X + 'RusBunkers/Materials/MI_Rus_BunkerConcrete_05', 'BP_ConcDark': X + 'RusBunkers/Materials/MI_Rus_BunkerConcrete_05',
         'BP_Steel': B + 'Environment/Trenches/TrenchPositions/Materials/M_TrenchPosition_Steel',
         'BP_Brass': '/Game/RTS_Survival/Meshes/Props/Ammo/Materials/M_messingAmmo', 'BP_Paint': PAINT,
         'BP_Wood': B + 'GroundVehicles/BaseAndNomadic/ChildBlueprints/GerBuildingAtlassing/M_GerCamoConcretePalet_Atlas'}
# name, place in gun space, facing yaw, idle, reload montage
MEN = [('Crew1', (-77.0, 45.0, 3.0), -38.0, CREW + 'Bofors/AN_TW_Bofors_Loader_Idle', HOME + 'Crew/' + LOADER),
       ('Crew2', (0.0, 0.0, 0.0), 0.0, HOME + 'Crew/' + RUNNER, None),
       ('Crew3', (30.0, -165.0, 0.0), -12.0, CREW + 'Spotters/AN_TW_Spotter_CrouchedFlak_RU', None)]
STEPS = os.environ.get('BP_STEPS', 'material,mesh,clip,socket,turret,wreck,bxp').split(',')
EAL, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
LIB = unreal.SubobjectDataBlueprintFunctionLibrary
SMS = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
V = unreal.Vector


def log(*a):
    unreal.log_warning('BPBUILD ' + ' '.join(str(x) for x in a))


def act(action, domain='blueprint', **p):
    r = json.loads(unreal.UECPScriptBridge.dispatch(domain, action, json.dumps(p)), strict=False)
    if not r.get('ok', True):
        raise RuntimeError('%s %s -> %s' % (action, json.dumps(p)[:200], str({k: v for k, v in r.items() if k != 'node_pins'})[:1500]))
    return r


def obj(path):
    a = unreal.load_asset(path)
    if a is None:
        raise RuntimeError('missing ' + path)
    return a


def save(path):
    ok = EAL.save_asset(path, only_if_is_dirty=False)
    log('saved', ok, path)
    if not ok:
        raise RuntimeError('not saved (held by another process?): ' + path)


def components(bp):
    out = {}
    for h in SDS.k2_gather_subobject_data_for_blueprint(bp):
        o = LIB.get_object_for_blueprint(LIB.get_data(h), bp)
        if o:
            out[o.get_name().replace('_GEN_VARIABLE', '')] = (h, o)
    return out


def add(path, cls, name):
    bp = obj(path)
    root = SDS.k2_gather_subobject_data_for_blueprint(bp)[0]
    handle, why = SDS.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=root, new_class=cls, blueprint_context=bp))
    if not LIB.is_valid(LIB.get_data(handle)):
        raise RuntimeError('component %s: %s' % (name, why))
    SDS.rename_subobject(handle, unreal.Text(name))


def material():
    if EAL.does_asset_exist(PAINT):
        EAL.delete_asset(PAINT)
    m = AT.create_asset(PAINT.split('/')[-1], HOME + 'Materials', unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property('used_with_nanite', False)
    E = lambda c, x, y: MEL.create_material_expression(m, c, x, y)
    uv = E(unreal.MaterialExpressionTextureCoordinate, -900, 0)
    u = E(unreal.MaterialExpressionComponentMask, -700, 0); u.set_editor_property('r', True); u.set_editor_property('g', False)
    MEL.connect_material_expressions(uv, '', u, '')
    red = E(unreal.MaterialExpressionConstant3Vector, -700, 150); red.set_editor_property('constant', unreal.LinearColor(.36, .012, .008, 1))
    white = E(unreal.MaterialExpressionConstant3Vector, -700, 300); white.set_editor_property('constant', unreal.LinearColor(.50, .47, .41, 1))
    pick = E(unreal.MaterialExpressionIf, -450, 100); pick.set_editor_property('const_b', -32.0)
    MEL.connect_material_expressions(u, '', pick, 'A'); MEL.connect_material_expressions(red, '', pick, 'A > B'); MEL.connect_material_expressions(red, '', pick, 'A == B')
    MEL.connect_material_expressions(white, '', pick, 'A < B')
    # weathering from the concrete's own colour texture, so the paint sits on the same surface
    inst = obj(SLOTS['BP_Conc'])
    names = [str(n) for n in MEL.get_texture_parameter_names(inst)]
    log('concrete textures', [(n, MEL.get_material_instance_texture_parameter_value(inst, n).get_name()) for n in names if MEL.get_material_instance_texture_parameter_value(inst, n)])
    tex = next((MEL.get_material_instance_texture_parameter_value(inst, n) for n in names if any(k in n.lower() for k in ('base', 'color', 'colour', 'diff', 'albedo'))), None)
    if tex:
        t = E(unreal.MaterialExpressionTextureSample, -700, 480); t.set_editor_property('texture', tex)
        t.set_editor_property('sampler_type', MEL.get_default_sampler_type(tex) if hasattr(MEL, 'get_default_sampler_type') else unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
        rng = E(unreal.MaterialExpressionLinearInterpolate, -450, 480); rng.set_editor_property('const_a', .55); rng.set_editor_property('const_b', 1.5)
        MEL.connect_material_expressions(t, 'R', rng, 'Alpha')
        mul = E(unreal.MaterialExpressionMultiply, -200, 200); MEL.connect_material_expressions(pick, '', mul, 'A'); MEL.connect_material_expressions(rng, '', mul, 'B')
        MEL.connect_material_property(mul, '', unreal.MaterialProperty.MP_BASE_COLOR)
    else:
        MEL.connect_material_property(pick, '', unreal.MaterialProperty.MP_BASE_COLOR)
    r = E(unreal.MaterialExpressionConstant, -200, 400); r.set_editor_property('r', .7)
    MEL.connect_material_property(r, '', unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.recompile_material(m)
    save(PAINT)


def meshes():
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
    slots_seen = {}
    for name in ('SM_RusBoforsPit', 'SM_RusBoforsPit_At66', 'SM_RusBoforsPit_At33', 'SM_RusBoforsPit_Wreck', 'SM_RusBoforsPit_Turntable'):
        path = HOME + 'Meshes/' + name
        if EAL.does_asset_exist(path):
            EAL.delete_asset(path)
        task = unreal.AssetImportTask()
        for k, v in dict(filename=SRC + name + '.fbx', destination_path=HOME + 'Meshes', destination_name=name, automated=True, save=False, replace_existing=True).items():
            task.set_editor_property(k, v)
        o = unreal.FbxImportUI()
        for k, v in dict(automated_import_should_detect_type=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH, import_mesh=True, import_materials=False,
                         import_textures=False, import_as_skeletal=False).items():
            o.set_editor_property(k, v)
        for k, v in dict(combine_meshes=True, generate_lightmap_u_vs=False, auto_generate_collision=False, one_convex_hull_per_ucx=True, convert_scene_unit=False, build_nanite=False).items():
            o.static_mesh_import_data.set_editor_property(k, v)
        task.set_editor_property('options', o)
        AT.import_asset_tasks([task])
        mesh = obj(path)
        order = [str(s.material_slot_name) for s in mesh.get_editor_property('static_materials')]
        for i, slot in enumerate(order):
            mesh.set_material(i, obj(SLOTS[slot]))
        ns = mesh.get_editor_property('nanite_settings'); ns.enabled = False
        SMS.set_nanite_settings(mesh, ns, apply_changes=True)
        mesh.set_editor_property('allow_cpu_access', True)
        body = mesh.get_editor_property('body_setup')
        body.set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
        SMS.set_lod_group(mesh, 'LargeProp', True)
        if SMS.get_lod_count(mesh) == 4:
            SMS.set_lod_screen_sizes(mesh, [2.0, .448, .157, .059])
        b = mesh.get_bounding_box()
        log('mesh', name, 'lod verts', [SMS.get_number_verts(mesh, i) for i in range(SMS.get_lod_count(mesh))], 'hulls', len(body.get_editor_property('agg_geom').get_editor_property('convex_elems')),
            'box', [round(v) for v in b.min.to_tuple() + b.max.to_tuple()], 'slots', order)
        slots_seen[name] = order
        save(path)
    if not slots_seen['SM_RusBoforsPit'] == slots_seen['SM_RusBoforsPit_At66'] == slots_seen['SM_RusBoforsPit_At33']:
        raise RuntimeError('damage stages have another slot order')


def clip():
    manifest = dict(root=HOME + 'Crew/', slot='DefaultSlot', clips=[dict(fbx=KIT + 'RusBoforsPit/' + RUNNER + '.FBX', name=RUNNER, folder='', montage=None,
                                                                        props={'ik_hand_gun': {'mesh': CLIP_MESH}})])
    if not os.path.exists(manifest['clips'][0]['fbx']):
        manifest['clips'][0]['fbx'] = KIT + RUNNER + '.FBX'
    path = SRC + 'runner_manifest.json'
    json.dump(manifest, open(path, 'w'))
    os.environ['TWCREW_MANIFEST'] = path
    mod = runpy.run_path('D:/UE5Projects/RTS_Survival/Source/Tools/TeamWeaponCrew/ue_import_crew_clips.py', run_name='__main__')
    seq = obj(HOME + 'Crew/' + RUNNER)
    log('runner', round(seq.get_play_length(), 2), 's, notifies', len(unreal.AnimationLibrary.get_animation_notify_events(seq)))
    save(HOME + 'Crew/' + RUNNER)
    # the squad loader's drill on the pit crew's slot
    mod['ensure_montage'](obj(CREW + 'Bofors/AN_TW_Bofors_Loader'), HOME + 'Crew', LOADER, 'reload', 'DefaultSlot')
    save(HOME + 'Crew/' + LOADER)


def socket():
    """The pit's own copy of the gun mesh (same skeleton, anim blueprint and materials) with the crew's frame on it."""
    if EAL.does_asset_exist(PIT_GUN):
        EAL.delete_asset(PIT_GUN)
    sk = EAL.duplicate_asset(GUN + 'Meshes/SK_Bofors_WeaponSystem', PIT_GUN)
    comp = unreal.new_object(unreal.SkeletalMeshComponent)
    comp.set_skeletal_mesh_asset(sk)
    pose = unreal.AnimPoseExtensions.get_reference_pose(sk.get_editor_property('skeleton'))
    root = unreal.AnimPoseExtensions.get_bone_pose(pose, 'B_Turret', unreal.AnimPoseSpaces.WORLD)
    inv = unreal.MathLibrary.invert_transform(root)
    # Python cannot name a new socket: make it on the skeleton in memory (that asset is NOT saved) and move it into the mesh
    act('add_skeleton_socket', 'animation', skeleton_path=sk.get_editor_property('skeleton').get_path_name().split('.')[0], socket_name='PitOrigin', bone_name='B_Turret')
    s = sk.find_socket('PitOrigin')
    if s is None:
        raise RuntimeError('no socket made')
    s.rename('PitOriginSocket', sk)
    for k, v in dict(relative_location=inv.translation, relative_rotation=inv.rotation.rotator(), relative_scale=inv.scale3d).items():
        s.set_editor_property(k, v)
    sk.add_socket(s, False)
    log('socket in gun space', unreal.MathLibrary.compose_transforms(unreal.Transform(s.relative_location, s.relative_rotation, s.relative_scale), root).to_tuple(), 'found', sk.find_socket('PitOrigin') is not None)
    save(PIT_GUN)


def turret():
    if EAL.does_asset_exist(TURRET):
        EAL.delete_asset(TURRET)
    EAL.duplicate_asset(GUN + 'RTS_BP_EmbTurret_Bofors', TURRET)
    add(TURRET, unreal.GunPitCrewComponent, 'PitCrew')
    for name, loc, yaw, _, _ in MEN:
        add(TURRET, unreal.SkeletalMeshComponent, name)
    add(TURRET, unreal.StaticMeshComponent, 'Turntable')
    bp = obj(TURRET)
    comps = components(bp)
    log('components', sorted(comps))
    comps['Turret'][1].set_editor_property('skeletal_mesh_asset', obj(PIT_GUN))
    for name, loc, yaw, _, _ in MEN:
        c = comps[name][1]
        c.set_editor_property('skeletal_mesh_asset', obj(SOLDIER))
        c.set_editor_property('anim_class', EAL.load_blueprint_class(CREW_ABP))
        c.set_editor_property('relative_location', V(*loc)); c.set_editor_property('relative_rotation', unreal.Rotator(yaw=yaw - 90))
        c.set_editor_property('component_tags', ['PitCrew'])
    t = comps['Turntable'][1]
    t.set_editor_property('static_mesh', obj(HOME + 'Meshes/SM_RusBoforsPit_Turntable'))
    t.set_editor_property('component_tags', ['PitSocket:PitOrigin'])
    t.set_collision_profile_name('NoCollision')
    crew = comps['PitCrew'][1]
    ref = lambda p: '"%s.%s"' % (p, p.split('/')[-1])
    members = ','.join('(IdleAnimation=%s%s)' % (ref(i), ',ReloadMontage=' + ref(m) if m else '') for _, _, _, i, m in MEN)
    rs = crew.get_editor_property('ReloadSettings')
    rs.import_text('(CrewAnimations=(%s),MinReloadTimeForLoadingSequence=1.5)' % members)
    crew.set_editor_property('ReloadSettings', rs)
    sc = crew.get_editor_property('ShellCarry'); sc.import_text('(HandlerCrewIndex=-1,LoaderCrewIndex=-1)'); crew.set_editor_property('ShellCarry', sc)
    for k, v in (('CrewTag', 'PitCrew'), ('PropSocketTagPrefix', 'PitSocket:'), ('CrewAttachSocket', 'PitOrigin'), ('bKeepCrewBlueprintOffset', 'true'), ('CrewFireFlinchStrength', '0.5')):
        act('edit_component_property', blueprint_path=TURRET, component_name='PitCrew', property_name=k, value=v)
    nodes = act('get_graph_snapshot', blueprint_path=TURRET, graph_name='EventGraph', view='compact')['nodes']
    one = lambda f: [n for n in nodes if f(n)][0]
    d = lambda n, k: n.get('detail', {}).get(k)
    # the gun's own Play Montage stays and plays the recoil; the crew component only makes the crew brace after it
    fire = one(lambda n: n.get('op') == 'play_montage')
    end = one(lambda n: d(n, 'function') == 'SetupProjectileWeapon')
    fn = 'fn.GunPitCrewComponent.'
    act('build_blueprint_graph', blueprint_path=TURRET, graph_name='EventGraph',
        nodes=[{'id': 'p1', 'handle': 'var.get.PitCrew'}, {'id': 't1', 'handle': 'var.get.Turret'}, {'id': 'init', 'handle': fn + 'InitPitCrew'},
               {'id': 'p2', 'handle': 'var.get.PitCrew'}, {'id': 'fired', 'handle': fn + 'OnGunFired'}, {'id': 'ev', 'handle': 'ev.ReloadWeapon'},
               {'id': 'p3', 'handle': 'var.get.PitCrew'}, {'id': 'rel', 'handle': fn + 'OnReloadStarted'}],
        connections=[dict(zip(('from', 'from_pin', 'to', 'to_pin'), x)) for x in (
            (end['id'], 'then', 'init', 'execute'), ('p1', 'PitCrew', 'init', 'self'), ('t1', 'Turret', 'init', 'GunMesh'),
            (fire['id'], 'then', 'fired', 'execute'), ('p2', 'PitCrew', 'fired', 'self'), ('ev', 'then', 'rel', 'execute'), ('p3', 'PitCrew', 'rel', 'self'),
            ('ev', 'ReloadTime', 'rel', 'ReloadTime'))])
    finish(TURRET)


def finish(path):
    r = act('compile_blueprint', blueprint_path=path)
    log('compile', path.split('/')[-1], 'errors', r.get('error_count'), r.get('errors'), 'warnings', r.get('warning_count'))
    if r.get('error_count'):
        raise RuntimeError('compile errors')
    save(path)


def wreck():
    if EAL.does_asset_exist(WRECK):
        EAL.delete_asset(WRECK)
    EAL.duplicate_asset(X + 'RusBunkers/RusMgBunkerMeshes/BP_Obstacle_RusMGBunker_Destroyed', WRECK)
    add(WRECK, unreal.StaticMeshComponent, 'GunWreck')
    comps = components(obj(WRECK))
    s = comps['StaticMesh'][1]
    s.set_editor_property('static_mesh', obj(HOME + 'Meshes/SM_RusBoforsPit_Wreck')); s.set_editor_property('relative_location', V(0, 0, 0)); s.set_editor_property('override_materials', [])
    g = comps['GunWreck'][1]
    g.set_editor_property('static_mesh', obj(next(a.package_name for a in unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_path(B, recursive=True) if str(a.asset_name) == 'SM_Bofors_Wreck').__str__()))
    g.set_editor_property('relative_location', V(-10, 15, DECK + 2)); g.set_editor_property('relative_rotation', unreal.Rotator(roll=7, pitch=-5, yaw=24))
    g.set_collision_profile_name('NoCollision')
    comps['NavModifier'][1].set_editor_property('failsafe_extent', V(500, 500, 150))
    finish(WRECK)


def bxp():
    bp = obj(BXP)
    comps = components(bp)
    put = lambda n, **kw: [comps[n][1].set_editor_property(k, v) for k, v in kw.items()]
    put('Bofors', child_actor_class=EAL.load_blueprint_class(TURRET), relative_location=V(0, 0, DECK))
    put('BuildingMeshComponent', static_mesh=obj(HOME + 'Meshes/SM_RusBoforsPit'), override_materials=[])
    put('bpSelectionArea', relative_location=V(0, 0, 75), relative_scale3d=V(1, 1, 1), box_extent=V(500, 500, 75))
    put('SelectedDecal', relative_scale3d=V(30, 500, 500))
    put('NavModifier', failsafe_extent=V(500, 500, 150))
    if 'Base' in comps:
        root = SDS.k2_gather_subobject_data_for_blueprint(bp)[0]
        log('removed Base', SDS.delete_subobjects(root, [comps['Base'][0]], bp))
    nodes = act('get_graph_snapshot', blueprint_path=BXP, graph_name='EventGraph', view='compact')['nodes']
    ref = lambda p: p + '.' + p.split('/')[-1]
    where = lambda n, pin: next((str(p.get('default')) for p in n['pins'] if p['name'] == pin), '')
    levels = {e['to']: e['pin'] for n in nodes if n.get('op') == 'switch' for e in n['exec_to']}
    mesh_of = {'Level_100Percent': 'SM_RusBoforsPit', 'Level_66Percent': 'SM_RusBoforsPit_At66', 'Level_33Percent': 'SM_RusBoforsPit_At33'}
    for n in nodes:
        f = n.get('detail', {}).get('function')
        todo = None
        if f == 'SetStaticMesh' and n['id'] in levels:
            todo = ('NewMesh', ref(HOME + 'Meshes/' + mesh_of[levels[n['id']]]))
        elif f == 'BP_InitBuildingExp':
            todo = ('NewConstructionMesh', ref(HOME + 'Meshes/SM_RusBoforsPit'))
        elif n.get('detail', {}).get('struct') == 'DestroySpawnActor':
            todo = ('ActorToSpawn', ref(WRECK) + '_C')
        if todo:
            log('pin', f or 'DestroySpawnActor', where(n, todo[0]), '->', todo[1])
            act('set_pin_default', blueprint_path=BXP, graph_name='EventGraph', node_id=n['id'], pin_name=todo[0], value=todo[1])
    finish(BXP)


for step, fn in (('material', material), ('mesh', meshes), ('clip', clip), ('socket', socket), ('turret', turret), ('wreck', wreck), ('bxp', bxp)):
    if step in STEPS:
        log('== ' + step)
        fn()
log('ALL DONE')
