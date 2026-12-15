"""Unreal Python authoring for the German roof shrapnel kit. Run after surface.py --roof."""
from pathlib import Path
import sys
import unreal as u

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import setup_field_kit_roof_grenade as kit

ASSETS = u.EditorAssetLibrary
ART = '/Game/RTS_Survival/Blueprints/Turrets/StandaloneTurrets/RusShrapnel/'
VEH = '/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/'
JAGD = VEH + 'Ger_Medium/JagdPanzerIV70/'
HETZER = VEH + 'Ger_Light/Hetzer/'
kit.KIT_TECH = 'Tech_FieldKit_RoofShrapnel'
kit.GUNNER = kit.GERMAN + '/Ger_EIT_RoofShrapnel'
kit.KIT_HOSTS = [JAGD+'Ger_Vehicle_JagdPanzerIV70', HETZER+'Ger_Vehicle_Hetzer']
kit.KIT_MOUNT_NAME = 'RoofShrapnelMount'
kit.SOCKET_NAME = 'KitRoofShrapnel'
kit.SOCKETS = [
    (JAGD+'Meshes/SM_JagdPanzerIV70_Hull', (-6, -42, 114)),
    (JAGD+'Meshes/SM_JagdPanzerIV70_Ambush_Hull', (-6, -42, 114)),
    (HETZER+'Mesh/SM_Hetzer_Camo_Hull', (14, 42, 110)),
    (HETZER+'Flame/Meshes/SM_HetzerFlame_Camo_Hull', (14, 42, 110)),
    (HETZER+'Mortar/Meshes/SM_HetzerMortar_Camo_Hull', (14, 42, 110)),
]
kit.TANK_SUBTYPES = ['Tank_PzIV_70', 'Tank_Hetzer']
kit.EFFECT_NAME = 'TEBP_Ger_FieldKitRoofShrapnel'
kit.RESEARCH_TITLE = '<Text_Title>Field Kit: Roof Shrapnel Cannon</>'
kit.RESEARCH_TEXT = ('A Scavenger operates a compact roof cannon on every Jagdpanzer IV/70 and Hetzer, '
                     'including all variants. He automatically fires a fan of shrapnel at nearby infantry. '
                     'Applies to vehicles already deployed and those built later this mission.')
kit.RESEARCH_COMPONENT = 'RoofShrapnelKitResearch'
kit.RESEARCH_INDEX = 12
kit.ICON = kit.ICON.replace('RoofGrenadeLauncher','RoofShrapnel')
kit.PLACEHOLDER_ICON = '/Game/RTS_Survival/Textures/GameUI/UnitIcons/Ger/Variants/T_Variant_Ger_Vehicle_JagdPanzerIV70'
kit.TURRETS_WITHOUT_MOUNT = {}

def gunner():
    task = u.AssetImportTask()
    task.filename = str(HERE.parent/'ShrapnelArt/Build/T_RoofShrapnel_BC.png')
    task.destination_path = kit.GERMAN
    task.destination_name = 'T_RoofShrapnel_BC'
    task.automated = task.replace_existing = task.save = True
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    texture = u.load_asset(kit.GERMAN+'/T_RoofShrapnel_BC')
    assert texture
    paint_path = kit.GERMAN+'/MI_RoofShrapnel'
    if not ASSETS.does_asset_exist(paint_path):
        ASSETS.duplicate_asset(ART+'MI_Shrapnel_IS3', paint_path)
    paint = u.load_asset(paint_path)
    u.MaterialEditingLibrary.set_material_instance_texture_parameter_value(paint,'IS3Diffuse',texture)
    u.MaterialEditingLibrary.update_material_instance(paint)
    assert ASSETS.save_loaded_asset(paint,False)
    path = kit.GERMAN+'/SM_RoofShrapnel'
    if not ASSETS.does_asset_exist(path):
        ASSETS.duplicate_asset(ART+'SM_Shrapnel_Slide',path)
    mesh = u.load_asset(path)
    mesh.set_material(0,paint)
    if not mesh.find_socket('RoofOutlet'):
        socket = u.StaticMeshSocket(mesh)
        socket.set_editor_property('socket_name','RoofOutlet')
        socket.set_editor_property('relative_location',u.Vector(mesh.get_bounding_box().max.x,0,0))
        mesh.add_socket(socket)
    assert ASSETS.save_loaded_asset(mesh,False)
    bp = kit.create_blueprint(kit.GUNNER,u.EmbeddedShrapnelTurret)
    u.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = u.get_default_object(bp.generated_class())
    source = u.get_default_object(kit.generated_class(kit.SOLDIER_SOURCE)).get_editor_property('SoldierMesh')
    soldier = cdo.get_editor_property('SoldierMesh')
    soldier.set_skeletal_mesh_asset(source.get_skeletal_mesh_asset())
    kit.copy_properties(source,soldier,['override_materials','anim_class','relative_location','relative_rotation','relative_scale3d'])
    # Turn the crew around the station's fixed roof ring.
    soldier.set_editor_property('relative_location',source.get_editor_property('relative_location')-u.Vector(60,0,0))
    cdo.get_editor_property('WeaponMesh').set_static_mesh(mesh)
    assert ASSETS.save_loaded_asset(bp,False)

if __name__ == '__main__':
    args = u.SystemLibrary.get_command_line()
    if '-RoofIcon' in args:
        kit.step_icon()
        assert not kit.FAILURES
        kit.step_buttons()
    elif '-RoofShared' in args:
        kit.step_icon()
        assert not kit.FAILURES
        kit.step_research()
        assert not kit.FAILURES
        kit.step_buttons()
        assert not kit.FAILURES
        kit.step_techmap()
    else:
        gunner()
        kit.step_sockets()
        kit.step_mounts()
        kit.step_effect()
    assert not kit.FAILURES, kit.FAILURES
    u.log('ROOF_KIT_DONE')

