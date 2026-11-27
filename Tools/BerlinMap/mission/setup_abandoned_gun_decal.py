"""Abandoned team weapon marker (owner 2026-11-26: fix the "M_DecalMaterial not set" error every crewless gun gave).
Creates MI_TeamWeapon_AbandonedRing (a white copy of the pit-capture border ring: "re-crew me") and sets it, sized to
each gun's footprint, as FTeamWeaponDecalManager.M_DecalMaterial / M_DecalSize on every team weapon Blueprint.
Run in my own UECP editor: python ep.py <port> setup_abandoned_gun_decal.py   (re-runnable)
"""
import unreal

SRC_MI = '/Game/RTS_Survival/Blueprints/Environment/CaptureObjects/GerPits/Materials/MI_GerPitCapture_Border_Flak37'
DST_DIR = '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Materials'
DST_NAME = 'MI_TeamWeapon_AbandonedRing'
TEAM_WEAPONS = ['/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Flak37mm/Ger_TW_Flak37MM', '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Flak88Wheels/Ger_TW_Flak88', '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/LefhHowitzer/BP_TW_Lefh', '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/LFH18/BP_TW_Lefh18', '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/LFH18/BP_TW_Sfh18', '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Morser210MM/BP_TW_Morser', '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Pak38_50mm/Ger_TW_Pak38', '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Pak40_75MM/Ger_TW_Pak40', '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/120Mortar/BP_TW_Rus120MM_Mortar', '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/120Mortar/BP_TW_Rus120MM_Mortar_Soviet', '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/53K_45MM/Rus_TW_53K_45mm', '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/53K_45MM/Rus_TW_53K_45mm_Soviet', '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/80MMMortar/BP_TW_Rus80MM_Mortar', '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/80MMMortar/BP_TW_Rus80MM_Mortar_Soviet', '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/B4_203MM/BP_TW_B4', '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/B4_203MM/BP_TW_B4_Soviet', '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/BS3_100MM/Rus_TW_BS3_100mm', '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/MaximMG/Rus_TW_Maxim', '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/MaximMG/Rus_TW_Maxim_Soviet', '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/ML20_152MM/BP_TW_ML20', '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/SovietHowitzer/BP_TW_M1938', '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/SovietHowitzer/BP_TW_M1938_Soviet', '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/Zis_76MM/Rus_TW_Zis3_76', '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/Zis_76MM/Rus_TW_Zis3_76_Soviet', '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/WheeledMortar/BP_TW_Ger80MM_Mortar']
RING_RADIUS = 0.8222222  # the ring's radius as a fraction of the decal half size (source MI)
MARGIN = 1.25            # ring this much outside the gun's widest half extent
DEPTH = 150.0            # decal projection depth (cm), above and below the gun's pivot


def log(text):
    print('ABANDONED_DECAL ' + text)


def material():
    path = f'{DST_DIR}/{DST_NAME}'
    mi = unreal.load_asset(path)
    if mi is None:
        mi = unreal.EditorAssetLibrary.duplicate_asset(SRC_MI, path)
    mel = unreal.MaterialEditingLibrary
    white = unreal.LinearColor(1.0, 1.0, 1.0, 1.0)
    mel.set_material_instance_vector_parameter_value(mi, 'RingColor', white)
    mel.set_material_instance_vector_parameter_value(mi, 'ChevronColor', white)
    mel.update_material_instance(mi)
    log(f'material {path} saved={unreal.EditorAssetLibrary.save_asset(path, False)}')
    return mi


def mesh_extent(path):
    """Half extent of the gun's skeletal mesh asset (test spawns of team weapons fail in the editor world)."""
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    bp = unreal.load_asset(path)
    for handle in sds.k2_gather_subobject_data_for_blueprint(bp):
        obj = lib.get_object_for_blueprint(lib.get_data(handle), bp)
        if isinstance(obj, unreal.SkeletalMeshComponent):
            mesh = obj.get_editor_property('skeletal_mesh_asset') or obj.get_editor_property('skeletal_mesh')
            if mesh:
                return mesh.get_bounds().box_extent
    return unreal.Vector(250, 250, 100)


def main():
    mi = material()
    tw_base = unreal.load_class(None, '/Script/RTS_Survival.TeamWeapon')
    for path in TEAM_WEAPONS:
        name = path.split('/')[-1]
        cls = unreal.load_class(None, f'{path}.{name}_C')
        if cls is None or not unreal.MathLibrary.class_is_child_of(cls, tw_base):
            continue
        ext = mesh_extent(path)
        half = max(200.0, max(ext.x, ext.y) * MARGIN / RING_RADIUS)
        cdo = unreal.get_default_object(cls)
        decal = cdo.get_editor_property('m_team_weapon_decal_manager')
        decal.set_editor_property('m_decal_material', mi)
        decal.set_editor_property('m_decal_size', unreal.Vector(DEPTH, half, half))
        cdo.set_editor_property('m_team_weapon_decal_manager', decal)
        saved = unreal.EditorAssetLibrary.save_asset(path, False)
        log(f'{name} ring half {half:.0f} cm saved={saved}')


main()
