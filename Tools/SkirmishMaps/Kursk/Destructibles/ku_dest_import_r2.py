"""Kursk destructible props, second set, step 1 of 3: textures, material, shell-hole material and meshes. Runs INSIDE the
editor (-nullrhi is fine). The working code is that of ku_dest_import.py, on a private copy of that module with other names:
the first set, its atlas and its module in this session stay as they are.
Source: D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/Kursk/ (pieces_r2.json, FBX/, Textures/).
Makes, only under /Game/RTS_Survival/Blueprints/Environment/Kursk/:
  Textures/T_KU_DestructibleR2_{BC,N,ORM}
  Materials/M_KU_DestructibleR2, MI_KU_DestructibleR2, M_KU_DestructibleR2_WallHoles, MI_KU_DestructibleR2_WallHoles
            (a second master, because the texture samples of M_KU_Destructible are not parameters)
  Meshes/SM_KU_*   (9 props, 9 remnants, 13 debris pieces)
Idempotent. A CHANGED FBX is refused: add a suffix to REVISION, then run the three _r2 scripts again.
KU_DEST_FORCE=1 rebuilds textures and materials. Last line: RESULT ku_dest_import_r2 OK | FAIL <why>
"""
import importlib.util
import json
import os
import sys
import traceback

import unreal

TOOLS = 'D:/UE5Projects/RTS_Survival/Source/Tools/'
FOLDER = TOOLS + 'SkirmishMaps/Kursk/Destructibles/'
REPORT = 'D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Kursk/agents/props_r2/import_report.json'
REVISION = {}                 # mesh name -> suffix of its current asset, e.g. {'SM_KU_Telega': '_v2'}
NAME = 'KU_DestructibleR2'


def private_copy(name):
    """A module of the first set under its own name, but not registered: changing its globals changes nobody else's."""
    spec = importlib.util.spec_from_file_location(name, FOLDER + name + '.py')
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)       # __name__ is the module name, so its run() does not start
    return module


base = private_copy('ku_dest_import')
EAL = base.EAL
base.REVISION = REVISION
base.SLOT = 'M_' + NAME
base.MASTER = base.MATERIALS + '/M_' + NAME
base.INSTANCE = base.MATERIALS + '/MI_' + NAME
base.HOLES_INSTANCE = base.MATERIALS + '/MI_' + NAME + '_WallHoles'
base.HOLES_INNER_COLOR = (0.10, 0.08, 0.06)      # charred wood and sooty brick
FIRST_NAMES = {key.replace('T_KU_Destructible', 'T_' + NAME): key for key in base.TEXTURE_SETUP}
base.TEXTURE_SETUP = {new: base.TEXTURE_SETUP[old] for new, old in FIRST_NAMES.items()}
base.pieces = lambda: json.load(open(base.SOURCE + 'pieces_r2.json'))['pieces']
# separate boards and logs: heavy reduction shreds them. The hay stack is one closed skin and takes the usual steps.
base.THIN = tuple(n for n, row in base.pieces().items() if row['group'] == 'main' and n != 'SM_KU_HayStack')


def require_validated():
    """Only final FBX files may come in: a mesh that is imported once needs a new asset name after every change."""
    table, proof = base.SOURCE + 'pieces_r2.json', base.SOURCE + 'validation_r2.json'
    if not os.path.exists(proof) or os.path.getmtime(proof) < os.path.getmtime(table):
        raise RuntimeError('the FBX files are not validated yet: run validate_fbx_r2.py in Blender first')
    if json.load(open(proof))['problems']:
        raise RuntimeError('validation_r2.json lists problems: fix the FBX files first')


def run():
    report, problems = {'meshes': {}}, []
    try:
        require_validated()
        table = base.pieces()
        made, count = base.import_textures()
        report['textures_imported'] = count
        # build_master of the first set asks for its textures by their old names
        report['materials'] = base.build_materials({FIRST_NAMES[new]: tex for new, tex in made.items()})
        instance = unreal.load_asset(base.INSTANCE)
        todo = []
        for name, row in table.items():
            path = base.mesh_path(name)
            if not EAL.does_asset_exist(path):
                todo.append(row)
            elif str(EAL.get_metadata_tag(unreal.load_asset(path), base.SHA_TAG) or '') in ('', 'None'):
                problems.append(f'{name}: exists without a source hash (an earlier run stopped half way); delete it, run again')
            elif not base.is_current(path, base.SOURCE + row['fbx']):
                problems.append(f'{name}: the FBX changed; add a REVISION suffix in ku_dest_import_r2.py')
        unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
        try:
            for row in todo:
                base.finish_mesh(row, base.import_mesh(row), instance)
        finally:
            unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
        report['meshes_imported'] = [row['name'] for row in todo]
        for name, row in table.items():
            bad, info = base.check_mesh(row, unreal.load_asset(base.mesh_path(name)))
            report['meshes'][name] = info
            problems += [f'{name}: {b}' for b in bad]
    except Exception as error:  # noqa: BLE001
        print(traceback.format_exc())
        problems.append(repr(error))
    report['problems'] = problems
    os.makedirs(os.path.dirname(REPORT), exist_ok=True)
    json.dump(report, open(REPORT, 'w'), indent=1, default=str)
    print('ku_dest_import_r2: textures %s, materials %s, meshes imported %d of %d, report %s' % (
        report.get('textures_imported'), report.get('materials'), len(report.get('meshes_imported', [])),
        len(report['meshes']), REPORT))
    print('RESULT ku_dest_import_r2 ' + ('OK' if not problems else 'FAIL ' + '; '.join(problems)[:1500]))
    return not problems


if __name__ != 'ku_dest_import_r2':      # run when exec'd or run as a file; not when the other two scripts import it
    run()
