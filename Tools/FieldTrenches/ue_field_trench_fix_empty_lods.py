"""Replaces the German field trench kit meshes (SM_FieldTrench_*, not the _Ramp meshes) with fresh imports, and checks
both kits: every LOD has vertices and the built bounds are sane.

Why (2026-11-27): the German pieces were invisible in game. The assets had been reimported over themselves (earth bank,
2026-11-12) and had gone bad:
  - LOD 1-3 were empty (UStaticMesh::SetLODGroup saved empty raw meshes into them), so from the RTS camera, where the
    pieces draw LOD 1+, nothing was drawn, and loading the cached render data hit the
    "SerializedElementSize == ElementSize" ensure;
  - builds of the old assets were not repeatable: unwelded vertices, NeverStream on, and bounds and distance field
    volumes of zero, NaN or 1e18 (the renderer's "OriginX <= OriginMax" ensure once a dug piece turned opaque);
    removing the empty LODs or touching the build settings only moved the garbage around.
The same FBX files imported into new assets build correctly every time (as the Soviet kit, imported fresh, always
did), so the old assets are deleted and imported again at the same paths; references are by path and keep working.

Run in a throwaway editor (the user's editor must be closed or reload the meshes afterwards):
    UnrealEditor-Cmd.exe <project>.uproject -nullrhi -unattended -nosplash -NoLiveCoding
        -DisablePlugins=Fab,BpGeneratorUltimate
        -ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall
        -ExecutePythonScript=Source/Tools/FieldTrenches/ue_field_trench_fix_empty_lods.py
Set the environment variable TRENCH_KIT_CHECK_ONLY=1 to only check. Result: Saved/FieldTrenchLods/result.txt; the last
line is RESULT PASS/FAIL.
"""
import math
import os

import unreal

GERMAN_DIR = '/Game/RTS_Survival/Blueprints/Environment/Trenches/FieldTrench/Meshes'
SOVIET_DIR = '/Game/RTS_Survival/Blueprints/Environment/Trenches/SovFieldTrench/Meshes'
IMPORT_SCRIPT = 'D:/UE5Projects/RTS_Survival/Source/Tools/FieldTrenches/ue_field_trench_import.py'
OUT = 'D:/UE5Projects/RTS_Survival/Saved/FieldTrenchLods/result.txt'
CHECK_ONLY = os.environ.get('TRENCH_KIT_CHECK_ONLY', '0') == '1'
# A kit piece is at most ~7 m long and ~9.5 m wide with its bank; built bounds beyond this are garbage.
MAXIMUM_PIECE_EXTENT_CM = 2000.0

subsystem = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
eal = unreal.EditorAssetLibrary


def german_piece_names():
    names = []
    for path in eal.list_assets(GERMAN_DIR, recursive=False, include_folder=False):
        name = path.split('.')[-1]
        if name.startswith('SM_FieldTrench_') and not name.endswith('_Ramp'):
            names.append(name)
    return sorted(names)


def reimport_fresh(names, lines):
    for name in names:
        deleted = eal.delete_asset(f'{GERMAN_DIR}/{name}')
        lines.append(f'DELETED {name} {deleted}')
    import_globals = {'__name__': 'ue_field_trench_import', 'MESH_DIR': GERMAN_DIR, 'ONLY_PIECES': names,
                      'STEPS': ['meshes']}
    with open(IMPORT_SCRIPT) as handle:
        exec(compile(handle.read(), IMPORT_SCRIPT, 'exec'), import_globals)


def lod_vertex_counts(mesh):
    return [subsystem.get_number_verts(mesh, lod) for lod in range(subsystem.get_lod_count(mesh))]


def check_mesh(mesh):
    """Returns the problem with the mesh, or an empty string."""
    counts = lod_vertex_counts(mesh)
    extent = mesh.get_bounds().box_extent
    values = (extent.x, extent.y, extent.z)
    if any(count == 0 for count in counts):
        return f'empty LOD verts={counts}'
    if any(math.isnan(v) or v <= 0.0 or v > MAXIMUM_PIECE_EXTENT_CM for v in values):
        return f'bounds extent={values}'
    if mesh.get_editor_property('never_stream'):
        return 'never_stream'
    return ''


def main():
    lines = []
    if not CHECK_ONLY:
        reimport_fresh(german_piece_names(), lines)
    failures = 0
    for folder in (GERMAN_DIR, SOVIET_DIR):
        for path in eal.list_assets(folder, recursive=False, include_folder=False):
            mesh = unreal.load_asset(path.split('.')[0])
            if not isinstance(mesh, unreal.StaticMesh) or mesh.get_name().endswith('_Ramp'):
                continue
            problem = check_mesh(mesh)
            failures += 1 if problem else 0
            lines.append(f'{"FAIL" if problem else "OK"} {mesh.get_name()} verts={lod_vertex_counts(mesh)} {problem}')
    lines.append(f'RESULT {"FAIL" if failures else "PASS"} failures={failures}')
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, 'w') as handle:
        handle.write('\n'.join(lines) + '\n')
    unreal.log('FIELD_TRENCH_LODS ' + lines[-1])


main()
unreal.SystemLibrary.quit_editor()
