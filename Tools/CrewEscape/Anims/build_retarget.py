"""Headless step 1: build the IK rigs and the IK retargeter Manny -> InfantryMaster under CrewEscape/Retarget.
Re-runnable: existing assets are deleted and rebuilt. Writes Saved/CrewEscape/Anims/build_retarget.json.

  UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file> -unattended -nopause -nosplash
      -nullrhi -DisablePlugins=Fab,BpGeneratorUltimate
"""
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import unreal  # noqa: E402
import ce_anim_common as C  # noqa: E402

EAL = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
SRC = unreal.RetargetSourceOrTarget.SOURCE
TGT = unreal.RetargetSourceOrTarget.TARGET
R = {'log': []}

RIG_SRC = C.RET_PATH + '/IK_CE_Manny'
RIG_TGT = C.RET_PATH + '/IK_CE_Infantry'
RTG = C.RET_PATH + '/RTG_CE_Manny_To_Infantry'
POSE_NAME = 'CE_AutoAligned'


def log(msg):
    R['log'].append(str(msg))
    unreal.log('CEBUILD ' + str(msg))


def fresh(path, cls, factory):
    if EAL.does_asset_exist(path):
        EAL.delete_asset(path)
    folder, name = path.rsplit('/', 1)
    return TOOLS.create_asset(name, folder, cls, factory)


def build_rig(path, mesh_path):
    rig = fresh(path, unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
    ctrl = unreal.IKRigController.get_controller(rig)
    mesh = unreal.load_asset(mesh_path)
    ctrl.set_skeletal_mesh(mesh)
    ok = ctrl.apply_auto_generated_retarget_definition()
    log(f'{path}: auto retarget definition applied={ok}')
    try:
        fb = ctrl.apply_auto_fbik()
        log(f'{path}: auto fbik={fb}')
    except Exception as e:  # noqa: BLE001
        log(f'{path}: auto fbik ERR {e!r}')
    chains = []
    for ch in ctrl.get_retarget_chains():
        n = ch.chain_name
        chains.append([str(n), str(ctrl.get_retarget_chain_start_bone(n)), str(ctrl.get_retarget_chain_end_bone(n)),
                       str(ctrl.get_retarget_chain_goal(n))])
    R[path] = {'root': str(ctrl.get_retarget_root()), 'chains': chains, 'solvers': ctrl.get_num_solvers(),
               'goals': [str(g.get_editor_property('goal_name')) for g in ctrl.get_all_goals()]}
    log(f'{path}: root={R[path]["root"]} chains={len(chains)} solvers={R[path]["solvers"]} goals={R[path]["goals"]}')
    return rig, ctrl


rig_src, ctrl_src = build_rig(RIG_SRC, C.PACKS['FAL']['mesh'])
rig_tgt, ctrl_tgt = build_rig(RIG_TGT, C.TARGET_MESH)

# One source rig for all Manny packs: prove each pack's mesh is compatible.
for pack, info in C.PACKS.items():
    log(f'source rig compatible with {pack} mesh: {ctrl_src.is_skeletal_mesh_compatible(unreal.load_asset(info["mesh"]))}')
for key, path in C.CREW_MESHES.items():
    log(f'target rig compatible with {key} mesh: {ctrl_tgt.is_skeletal_mesh_compatible(unreal.load_asset(path))}')

rtg = fresh(RTG, unreal.IKRetargeter, unreal.IKRetargetFactory())
rc = unreal.IKRetargeterController.get_controller(rtg)
rc.set_ik_rig(SRC, rig_src)
rc.set_ik_rig(TGT, rig_tgt)
rc.set_preview_mesh(SRC, unreal.load_asset(C.PACKS['FAL']['mesh']))
rc.set_preview_mesh(TGT, unreal.load_asset(C.TARGET_MESH))
log('AutoMapChainType: ' + str([m for m in dir(unreal.AutoMapChainType) if m.isupper()]))
rc.auto_map_chains(unreal.AutoMapChainType.EXACT, True)
mapping = []
for ch in ctrl_tgt.get_retarget_chains():
    mapping.append([str(ch.chain_name), str(rc.get_source_chain(ch.chain_name))])
R['mapping'] = mapping
unmapped = [m[0] for m in mapping if m[1] in ('None', '')]
log(f'chain mapping: {mapping}; unmapped target chains: {unmapped}')
if unmapped:
    rc.auto_map_chains(unreal.AutoMapChainType.FUZZY, False)
    R['mapping_fuzzy'] = [[str(ch.chain_name), str(rc.get_source_chain(ch.chain_name))]
                          for ch in ctrl_tgt.get_retarget_chains()]
    log(f'after fuzzy: {R["mapping_fuzzy"]}')

# Retarget pose: a named target pose, auto-aligned to the source's bone directions.
pose = rc.create_retarget_pose(POSE_NAME, TGT)
rc.set_current_retarget_pose(pose, TGT)
rc.auto_align_all_bones(TGT)
offsets = {}
for b in ['pelvis', 'spine_01', 'clavicle_l', 'upperarm_l', 'lowerarm_l', 'hand_l', 'upperarm_r', 'lowerarm_r',
          'hand_r', 'thigh_l', 'calf_l', 'foot_l', 'thigh_r', 'calf_r', 'foot_r', 'neck_01', 'head']:
    q = rc.get_rotation_offset_for_retarget_pose_bone(b, TGT)
    r = q.rotator()
    offsets[b] = [round(r.roll, 1), round(r.pitch, 1), round(r.yaw, 1)]
R['target_pose_offsets'] = offsets
R['target_root_offset'] = str(rc.get_root_offset_in_retarget_pose(TGT))
log(f'target retarget pose {pose}: offsets {offsets}')

# Settings snapshot.
R['root_settings'] = rc.get_root_settings().export_text()
R['global_settings'] = rc.get_global_settings().export_text()
R['root_chain_settings'] = rc.get_retarget_chain_settings('Root').export_text() if 'Root' in [m[0] for m in mapping] else None
log('root settings: ' + R['root_settings'])
log('global settings: ' + R['global_settings'])
log('Root chain settings: ' + str(R['root_chain_settings']))

# Limb IK: blend the hand/foot goals to the source positions (scaled by the height ratio, ~1.01), so contacts with
# the ground and the ledge match the source. FK alone left hands ~5 cm lower in prone poses (longer UE4 torso).
IK_BLEND = float(os.environ.get('CE_IK_BLEND', '1.0'))
for chain in ['LeftArm', 'RightArm', 'LeftLeg', 'RightLeg']:
    settings = rc.get_retarget_chain_settings(chain)
    ik = settings.get_editor_property('ik')
    ik.set_editor_property('blend_to_source', IK_BLEND)
    settings.set_editor_property('ik', ik)
    rc.set_retarget_chain_settings(chain, settings)
R['limb_ik_blend_to_source'] = IK_BLEND
R['limb_chain_settings'] = {c: rc.get_retarget_chain_settings(c).export_text() for c in ['LeftArm', 'LeftLeg']}
log(f'limb IK blend to source = {IK_BLEND}')

# Root motion: exactly one mechanism, the Root Motion Generator op copying the source root (scaled by height ratio),
# with the height copied from the source root (climbs move the root up).
ops_before = [rc.get_retarget_op_at_index(i).get_class().get_name() for i in range(rc.get_num_retarget_ops())]
log(f'ops before: {ops_before}')
log('RootMotionSource: ' + str([m for m in dir(unreal.RootMotionSource) if m.isupper()]))
log('RootMotionHeightSource: ' + str([m for m in dir(unreal.RootMotionHeightSource) if m.isupper()]))
idx = None
for i in range(rc.get_num_retarget_ops()):
    if isinstance(rc.get_retarget_op_at_index(i), unreal.RootMotionGeneratorOp):
        idx = i
if idx is None:
    idx = rc.add_retarget_op(unreal.RootMotionGeneratorOp)
op = rc.get_retarget_op_at_index(idx)
op.set_editor_property('root_motion_source', unreal.RootMotionSource.COPY_FROM_SOURCE_ROOT)
op.set_editor_property('root_height_source', unreal.RootMotionHeightSource.COPY_HEIGHT_FROM_SOURCE)
op.set_editor_property('source_root_bone', 'root')
op.set_editor_property('target_root_bone', 'root')
op.set_editor_property('target_pelvis_bone', 'pelvis')
op.set_editor_property('propagate_to_non_retargeted_children', True)
R['root_motion_op'] = {p: str(op.get_editor_property(p)) for p in
                       ['root_motion_source', 'root_height_source', 'source_root_bone', 'target_root_bone',
                        'target_pelvis_bone', 'propagate_to_non_retargeted_children', 'maintain_offset_from_pelvis',
                        'rotate_with_pelvis', 'global_offset']}
R['ops'] = [rc.get_retarget_op_at_index(i).get_class().get_name() for i in range(rc.get_num_retarget_ops())]
log(f'ops after: {R["ops"]} root motion op: {R["root_motion_op"]}')

for p in [RIG_SRC, RIG_TGT, RTG]:
    ok = EAL.save_asset(p, only_if_is_dirty=False)
    log(f'save {p}: {ok}')
C.dump('build_retarget.json', R)
print('CE_BUILD_DONE')
