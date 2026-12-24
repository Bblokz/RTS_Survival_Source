"""Imports the junctions of 2026-12-22 (compact Tee and Cross, both Ys, both bend Tees) of all three field trench kits as
new assets, with their vehicle ramps, and builds M_FieldTrench_BankCut.

Set JUNCTION_PIECES before running to import only those and leave M_FieldTrench_BankCut alone. The pieces of 2026-12-23:
JUNCTION_PIECES = ['Tee_Bend_45', 'Bend_45_Tight'].

Uses the German import's mesh settings (ue_field_trench_import.py) and the kits of ue_import_straight_62.py. An existing
piece is deleted first: an import over a mesh that has an LOD group saves empty LODs. The pieces and the two older kits
are left alone. Result: Saved/FieldTrenchJunctions.txt.
Run: UnrealEditor-Cmd <project> -run=pythonscript -script=<this file>
"""
import json
import os
import sys
import traceback

import unreal

TOOLS = 'D:/UE5Projects/RTS_Survival/Source/Tools/'
BLENDER = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/'
TRENCHES = '/Game/RTS_Survival/Blueprints/Environment/Trenches/'
RUS_BAG = '/Game/SandBagPack/Materials/MI_Rus_SandBag_01'
BANK = TRENCHES + 'FieldTrench/Materials/M_FieldTrench_Bank'
PIECES = globals().get('JUNCTION_PIECES') or [
    'Tee_Compact', 'Cross_Compact', 'Y_45', 'Y_45_Back', 'Tee_Bend_15', 'Tee_Bend_30']
KITS = [
    ('SM_FieldTrench_', BLENDER + 'GerDefenses/FieldTrenches/Exports',
     TOOLS + 'FieldTrenches/field_trench_kit.json', TRENCHES + 'FieldTrench/Meshes', None),
    ('SM_SovFieldTrench_', BLENDER + 'SovietsStuff/FieldTrenches/Exports',
     TOOLS + 'FieldTrenches/sov_field_trench_kit.json', TRENCHES + 'SovFieldTrench/Meshes',
     {'SovTrench_Wood': TRENCHES + 'SovFieldTrench/Materials/M_SovFieldTrench_Wood', 'RL_Sandbag': RUS_BAG,
      'FieldTrench_Bank': BANK}),
    ('SM_SteppeFieldTrench_', BLENDER + 'Environment/Kursk/FieldTrenches/Exports',
     TOOLS + 'SkirmishMaps/Kursk/Trench/steppe_field_trench_kit.json', TRENCHES + 'SteppeFieldTrench/Meshes',
     {'SteppeTrench_Wood': TRENCHES + 'SteppeFieldTrench/Materials/M_SteppeFieldTrench', 'RL_Sandbag': RUS_BAG,
      'FieldTrench_Bank': BANK}),
]
RESULT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()),
                      'FieldTrenchJunctions.txt')
lines = []
subsystem = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)


def import_kit(prefix, exports, manifest, mesh_dir, materials):
    names = [prefix + piece for piece in PIECES]
    for name in names:
        for asset in (name, name + '_Ramp'):
            if unreal.EditorAssetLibrary.does_asset_exist(f'{mesh_dir}/{asset}'):
                unreal.EditorAssetLibrary.delete_asset(f'{mesh_dir}/{asset}')
    scope = {'__name__': 'trench_import', 'STEPS': ['none'], 'BLENDER_EXPORTS': exports, 'MANIFEST': manifest,
             'MESH_DIR': mesh_dir, 'ONLY_PIECES': names}
    exec(open(TOOLS + 'FieldTrenches/ue_field_trench_import.py').read(), scope)
    if materials:
        scope['MATERIALS'] = materials
    scope['import_meshes']()
    scope['import_ramps']()
    records = {p['name']: p for p in json.load(open(manifest))['pieces']}
    for name in names:
        mesh = unreal.load_asset(f'{mesh_dir}/{name}')
        ramp = unreal.load_asset(f'{mesh_dir}/{name}_Ramp')
        bounds = mesh.get_bounding_box()
        lods = [subsystem.get_number_verts(mesh, lod) for lod in range(subsystem.get_lod_count(mesh))]
        slots = [s.material_interface.get_name() if s.material_interface else None for s in mesh.static_materials]
        good = all(lods) and None not in slots and ramp is not None and all(
            mesh.find_socket(s['name']) for s in records[name]['sockets']) and abs(
            bounds.max.x - records[name]['bounds_max'][0]) < 0.5
        lines.append(f'{"OK" if good else "BAD"} {name} lods {lods} slots {slots} '
                     f'x {bounds.min.x:.1f}..{bounds.max.x:.1f} y {bounds.min.y:.1f}..{bounds.max.y:.1f}')


try:
    if not globals().get('JUNCTION_PIECES'):
        sys.path.append(TOOLS + 'FieldTrenches')
        import ue_field_trench_bank_material as bank
        cut = bank.build(cut=True)
        lines.append(f'{"OK" if not bank.g.failures else "BAD"} {cut.get_name()} failures {bank.g.failures}')
    for kit in KITS:
        import_kit(*kit)
except Exception:
    lines.append('BAD ' + traceback.format_exc())
with open(RESULT, 'w') as handle:
    handle.write('\n'.join(lines) + '\nDONE\n')
