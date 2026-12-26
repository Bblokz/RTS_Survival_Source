"""Paris street set, step 1: textures, materials, meshes, cover sockets. Commandlet:
  run_locked.py ue paris-streets -- UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this> -unattended -nullrhi ...
Importer and shell-hole copy come from the Kursk props (ku_dest_import.py, on a private copy); the master is our own, because
theirs has fixed textures and no vertex colour. A changed FBX needs a REVISION suffix, never a re-import over an existing mesh.
STREETS_FORCE=1 rebuilds textures and materials. Last line: RESULT streets_import OK | FAIL <why>"""
import importlib.util
import json
import os
import sys
import traceback

import unreal

HERE = 'D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/streets/'
sys.path.insert(0, HERE)
import streets_table as tab  # noqa: E402

KURSK = 'D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps/Kursk/Destructibles/'
REVISION = json.load(open(HERE + 'revision.json')) if os.path.exists(HERE + 'revision.json') else {}
NAME = 'ParisStreets'


def private_copy(name):
    if KURSK not in sys.path:
        sys.path.insert(0, KURSK)
    spec = importlib.util.spec_from_file_location(name, KURSK + name + '.py')
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


b = private_copy('ku_dest_import')
EAL, MEL, PROP = b.EAL, b.MEL, b.PROP
b.SOURCE, b.ROOT = tab.SOURCE, tab.ROOT
b.TEXTURES, b.MATERIALS, b.MESHES = (tab.ROOT + x for x in ('/Textures', '/Materials', '/Meshes'))
b.MASTER, b.INSTANCE = b.MATERIALS + '/M_' + NAME, b.MATERIALS + '/MI_' + NAME
b.HOLES_INSTANCE = b.INSTANCE + '_WallHoles'
b.SLOT, b.REVISION, b.SHA_TAG = NAME, REVISION, 'ParisSourceSha1'
b.HOLES_INNER_COLOR = (0.07, 0.055, 0.045)
b.TEXTURE_SETUP = {f'T_{NAME}_{k}': b.TEXTURE_SETUP[f'T_KU_Destructible_{k}'] for k in ('BC', 'N', 'ORM')}
b.forced = lambda: os.environ.get('STREETS_FORCE') == '1'
GLASS = {'MI_ParisSignal_Closed': (1.0, 0.33, 0.05), 'MI_ParisSignal_Opened': (0.12, 1.0, 0.28)}


def rows():
    out = json.load(open(tab.SOURCE + 'pieces.json'))
    for name, row in out.items():
        row['name'] = name
        row.setdefault('group', 'main')
    return out


def lods_for(row):
    if row['group'] == 'debris':
        return None
    n = row['tris']
    if n > 6000:
        return [(1.0, 1.0), (0.55, 0.35), (0.25, 0.14), (0.10, 0.05)]
    if n > 1200:
        return [(1.0, 1.0), (0.5, 0.16), (0.22, 0.06)]
    return [(1.0, 1.0), (0.5, 0.08)]


b.pieces, b.lods_for = rows, lods_for


def build_master(textures):
    if EAL.does_asset_exist(b.MASTER):
        m = unreal.load_asset(b.MASTER)
        for _ in range(30):
            if MEL.get_num_material_expressions(m) == 0:
                break
            MEL.delete_all_material_expressions(m)
    else:
        m = unreal.AssetToolsHelpers.get_asset_tools().create_asset('M_' + NAME, b.MATERIALS, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_OPAQUE)
    m.set_editor_property('two_sided', False)
    for flag in ('used_with_static_lighting', 'used_with_niagara_mesh_particles', 'used_with_instanced_static_meshes'):
        m.set_editor_property(flag, True)
    ok = []
    new = lambda c, x, y: MEL.create_material_expression(m, c, x, y)  # noqa: E731
    wire = lambda a, o, c, i: ok.append((MEL.connect_material_expressions(a, o, c, i), f'{a.get_name()}.{o}->{c.get_name()}.{i}'))  # noqa: E731
    pin = lambda a, o, p: ok.append((MEL.connect_material_property(a, o, p), str(p)))  # noqa: E731

    def tex(k, sampler, y):
        t = new(unreal.MaterialExpressionTextureSampleParameter2D, -900, y)
        t.set_editor_property('parameter_name', k)
        t.set_editor_property('texture', textures[f'T_{NAME}_{k}'])
        t.set_editor_property('sampler_type', sampler)
        return t
    S = unreal.MaterialSamplerType
    bc, nm, orm = tex('BC', S.SAMPLERTYPE_COLOR, -300), tex('N', S.SAMPLERTYPE_NORMAL, 0), tex('ORM', S.SAMPLERTYPE_MASKS, 300)
    vc = new(unreal.MaterialExpressionVertexColor, -900, 600)
    tint = new(unreal.MaterialExpressionVectorParameter, -900, -520)
    tint.set_editor_property('parameter_name', 'Tint')
    tint.set_editor_property('default_value', unreal.LinearColor(1, 1, 1, 1))
    a, c, d, e, g = (new(unreal.MaterialExpressionMultiply, x, y) for x, y in ((-600, -400), (-350, -350), (-600, 300), (-600, 700), (-350, 700)))
    wire(bc, 'RGB', a, 'A'), wire(tint, '', a, 'B'), wire(a, '', c, 'A'), wire(vc, 'R', c, 'B'), pin(c, '', PROP.MP_BASE_COLOR)
    pin(nm, 'RGB', PROP.MP_NORMAL)
    wire(orm, 'R', d, 'A'), wire(vc, 'R', d, 'B'), pin(d, '', PROP.MP_AMBIENT_OCCLUSION)
    pin(orm, 'G', PROP.MP_ROUGHNESS), pin(orm, 'B', PROP.MP_METALLIC)
    glow = new(unreal.MaterialExpressionVectorParameter, -900, 760)
    glow.set_editor_property('parameter_name', 'GlassColor')
    glow.set_editor_property('default_value', unreal.LinearColor(0, 0, 0, 1))
    power = new(unreal.MaterialExpressionScalarParameter, -600, 860)
    power.set_editor_property('parameter_name', 'GlassGlow')
    power.set_editor_property('default_value', 0.0)
    wire(vc, 'G', e, 'A'), wire(glow, '', e, 'B'), wire(e, '', g, 'A'), wire(power, '', g, 'B'), pin(g, '', PROP.MP_EMISSIVE_COLOR)
    MEL.recompile_material(m)
    b.save(m)
    bad = [w for good, w in ok if not good]
    if bad:
        raise RuntimeError('master: failed links ' + str(bad))
    return m


b.build_master = build_master


def glass_instances():
    for name, colour in GLASS.items():
        path = b.MATERIALS + '/' + name
        mi = unreal.load_asset(path) if EAL.does_asset_exist(path) else unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, b.MATERIALS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(mi, unreal.load_asset(b.MASTER))
        MEL.set_material_instance_vector_parameter_value(mi, 'GlassColor', unreal.LinearColor(*colour, 1))
        MEL.set_material_instance_scalar_parameter_value(mi, 'GlassGlow', 14.0)
        MEL.update_material_instance(mi)
        b.save(mi)


_import = b.import_mesh


def import_mesh(row):
    """The Kursk importer drops vertex colours; ours carry the baked shade."""
    keep = unreal.VertexColorImportOption.REPLACE
    ui = unreal.FbxImportUI()
    for k, v in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False,
                     mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items():
        ui.set_editor_property(k, v)
    data = ui.get_editor_property('static_mesh_import_data')
    for k, v in dict(combine_meshes=True, auto_generate_collision=False, one_convex_hull_per_ucx=True, generate_lightmap_u_vs=False,
                     normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS, vertex_color_import_option=keep).items():
        data.set_editor_property(k, v)
    task = unreal.AssetImportTask()
    for k, v in dict(filename=b.SOURCE + row['fbx'], destination_path=b.MESHES, destination_name=b.asset_name(row['name']), automated=True,
                     save=False, replace_existing=False, options=ui).items():
        task.set_editor_property(k, v)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    mesh = unreal.load_asset(b.mesh_path(row['name']))
    if not isinstance(mesh, unreal.StaticMesh):
        raise RuntimeError('import made nothing for ' + row['name'])
    return mesh


b.import_mesh = import_mesh


def set_sockets():
    for name, row in tab.COVER.items():
        mesh = unreal.load_asset(b.mesh_path('SM_Paris_' + name))
        for s in list(mesh.get_sockets_by_tag('')):
            mesh.remove_socket(s)
        count = {}
        for kind, x, y, yaw in row['sockets']:
            count[kind] = count.get(kind, 0) + 1
            s = unreal.StaticMeshSocket(mesh)
            s.set_editor_property('socket_name', f'{kind}_{count[kind]}')
            s.set_editor_property('relative_location', unreal.Vector(x, y, 0))
            s.set_editor_property('relative_rotation', unreal.Rotator(roll=0, pitch=0, yaw=yaw))
            mesh.add_socket(s)
        mesh.modify()
        b.save(mesh)


def keep_loaded(textures):
    """One atlas for the whole set, always on screen: 11 MB for good, and never a blurred poster."""
    for t in textures.values():
        if not t.get_editor_property('never_stream'):
            t.set_editor_property('never_stream', True)
            b.save(t)


def run():
    problems, report = [], {}
    try:
        textures, made = b.import_textures()
        report['textures'] = made
        keep_loaded(textures)
        report['never_stream'] = [t.get_editor_property('never_stream') for t in textures.values()]
        report['materials'] = b.build_materials(textures)
        glass_instances()
        table, todo = rows(), []
        for name, row in table.items():
            path = b.mesh_path(name)
            if not EAL.does_asset_exist(path):
                todo.append(row)
            elif not b.is_current(path, b.SOURCE + row['fbx']):
                problems.append(name + ': FBX changed, raise its suffix in revision.json')
        unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
        instance = unreal.load_asset(b.INSTANCE)
        for row in todo:
            b.finish_mesh(row, import_mesh(row), instance)
        unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
        report['imported'] = [r['name'] for r in todo]
        signal = unreal.load_asset(b.mesh_path('SM_Paris_MetroStation_Signal'))
        signal.set_material(0, unreal.load_asset(b.MATERIALS + '/MI_ParisSignal_Closed'))
        b.save(signal)
        set_sockets()
        report['meshes'] = {}
        for name, row in table.items():
            bad, info = b.check_mesh(row, unreal.load_asset(b.mesh_path(name)))
            report['meshes'][name] = info
            problems += [f'{name}: {x}' for x in bad if not (name.endswith('_Signal') and x.startswith('material'))]
    except Exception as error:  # noqa: BLE001
        print(traceback.format_exc())
        problems.append(repr(error))
    report['problems'] = problems
    json.dump(report, open(tab.SAVED + 'import_report.json', 'w'), indent=1, default=str)
    print('streets_import: imported %d, materials %s' % (len(report.get('imported', [])), report.get('materials')))
    print('RESULT streets_import ' + ('OK' if not problems else 'FAIL ' + '; '.join(problems)[:1800]))
    return not problems


def owner_status():
    import subprocess
    out = subprocess.run(['powershell', '-NoProfile', '-File', 'D:/UE5Projects/RTS_Survival/Source/Tools/AgentEditor/status.ps1'],
                         capture_output=True, text=True).stdout
    return (out.split() or ['UNKNOWN'])[0]


if __name__ != 'streets_import':
    STATUS = owner_status()
    print('streets_import: owner status ' + STATUS)
    if STATUS not in ('AWAY', 'WORKING', 'PLAYTESTING'):      # only our own new assets are written here
        print('RESULT streets_import FAIL owner status ' + STATUS)
    elif run() and os.environ.get('STREETS_ONLY_IMPORT') != '1':
        import streets_blueprints                             # same process: slots on the shared PC are scarce
        streets_blueprints.run()
