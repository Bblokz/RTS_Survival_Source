"""Imports the 62.5 cm filler straight of all three field trench kits (2026-12-22) as new assets, with its vehicle ramp.

A Tee is 437.5 cm long, so putting one into an existing 5 m of trench leaves 62.5 cm (ARTSFieldTrench side joins).
Uses the German import's mesh settings (ue_field_trench_import.py). An existing piece is deleted first: an import over a
mesh that has an LOD group saves empty LODs.
Run: UnrealEditor-Cmd <project> -run=pythonscript -script=<this file>
"""
import json
import os
import sys

import unreal

TOOLS = 'D:/UE5Projects/RTS_Survival/Source/Tools/'
BLENDER = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/'
TRENCHES = '/Game/RTS_Survival/Blueprints/Environment/Trenches/'
RUS_BAG = '/Game/SandBagPack/Materials/MI_Rus_SandBag_01'
BANK = TRENCHES + 'FieldTrench/Materials/M_FieldTrench_Bank'
KITS = [
    ('SM_FieldTrench_Straight_62', BLENDER + 'GerDefenses/FieldTrenches/Exports',
     TOOLS + 'FieldTrenches/field_trench_kit.json', TRENCHES + 'FieldTrench/Meshes', None),
    ('SM_SovFieldTrench_Straight_62', BLENDER + 'SovietsStuff/FieldTrenches/Exports',
     TOOLS + 'FieldTrenches/sov_field_trench_kit.json', TRENCHES + 'SovFieldTrench/Meshes',
     {'SovTrench_Wood': TRENCHES + 'SovFieldTrench/Materials/M_SovFieldTrench_Wood', 'RL_Sandbag': RUS_BAG,
      'FieldTrench_Bank': BANK}),
    ('SM_SteppeFieldTrench_Straight_62', BLENDER + 'Environment/Kursk/FieldTrenches/Exports',
     TOOLS + 'SkirmishMaps/Kursk/Trench/steppe_field_trench_kit.json', TRENCHES + 'SteppeFieldTrench/Meshes',
     {'SteppeTrench_Wood': TRENCHES + 'SteppeFieldTrench/Materials/M_SteppeFieldTrench', 'RL_Sandbag': RUS_BAG,
      'FieldTrench_Bank': BANK}),
]
RESULT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()),
                      'FieldTrenchStraight62.txt')
lines = []
subsystem = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
for name, exports, manifest, mesh_dir, materials in KITS:
    for asset in (name, name + '_Ramp'):
        if unreal.EditorAssetLibrary.does_asset_exist(f'{mesh_dir}/{asset}'):
            unreal.EditorAssetLibrary.delete_asset(f'{mesh_dir}/{asset}')
    scope = {'__name__': 'trench_import', 'STEPS': ['none'], 'BLENDER_EXPORTS': exports, 'MANIFEST': manifest,
             'MESH_DIR': mesh_dir, 'ONLY_PIECES': [name]}
    exec(open(TOOLS + 'FieldTrenches/ue_field_trench_import.py').read(), scope)
    if materials:
        scope['MATERIALS'] = materials
    scope['import_meshes']()
    scope['import_ramps']()
    mesh = unreal.load_asset(f'{mesh_dir}/{name}')
    bounds = mesh.get_bounding_box()
    lods = [subsystem.get_number_verts(mesh, lod) for lod in range(subsystem.get_lod_count(mesh))]
    slots = [s.material_interface.get_name() if s.material_interface else None for s in mesh.static_materials]
    record = next(p for p in json.load(open(manifest))['pieces'] if p['name'] == name)
    good = all(lods) and None not in slots and abs(bounds.max.x - record['bounds_max'][0]) < 0.5 and all(
        mesh.find_socket(s['name']) for s in record['sockets'])
    lines.append(f'{"OK" if good else "BAD"} {name} lods {lods} slots {slots} x {bounds.min.x:.1f}..{bounds.max.x:.1f}')
with open(RESULT, 'w') as handle:
    handle.write('\n'.join(lines) + '\nDONE\n')
