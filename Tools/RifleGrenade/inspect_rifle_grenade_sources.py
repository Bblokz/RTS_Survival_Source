"""Reads the facts the Schiessbecher kit is built on and exports the Mauser rifle for Blender (runs in a headless
editor, see run_rifle_grenade_editor.sh). Writes Saved/RifleGrenade/inspect.json and source/<mesh>.fbx + textures."""
import json
import os

import unreal

OUT_DIR = 'D:/UE5Projects/RTS_Survival/Saved/RifleGrenade'
SRC_DIR = OUT_DIR + '/source'
SQUADS = '/Game/RTS_Survival/Blueprints/Squads/'
RIFLE_MESH = SQUADS + 'InfantryWeapons/German/Mauser/Mesh/SM_Ger_InfWeapon_MAUSER'
ANIMS = SQUADS + 'SquadUnits/Anims/'
POSES = [ANIMS + 'AO_Rifle_Standing/AO_Rifle_Centre', ANIMS + 'AO_Rifle_Standing/AO_Rifle_Up',
         ANIMS + 'AO_Rifle_Standing/AO_RIfle_CentreUP', ANIMS + 'AO_Crouch_Rifle/Crouch_Rifle_Base',
         ANIMS + 'AO_Crouch_Rifle/Crouch_Rifle_Up45', ANIMS + 'AO_Crouch_Rifle/Crouch_Rifle_Idle_Sequence',
         ANIMS + 'Grenade/TPP_Grenade_ThrowHalf']


def export(asset, exporter, filename):
    task = unreal.AssetExportTask()
    task.object = asset
    task.filename = filename
    task.automated = True
    task.replace_identical = True
    task.prompt = False
    task.exporter = exporter
    return bool(unreal.Exporter.run_asset_export_task(task))


def safe(obj, prop):
    try:
        value = obj.get_editor_property(prop)
    except Exception as error:  # noqa: BLE001 - report what is missing
        return 'ERR ' + str(error)[:80]
    return str(value)


def squad_facts(report):
    for path in ('Ger/Squad_Ger_Mauser', 'Ger/Barracks_Infantry/JagerTrupp/Squad_Ger_JagerTrupp'):
        bp = unreal.load_asset(SQUADS + path)
        cdo = unreal.get_default_object(bp.generated_class())
        entry = {'class': bp.generated_class().get_name()}
        for comp in cdo.get_components_by_class(unreal.ActorComponent):
            entry.setdefault('components', []).append(comp.get_class().get_name() + ':' + comp.get_name())
            if isinstance(comp, unreal.RTSComponent):
                entry['subtype'] = safe(comp, 'squad_subtype') if True else ''
                entry['rts_props'] = {p: safe(comp, p) for p in ('unit_type', 'squad_subtype', 'subtype')}
        report['squads'][path] = entry


def weapon_facts(report):
    bp = unreal.load_asset(SQUADS + 'InfantryWeapons/German/Mauser/Ger_Weapon_Mauser')
    cdo = unreal.get_default_object(bp.generated_class())
    report['weapon'] = {p: safe(cdo, p) for p in ('field_kit_mesh_technology', 'field_kit_mesh')}
    mesh = unreal.load_asset(RIFLE_MESH)
    bounds = mesh.get_bounding_box()
    report['rifle'] = {
        'bounds': [[bounds.min.x, bounds.min.y, bounds.min.z], [bounds.max.x, bounds.max.y, bounds.max.z]],
        'sockets': [{'name': str(s.socket_name), 'loc': [s.relative_location.x, s.relative_location.y,
                                                         s.relative_location.z],
                     'rot': [s.relative_rotation.roll, s.relative_rotation.pitch, s.relative_rotation.yaw],
                     'scale': [s.relative_scale.x, s.relative_scale.y, s.relative_scale.z]}
                    for s in mesh.get_editor_property('sockets')],
        'materials': [str(m.material_interface.get_path_name()) if m.material_interface else None
                      for m in mesh.get_editor_property('static_materials')],
        'fbx': export(mesh, unreal.StaticMeshExporterFBX(), SRC_DIR + '/SM_Ger_InfWeapon_MAUSER.fbx')}
    textures = []
    for slot in mesh.get_editor_property('static_materials'):
        material = slot.material_interface
        while isinstance(material, unreal.MaterialInstance):
            for value in material.get_editor_property('texture_parameter_values'):
                texture = value.parameter_value
                if texture and texture.get_editor_property('compression_settings').name in ('TC_DEFAULT',):
                    filename = '%s/%s.tga' % (SRC_DIR, texture.get_name())
                    textures.append([str(value.parameter_info.name), texture.get_path_name(),
                                     export(texture, unreal.TextureExporterTGA(), filename)])
            material = material.get_editor_property('parent')
    report['rifle']['textures'] = textures


def anim_facts(report):
    for path in POSES:
        anim = unreal.load_asset(path)
        if anim is None:
            report['anims'][path] = 'missing'
            continue
        report['anims'][path] = {'additive': safe(anim, 'additive_anim_type'),
                                 'ref_pose': safe(anim, 'ref_pose_type'),
                                 'length': anim.get_play_length(),
                                 'skeleton': anim.get_editor_property('skeleton').get_path_name()}
    skeleton = unreal.load_asset(SQUADS + 'SquadUnits/Skeletons/InfantryMaster_Skeleton')
    anim = unreal.load_asset(POSES[3])
    pose = unreal.AnimPoseExtensions.get_anim_pose_at_time(anim, 0.0, unreal.AnimPoseEvaluationOptions())
    report['bones'] = [str(b) for b in unreal.AnimPoseExtensions.get_bone_names(pose)]
    report['skeleton_sockets'] = [str(s.socket_name) + '@' + str(s.bone_name)
                                  for s in skeleton.get_editor_property('sockets')] if skeleton else []


def rus_squads(report):
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    found = registry.get_assets_by_path(SQUADS + 'Rus', recursive=True)
    report['rus_squads'] = sorted(str(a.package_name) for a in found
                                  if 'Mosin' in str(a.asset_name) or 'Squad' in str(a.asset_name))


def main():
    os.makedirs(SRC_DIR, exist_ok=True)
    report = {'squads': {}, 'anims': {}}
    for step in (squad_facts, weapon_facts, anim_facts, rus_squads):
        try:
            step(report)
        except Exception as error:  # noqa: BLE001 - keep the other steps
            report[step.__name__ + '_error'] = str(error)
    with open(OUT_DIR + '/inspect.json', 'w') as handle:
        json.dump(report, handle, indent=1)
    unreal.log_warning('RIFLE_GRENADE_INSPECT done')


try:
    main()
finally:
    unreal.SystemLibrary.quit_editor()
