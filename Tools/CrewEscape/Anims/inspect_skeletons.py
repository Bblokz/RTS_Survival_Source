"""Headless inspection for the crew escape retarget: bone hierarchies, ref poses, candidate meshes, candidate clips.
Writes Saved/CrewEscape/Anims/inspect.json. Run with UnrealEditor-Cmd -run=pythonscript -script=<this file> -nullrhi.
"""
import json
import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Anims/inspect.json'
R = {}

MESHES = {
    'manny_fal': '/Game/FreeAnimationLibrary/Demo/Characters/Mannequins/Meshes/SKM_Manny_Simple',
    'manny_ar': '/Game/AssaultRifleAnims/Demo/Characters/Mannequins/Meshes/SKM_Manny',
    'infantry_master': '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Skeletons/SK_InfantryMaster',
}


def bones_of(mesh):
    comp = unreal.SkeletalMeshComponent()
    comp.set_skinned_asset_and_update(mesh)
    out = []
    pose = unreal.AnimPoseExtensions.get_reference_pose(mesh.skeleton)
    for i in range(comp.get_num_bones()):
        name = comp.get_bone_name(i)
        parent = comp.get_parent_bone(name)
        t = unreal.AnimPoseExtensions.get_ref_bone_pose(pose, name, unreal.AnimPoseSpaces.WORLD)
        loc = t.translation
        rot = t.rotation.rotator()
        out.append({'i': i, 'name': str(name), 'parent': str(parent),
                    'cs': [round(loc.x, 2), round(loc.y, 2), round(loc.z, 2)],
                    'cs_rot': [round(rot.roll, 1), round(rot.pitch, 1), round(rot.yaw, 1)]})
    return out


for key, path in MESHES.items():
    mesh = unreal.load_asset(path)
    if mesh is None:
        R[key] = 'missing'
        continue
    R[key] = {'skeleton': mesh.skeleton.get_path_name(), 'bones': bones_of(mesh)}

ar = unreal.AssetRegistryHelpers.get_asset_registry()

# Skeletal meshes on InfantryMaster_Skeleton.
inf_skel = '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Skeletons/InfantryMaster_Skeleton'
flt = unreal.ARFilter(class_paths=[unreal.TopLevelAssetPath('/Script/Engine', 'SkeletalMesh')], recursive_classes=True)
meshes = []
for ad in ar.get_assets(flt):
    tag = str(ad.get_tag_value('Skeleton'))
    if 'InfantryMaster_Skeleton' in tag or 'UnitMaster_Skeleton' in tag:
        meshes.append([str(ad.package_name), tag])
R['infantry_meshes'] = meshes

# Mesh used by the crew look-alike units.
units = {}
for bp in ['/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/Scavengers/Ger_Inf_Scavenger']:
    try:
        cls = unreal.load_class(None, bp + '.' + bp.split('/')[-1] + '_C')
        cdo = unreal.get_default_object(cls)
        m = cdo.get_editor_property('mesh')
        units[bp] = m.get_skinned_asset().get_path_name() if m and m.get_skinned_asset() else None
    except Exception as e:  # noqa: BLE001
        units[bp] = 'ERR ' + repr(e)
R['units'] = units

# Squad units with Mosin in their name.
cands = []
flt = unreal.ARFilter(package_paths=['/Game/RTS_Survival/Blueprints/Squads'], recursive_paths=True,
                      class_paths=[unreal.TopLevelAssetPath('/Script/Engine', 'Blueprint')])
for ad in ar.get_assets(flt):
    n = str(ad.asset_name)
    if 'Mosin' in n or 'TankCrew' in n or 'Crew' in n:
        cands.append(str(ad.package_name))
R['mosin_bps'] = cands

# Candidate clips on any skeleton.
KEYS = ['jump', 'land', 'fall', 'stumble', 'roll', 'hurt', 'injur', 'crawl', 'getup', 'get_up', 'prone', 'climb',
        'vault', 'ladder', 'mantle', 'wounded', 'stagger', 'knock', 'dive', 'flinch', 'hit_react', 'hitreact']
flt = unreal.ARFilter(class_paths=[unreal.TopLevelAssetPath('/Script/Engine', 'AnimSequence')], recursive_classes=True)
clips = []
for ad in ar.get_assets(flt):
    n = str(ad.asset_name).lower()
    p = str(ad.package_name)
    if any(k in n for k in KEYS) or 'UnarmedProne' in p or 'LandingRoll' in p:
        clips.append([p, str(ad.get_tag_value('Skeleton')).split('.')[-1].rstrip("'"),
                      str(ad.get_tag_value('SequenceLength')), str(ad.get_tag_value('NumberOfSampledFrames'))])
R['clips'] = sorted(clips)

# Existing IK rig assets.
rigs = {}
for p in ['/Game/RTS_HB/DEMO/Topdown_template/Characters/Mannequins/Rigs/IK_Mannequin',
          '/Game/RTS_HB/DEMO/Topdown_template/Characters/Mannequins/Rigs/RTG_Mannequin',
          '/Game/RTS_HB/DEMO/Topdown_template/Characters/Mannequin_UE4/Rigs/IK_UE4_Mannequin']:
    a = unreal.load_asset(p)
    if a is None:
        rigs[p] = 'missing'
        continue
    info = {'class': a.get_class().get_name()}
    if isinstance(a, unreal.IKRigDefinition):
        c = unreal.IKRigController.get_controller(a)
        info['mesh'] = c.get_skeletal_mesh().get_path_name() if c.get_skeletal_mesh() else None
        info['root'] = str(c.get_retarget_root())
        info['chain_props'] = [p for p in dir(c.get_retarget_chains()[0]) if not p.startswith('_')] if c.get_retarget_chains() else []
        info['chains'] = [[str(c.get_retarget_chain_start_bone(ch.chain_name)), str(c.get_retarget_chain_end_bone(ch.chain_name)),
                           str(ch.chain_name), str(c.get_retarget_chain_goal(ch.chain_name))] for ch in c.get_retarget_chains()]
    rigs[p] = info
R['rigs'] = rigs

# Retarget-related python API surface (names only) so the build script uses what exists.
R['api'] = {
    'IKRigController': [m for m in dir(unreal.IKRigController) if not m.startswith('_')],
    'IKRetargeterController': [m for m in dir(unreal.IKRetargeterController) if not m.startswith('_')],
    'IKRetargetBatchOperation': [m for m in dir(unreal.IKRetargetBatchOperation) if not m.startswith('_')],
}

json.dump(R, open(OUT, 'w'), indent=1)
print('INSPECT DONE')
