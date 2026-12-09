"""Read-only export of the meshes (+ textures) the trench position pictures are rendered from
(blender_trench_position_icons.py): the stands, the guns their turret Blueprints show and a few trench pieces of
both kits. Also writes materials_dump.txt: which material every gun mesh slot and every turret Blueprint component
has in game.

Runs BarrageIcons/designs/mesh/export_mesh_icon_sources.py with its mesh list and output folder replaced, so the OBJ
and manifest layout is the one designs/mesh/game_mesh.py reads. Never saves or modifies an asset.

  UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script="<this file>" -unattended -nullrhi -nosplash -nosound
Out: Saved/TrenchPositionIcons/src/<mesh>/<mesh>.obj, textures, manifest.json; src/materials_dump.txt.
Then run convert_trench_icon_textures.py: the textures come out as Radiance HDR data under a .png name.
"""
import os
import re

import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/TrenchPositionIcons/src'
G = '/Game/RTS_Survival/'
POSITIONS = G + 'Blueprints/Environment/Trenches/TrenchPositions/Meshes/'
TRENCH = G + 'Blueprints/Environment/Trenches/FieldTrench/Meshes/'
SOV_TRENCH = G + 'Blueprints/Environment/Trenches/SovFieldTrench/Meshes/'
PITS = G + 'Blueprints/Buildings/BuildingExpansions/'
HULL_WEAPONS = G + 'Blueprints/Turrets/Russian/HullWeapons/Meshes/'
MESHES = [
    POSITIONS + 'SM_TrenchPosition_GunPost',
    POSITIONS + 'SM_TrenchPosition_GunPost_Sov',
    POSITIONS + 'SM_TrenchPosition_Step',
    POSITIONS + 'SM_TrenchPosition_MortarBed',
    POSITIONS + 'SM_TrenchPosition_ScissorScope',
    # The MG 42 position: the DShK rig (tripod, cradle) with its Gun bone hidden and this MG 42 at 0.2 on that bone.
    G + 'Meshes/Weapons/Ranged/StaticDefense/MG42/MG42',
    PITS + 'RusDShKPit/Meshes/SK_DShKPit_Gun',
    PITS + 'GerPits/Meshes/Panzerschreck/SK_GerPanzerschreckPit_Gun',
    # Shown at 0.56.
    G + 'Blueprints/GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/Sdkfz251_MortarTW/Mortar/SK_GrW34_251MortarTW',
    TRENCH + 'SM_FieldTrench_Straight_250_A',
    TRENCH + 'SM_FieldTrench_Straight_250_B',
    TRENCH + 'SM_FieldTrench_Straight_125',
    TRENCH + 'SM_FieldTrench_End',
    SOV_TRENCH + 'SM_SovFieldTrench_Straight_250_A',
    SOV_TRENCH + 'SM_SovFieldTrench_Straight_250_B',
    SOV_TRENCH + 'SM_SovFieldTrench_Straight_250_C',
    # Only for its material M_IS2: the DShK rig's one slot carries that name but has no material assigned.
    HULL_WEAPONS + 'IS-3_TopMG',
]
# Textures no exported material points at.
EXTRA_TEXTURES = {
    'IS-3_TopMG': [HULL_WEAPONS + 'IS2_1944_Normal_OpenGL'],
}
# The turret Blueprints of the positions (TrenchModificationTypes.cpp) and their parent.
TURRETS = [
    G + 'Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/SKDFZ-7/Turrets/Ger_BP_EmbTurret_HQ_MG42',
    PITS + 'GerPits/Turrets/RTS_BP_EmbTurret_GerPit_Panzerschreck',
    G + 'Blueprints/GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/Sdkfz251_MortarTW/Turrets/Ger_EmbTurret_251MortarTW',
    PITS + 'RusDShKPit/Turrets/RTS_BP_EmbTurret_RusDShKPit',
    G + 'Blueprints/Turrets/EmbeddedTurrets/RTS_BP_EmbeddedTurretMaster',
]
GUN_MESHES = [MESHES[5], MESHES[6], MESHES[7], MESHES[8]]

HERE = os.path.dirname(os.path.abspath(__file__))
EXPORTER = os.path.join(HERE, '..', 'BarrageIcons', 'designs', 'mesh', 'export_mesh_icon_sources.py')
with open(EXPORTER, encoding='utf-8') as handle:
    source = handle.read()
source = re.sub(r'^OUT = .*$', 'OUT = %r' % OUT, source, count=1, flags=re.M)
source = re.sub(r'^MESHES = \[.*?^\]', 'MESHES = %r' % MESHES, source, count=1, flags=re.M | re.S)
os.makedirs(OUT, exist_ok=True)
exporter = {'__name__': '__main__', '__file__': EXPORTER}
exec(compile(source, EXPORTER, 'exec'), exporter)

for mesh_name, textures in EXTRA_TEXTURES.items():
    for texture_path in textures:
        try:
            exporter['export_texture'](texture_path, os.path.join(OUT, mesh_name))
        except Exception as error:  # noqa: BLE001
            unreal.log_warning('TRENCH_ICON_EXPORT extra texture failed {} {}'.format(texture_path, error))


# ----------------------------------------------------------------------------------------------- materials in game

def material_name(material):
    return material.get_path_name() if material is not None else 'NONE'


def dump_materials():
    lines = []
    for mesh_path in GUN_MESHES:
        mesh = unreal.load_asset(mesh_path)
        slots = mesh.materials if isinstance(mesh, unreal.SkeletalMesh) else mesh.static_materials
        lines.append('mesh {}'.format(mesh_path))
        for index, slot in enumerate(slots):
            lines.append('  slot {} {} = {}'.format(index, slot.material_slot_name,
                                                    material_name(slot.material_interface)))
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    for turret_path in TURRETS:
        blueprint = unreal.load_asset(turret_path)
        lines.append('blueprint {}'.format(turret_path))
        if blueprint is None:
            lines.append('  MISSING')
            continue
        for handle in subsystem.k2_gather_subobject_data_for_blueprint(blueprint):
            data = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle)
            component = unreal.SubobjectDataBlueprintFunctionLibrary.get_object_for_blueprint(data, blueprint)
            if not isinstance(component, unreal.MeshComponent):
                continue
            overrides = [material_name(m) for m in component.get_editor_property('override_materials')]
            lines.append('  component {} ({}) override_materials = {}'.format(
                component.get_name(), component.get_class().get_name(), overrides))
    with open(os.path.join(OUT, 'materials_dump.txt'), 'w', encoding='utf-8') as dump:
        dump.write('\n'.join(lines))
    unreal.log('TRENCH_ICON_EXPORT materials dump written, {} lines'.format(len(lines)))


try:
    dump_materials()
except Exception as error:  # noqa: BLE001
    unreal.log_error('TRENCH_ICON_EXPORT materials dump failed {}'.format(error))
unreal.log('TRENCH_ICON_EXPORT DONE')
