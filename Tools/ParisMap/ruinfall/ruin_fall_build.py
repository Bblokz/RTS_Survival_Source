"""Paris ruins that fall in sections: imports the section meshes and writes the data assets. Idempotent, never deletes.

  python ../run_locked.py ue ruins-fall -- sh ruinfall_cmd.sh ruin_fall_build.py build -nullrhi [PIECES=P2,F3,B1] [STEPS=meshes,rubble,sounds,data] [STEPS=settings: only the dust and rules] [STEPS=points: only the wall points] [STEPS=dustcolour: only the colour of the dust] [SKIP_MESHES=P2]
Needs the editor binaries that know URuinSectionSet (UE_CMD in ruinfall_cmd.sh). Source: Environment/ParisHaussmann/paris_sections.py
(sections.json, FBX_Sections/) and wall_points.py (wall_points.json). Everything goes to Haussmann/Sections/; house meshes, Blueprints and materials are only read.
Report: Saved/Paris/ruins2/fall/build_report.json."""
import json
import os
import time

import unreal

P = 'D:/UE5Projects/RTS_Survival/'
MODEL = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisHaussmann/'
KIT = '/Game/RTS_Survival/Blueprints/Environment/Paris/Haussmann/'
DEST = KIT + 'Sections/'
MATS = {'M_ParisRuin_Wall': KIT + 'Materials/MI_ParisRuin_Wall', 'M_ParisRuin_Rubble': KIT + 'Materials/MI_ParisRuin_Rubble'}
SOUNDS = '/Game/RTS_Survival/Sounds/'
STONE = SOUNDS + 'DestructionAndCollapse/CollapseSmallStoneObj/Cue_SmallStoneObj_Collapse'
MEDIUM = SOUNDS + 'Explosions/BuildingCollapse/MediumBuildingCollapse/Cue_MediumBuilding_Collapse'
LARGE = SOUNDS + 'Explosions/BuildingCollapse/LargeBuildingCollapse/Cue_LargeBuilding_Collapse'
RUBBLE_SMALL = SOUNDS + 'Explosions/General_Rubble/Cue_Explosion_Rubble_Small'
CRACK_STONE = SOUNDS + 'Resources/Sound_Stone'
# Copies with a level of their own; the originals belong to other parts of the game: name -> original, volume, pitch.
# Levels by pd-sound, from the recordings: Source/Tools/PurpleDeathGrowth/sounds/ruin_fall_listen.py makes a file to listen to.
EFFECTS_CLASS = SOUNDS + 'Settings/SoundClasses/RTS_SClass_Weapons'
COPIES = {'S_RuinFall_Crack_S': (CRACK_STONE, .25, 1.), 'Cue_RuinFall_Crack_M': (RUBBLE_SMALL, .20, 1.), 'Cue_RuinFall_Crack_L': (RUBBLE_SMALL, .30, 1.),
          'Cue_RuinFall_Move_S': (STONE, .22, .85), 'Cue_RuinFall_Move_M': (STONE, .40, .80), 'Cue_RuinFall_Move_L': (STONE, .65, .75),
          'Cue_RuinFall_Impact_S': (STONE, .45, 1.), 'Cue_RuinFall_Impact_M': (MEDIUM, .40, 1.)}
# wall area from, crack before, during the fall, impact, trickle after, volume.
# No trickle: the recordings of the impacts end in running rubble already.
SETS = [(0., DEST + 'S_RuinFall_Crack_S', DEST + 'Cue_RuinFall_Move_S', DEST + 'Cue_RuinFall_Impact_S', None, 1.),
        (10., DEST + 'Cue_RuinFall_Crack_M', DEST + 'Cue_RuinFall_Move_M', DEST + 'Cue_RuinFall_Impact_M', None, 1.),
        (26., DEST + 'Cue_RuinFall_Crack_L', DEST + 'Cue_RuinFall_Move_L', LARGE, None, 1.)]
# one limit per layer: name, voices; a sound that has to make room fades out
LIMITS = [('SC_RuinFall_Crack', 6), ('SC_RuinFall_Impact', 5), ('SC_RuinFall_Trickle', 3)]
STEAL_SECONDS = .4
DEBRIS = 'NS_AddOnArmorPanelDebris'
DUST = P + 'Source/Tools/ParisMap/ruinfall/dust.json'       # looks of the dust, tuned with dust_sheet.sh
KINDS = {'facade': 'FACADE', 'wall': 'WALL', 'chimney': 'CHIMNEY', 'roof': 'ROOF', 'heap': 'HEAP'}
EAL = unreal.EditorAssetLibrary
POINTS = {}                                      # wall_points.json: section mesh -> points on its visible wall
REPORT = {'meshes': 0, 'sets': {}, 'errors': [], 'sounds': {}}


def log(text):
    unreal.log_warning('RUINFALL ' + text)


def load(path):
    asset = unreal.load_asset(path) if path else None
    if path and asset is None:
        REPORT['errors'].append('missing ' + path)
    return asset


def save(asset):
    for _ in range(12):                          # a running game may still have the file open
        if EAL.save_loaded_asset(asset, False):
            return
        time.sleep(15)
    REPORT['errors'].append('not saved: ' + asset.get_path_name())


def vec(v):
    return unreal.Vector(*[float(c) for c in v])


# ---------------------------------------------------------------- meshes
def import_mesh(name):
    ui = unreal.FbxImportUI()
    for k, v in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False,
                     mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items():
        ui.set_editor_property(k, v)
    for k, v in dict(combine_meshes=True, auto_generate_collision=False, one_convex_hull_per_ucx=True, generate_lightmap_u_vs=False,
                     normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS,
                     vertex_color_import_option=unreal.VertexColorImportOption.REPLACE).items():
        ui.static_mesh_import_data.set_editor_property(k, v)
    task = unreal.AssetImportTask()
    for k, v in dict(filename=MODEL + 'FBX_Sections/' + name + '.FBX', destination_path=DEST + 'Meshes', destination_name=name, automated=True,
                     save=False, replace_existing=True, options=ui).items():
        task.set_editor_property(k, v)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    mesh = unreal.load_asset(DEST + 'Meshes/' + name)
    if mesh is None:
        raise RuntimeError('import made nothing: ' + name)
    return mesh


def finish_mesh(mesh, bounds, hulls):
    slots = [str(s.get_editor_property('material_slot_name')) for s in mesh.get_editor_property('static_materials')]
    if not slots or slots != [name for name in MATS if name in slots]:   # a piece without rubble has the wall slot only
        REPORT['errors'].append('%s: slots %s' % (mesh.get_name(), slots))
        return
    for i, slot in enumerate(slots):
        mesh.set_material(i, unreal.load_asset(MATS[slot]))
    mesh.set_editor_property('light_map_coordinate_index', 1)
    box = mesh.get_bounding_box()
    got = [box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z]
    if max(abs(a - b) for a, b in zip(got, bounds)) > 1.5:
        REPORT['errors'].append('%s: bounds %s, expected %s' % (mesh.get_name(), [round(v) for v in got], bounds))
    layers = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).get_num_uv_channels(mesh, 0)
    if layers != 3:                              # UVMap, LightMapUV, BigUV (soot and damage of the outer walls)
        REPORT['errors'].append('%s: %d texture layers, expected 3' % (mesh.get_name(), layers))
    body = mesh.get_editor_property('body_setup')
    made = len(body.get_editor_property('agg_geom').get_editor_property('convex_elems')) if body else 0
    if made != hulls:
        REPORT['errors'].append('%s: %d hulls, expected %d' % (mesh.get_name(), made, hulls))
    if not hulls and body:                       # a chunk is a picture: never fall back to the triangles
        body.set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
    mesh.modify()
    save(mesh)
    REPORT['meshes'] += 1


def build_meshes(info):
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
    try:
        for house in info.values():
            for row in house['sections']:
                finish_mesh(import_mesh(row['mesh']), row['bounds'], row['hulls'])
                for chunk in row['chunks']:
                    finish_mesh(import_mesh(chunk['mesh']), chunk['bounds'], 0)
    finally:
        unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')


def build_rubble():
    """Blocks, rail and heaps of paris_fall_rubble.py; pictures only, no collision."""
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
    try:
        for row in json.load(open(MODEL + 'rubble.json')):
            finish_mesh(import_mesh(row['mesh']), row['bounds'], 0)
    finally:
        unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')


# ---------------------------------------------------------------- data assets
def data_asset(name, cls):
    path = DEST + name
    if EAL.does_asset_exist(path):
        return unreal.load_asset(path)
    factory = unreal.DataAssetFactory()
    factory.set_editor_property('data_asset_class', cls)
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, DEST[:-1], cls, factory)


def wall_points(mesh):
    if not POINTS:
        POINTS.update(json.load(open(MODEL + 'wall_points.json')))
    return [unreal.IntVector(*p) for p in POINTS[mesh]]


def build_points(info):
    """Only the wall points of the sets that exist; everything else in them stays."""
    for name, house in info.items():
        asset = load(DEST + 'DA_ParisSections_' + name)
        rows = list(asset.get_editor_property('sections'))
        for old, row in zip(rows, house['sections'], strict=True):
            if old.get_editor_property('mesh').get_name() != row['mesh']:
                raise RuntimeError('order of sections changed: ' + row['mesh'])
            old.set_editor_property('wall_points', wall_points(row['mesh']))
        asset.set_editor_property('sections', rows)
        save(asset)
        REPORT['sets'][name] = [len(r.get_editor_property('wall_points')) for r in asset.get_editor_property('sections')]


def make_row(row):
    out = unreal.RuinSectionRow()
    chunks = []
    for c in row['chunks']:
        chunk = unreal.RuinChunkRow()
        for k, v in dict(mesh=load(DEST + 'Meshes/' + c['mesh']), bounds_min=vec(c['bounds'][:3]), bounds_max=vec(c['bounds'][3:])).items():
            chunk.set_editor_property(k, v)
        chunks.append(chunk)
    values = dict(mesh=load(DEST + 'Meshes/' + row['mesh']), kind=getattr(unreal.RuinSectionKind, KINDS[row['kind']]),
                  bounds_min=vec(row['bounds'][:3]), bounds_max=vec(row['bounds'][3:]), wall_area=float(row['wall_m2']),
                  on_ground=bool(row['grounded']), outward=vec(row['outward'] + [0]),
                  rests_on=[int(i) for i in row['rests_on']], rests_on_area=[float(a) for a in row['rests_on'].values()],
                  beside=[int(i) for i in row['beside']], beside_area=[float(a) for a in row['beside'].values()],
                  cells=int(row['cells']), feet=[unreal.IntPoint(int(c), int(o)) for c, o in row['feet']],
                  nav_min=[vec(b[:3]) for b in row['nav']], nav_max=[vec(b[3:]) for b in row['nav']], chunks=chunks,
                  wall_points=wall_points(row['mesh']))
    for k, v in values.items():
        out.set_editor_property(k, v)
    return out


def build_sounds():
    """Limits of their own, copied from the project's collapse limit so the other settings stay the owner's."""
    for name, voices in LIMITS:
        if not EAL.does_asset_exist(DEST + name):
            EAL.duplicate_asset(SOUNDS + 'Settings/Collapse/SC_Collapse', DEST + name)
        limit = unreal.load_asset(DEST + name)
        values = limit.get_editor_property('concurrency')
        values.set_editor_property('max_count', voices)
        values.set_editor_property('resolution_rule', unreal.MaxConcurrentResolutionRule.STOP_FARTHEST_THEN_OLDEST)
        values.set_editor_property('voice_steal_release_time', STEAL_SECONDS)
        limit.set_editor_property('concurrency', values)
        save(limit)
    for name, (original, volume, pitch) in COPIES.items():
        if not EAL.does_asset_exist(DEST + name):
            EAL.duplicate_asset(original, DEST + name)
        copy = load(DEST + name)
        wave = isinstance(copy, unreal.SoundWave)
        copy.set_editor_property('volume' if wave else 'volume_multiplier', volume)
        copy.set_editor_property('pitch' if wave else 'pitch_multiplier', pitch)
        copy.set_editor_property('sound_class_object', load(EFFECTS_CLASS))
        save(copy)
    for path in sorted({p for row in SETS for p in row[1:5] if p}):
        sound = load(path)
        if sound:
            REPORT['sounds'][path.split('/')[-1]] = [round(sound.get_duration() if hasattr(sound, 'get_duration') else sound.get_editor_property('duration'), 2)]


def find_effect(name):
    """By name: the effects belong to other parts of the project."""
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    hits = [a for a in registry.get_assets_by_class(unreal.TopLevelAssetPath('/Script/Niagara', 'NiagaraSystem')) if str(a.asset_name) == name]
    if len(hits) != 1:
        REPORT['errors'].append('%d effects are named %s' % (len(hits), name))
    return hits[0].get_asset() if hits else None


# Stone dust for the light of Coop_Paris (Violet dusk): the material is unlit, so this follows the light by hand.
DUST_COLOUR = (0.1135, 0.083, 0.076, 1.0)


def build_dust():
    """dust.json: {crack_puff | fall_veil | impact_cloud | worn_splash: {system, scale, colours, numbers, switches}}"""
    out = {}
    for slot, look in json.load(open(DUST)).items():
        dust = unreal.RuinDust()
        dust.set_editor_property('system', find_effect(look['system']))
        dust.set_editor_property('scale', float(look.get('scale', 1.)))
        dust.set_editor_property('colours', {k: unreal.LinearColor(*v) for k, v in look.get('colours', {}).items()})
        dust.set_editor_property('numbers', {k: float(v) for k, v in look.get('numbers', {}).items()})
        dust.set_editor_property('switches', {k: bool(v) for k, v in look.get('switches', {}).items()})
        out[slot] = dust
    return out


def build_dust_colour():
    """Only this one value: STEPS=dustcolour."""
    settings = load(DEST + 'DA_ParisRuinFall')
    settings.set_editor_property('dust_colour', unreal.LinearColor(*DUST_COLOUR))
    save(settings)


def build_settings():
    settings = data_asset('DA_ParisRuinFall', unreal.RuinFallSettings)
    rows = []
    for area, crack, fall, impact, trickle, volume in SETS:
        row = unreal.RuinFallSounds()
        for k, v in dict(crack=load(crack), fall=load(fall), impact=load(impact), trickle=load(trickle), from_wall_area=area, volume=volume).items():
            row.set_editor_property(k, v)
        rows.append(row)
    values = dict(sounds=rows, attenuation=load(SOUNDS + 'Settings/Collapse/Att_Collapse'), crack_concurrency=load(DEST + LIMITS[0][0]),
                  impact_concurrency=load(DEST + LIMITS[1][0]), trickle_concurrency=load(DEST + LIMITS[2][0]),
                  rubble_meshes=[load(KIT + 'Debris/SM_ParisHaus_Debris_%d' % i) for i in range(6)],
                  block_meshes=[load(DEST + 'Meshes/SM_ParisFall_Block_%d' % i) for i in range(8)], rail_mesh=load(DEST + 'Meshes/SM_ParisFall_Rail'),
                  heap_meshes=[load(DEST + 'Meshes/SM_ParisFall_Heap_S'), load(DEST + 'Meshes/SM_ParisFall_Heap_L')],
                  debris_system=find_effect(DEBRIS), dust_colour=unreal.LinearColor(*DUST_COLOUR), **build_dust())
    for k, v in values.items():
        settings.set_editor_property(k, v)
    save(settings)
    return settings


def build_data(info):
    settings, catalog = build_settings(), data_asset('DA_ParisRuinCatalog', unreal.RuinFallCatalog)
    pieces = catalog.get_editor_property('pieces')
    for name, house in info.items():
        asset = data_asset('DA_ParisSections_' + name, unreal.RuinSectionSet)
        asset.set_editor_property('sections', [make_row(r) for r in house['sections']])
        save(asset)
        REPORT['sets'][name] = len(house['sections'])
    for name, house in info.items():
        if house['pattern']:
            continue
        patterns = unreal.RuinPatterns()
        both = [n for n in (name, name + 'b') if n in info]
        patterns.set_editor_property('sets', [load(DEST + 'DA_ParisSections_' + n) for n in both])
        # for the walls the map holds as bare instances (BACK_); older binaries do not know these two
        for key, value in (('house_class', unreal.EditorAssetLibrary.load_blueprint_class(KIT + 'Blueprints/BP_ParisHaus_' + name)), ('house_mesh', load(KIT + 'Meshes/SM_ParisHaus_' + name))):
            try:
                patterns.set_editor_property(key, value)
            except Exception:  # noqa: BLE001
                log('no property ' + key)
        pieces['BP_ParisHaus_' + name] = patterns
    catalog.set_editor_property('pieces', pieces)
    catalog.set_editor_property('settings', settings)
    save(catalog)
    REPORT['catalog'] = [str(k) for k in catalog.get_editor_property('pieces').keys()]


def run():
    only, steps = os.environ.get('PIECES'), os.environ.get('STEPS', 'meshes,rubble,sounds,data').split(',')
    info = json.load(open(MODEL + 'sections.json'))
    info = {n: h for n, h in info.items() if not only or h['id'] in only.split(',')}
    if 'meshes' in steps:
        done = os.environ.get('SKIP_MESHES', '').split(',')
        for name, house in info.items():
            if house['id'] not in done:
                build_meshes({name: house})
                unreal.SystemLibrary.collect_garbage()
                log('meshes of %s, %d so far' % (name, REPORT['meshes']))
    if 'rubble' in steps:
        build_rubble()
    if 'sounds' in steps:
        build_sounds()
    if 'data' in steps:
        build_data(info)
    elif 'settings' in steps:
        build_settings()
    if 'dustcolour' in steps:
        build_dust_colour()
    if 'points' in steps:
        build_points(info)
    if 'courts' in steps:
        catalog = load(DEST + 'DA_ParisRuinCatalog')
        rows = json.load(open('D:/UE5Projects/RTS_Survival/Saved/Paris/ruins2/fall/courts.json'))     # from court_list.py
        catalog.set_editor_property('closed_courts', [unreal.Vector(*r[:3]) for r in rows])
        save(catalog)
        REPORT['courts'] = len(rows)


try:
    run()
except Exception as error:  # noqa: BLE001
    REPORT['errors'].append(repr(error))
    raise
finally:
    json.dump(REPORT, open(P + 'Saved/Paris/ruins2/fall/build_report.json', 'w'), indent=1)
    log('done: %d meshes, sets %s, sounds %s, errors %s' % (REPORT['meshes'], REPORT['sets'], REPORT['sounds'], REPORT['errors'][:20]))
