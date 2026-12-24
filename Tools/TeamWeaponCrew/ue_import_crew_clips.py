"""Imports team weapon crew clips (FBX from Blender) and builds their FullBody montages and crew prop notifies.

Commandlet (DebugGame, so the crew prop notify class exists; keep BpGeneratorUltimate enabled for the montage slot):
  UnrealEditor-Win64-DebugGame-Cmd.exe <uproject> -run=pythonscript -script=<this file> -unattended -nullrhi
      -DisablePlugins=Fab
Input: the manifest named by the environment variable TWCREW_MANIFEST (json):
  {"clips": [{"fbx": "D:/.../AN_TW_LefH18_Loader.FBX",         clip from Blender (its json lies next to it)
              "folder": "Crew/LefH18",                          under TeamWeaponAnims
              "fps": 24,                                        optional; for an asset that was first imported at 24 fps
              "montage": "Montage_TW_LefH18_Loader",            optional; default Montage_ + the clip name sans AN_
              "props": {"ik_hand_gun": {"mesh": "/Game/...", "scale": [1, 1, 1], "yaw": 0}}}]}  per prop bone
Crews of the gun pits (plain skeletal meshes, no squad units) use two more manifest keys:
  "root": "/Game/.../GerPits/Crew/"    folder root instead of TeamWeaponAnims (also allowed per clip)
  "slot": "DefaultSlot"                montage slot of UGunPitCrewAnimInstance; an existing montage is left as it is
A clip with "montage": null (an idle that is played as a sequence) gets no montage.
"name" gives the asset another name than the file; "props": null leaves the prop windows out (a gun pit moves its
round itself, see UGunPitCrewComponent).
The prop windows (show_from_s / show_to_s per bone) come from the clip's own json, written by the generator.
Output: Saved/TWCrewAnims/import_<manifest name>.json with every imported clip, its length and montage path.
"""
import json
import os
import unreal

ANIMS = '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/TeamWeaponAnims/'
SKELETON = '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Skeletons/InfantryMaster_Skeleton'
SLOT = 'FullBody'
NOTIFY_TRACK = 'CrewProps'
BLEND_SECONDS = 0.25

EAL = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
LIB = unreal.AnimationLibrary


def log(text):
    unreal.log_warning('TWCREW_IMPORT ' + text)


def anim_options(fps=None):
    options = unreal.FbxImportUI()
    options.automated_import_should_detect_type = False
    options.mesh_type_to_import = unreal.FBXImportType.FBXIT_ANIMATION
    options.import_mesh = False
    options.import_animations = True
    options.import_materials = False
    options.import_textures = False
    options.skeleton = unreal.load_asset(SKELETON)
    data = options.anim_sequence_import_data
    data.set_editor_property('animation_length', unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME)
    data.set_editor_property('remove_redundant_keys', False)
    data.set_editor_property('import_bone_tracks', True)
    if fps:  # a sequence keeps the frame rate of its first import; only multiples or factors may replace it
        data.set_editor_property('use_default_sample_rate', False)
        data.set_editor_property('custom_sample_rate', int(fps))
    return options


def import_sequence(fbx, folder, name, fps=None):
    task = unreal.AssetImportTask()
    task.filename = fbx
    task.destination_path = folder
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    task.options = anim_options(fps)
    AT.import_asset_tasks([task])
    sequence = unreal.load_asset(folder + '/' + name)
    if sequence is None:
        raise RuntimeError('import failed: ' + fbx)
    sequence.set_editor_property('enable_root_motion', False)
    return sequence


def set_prop_notifies(sequence, clip_info, prop_meshes):
    """One notify state per prop window; the old track goes first so a reimport does not stack windows."""
    if NOTIFY_TRACK in [str(name) for name in LIB.get_animation_notify_track_names(sequence)]:
        LIB.remove_animation_notify_track(sequence, NOTIFY_TRACK)
    windows = clip_info.get('props', []) if prop_meshes is not None else []
    if not windows:
        return 0
    LIB.add_animation_notify_track(sequence, NOTIFY_TRACK)
    length = sequence.get_play_length()
    added = 0
    for window in windows:
        setup = prop_meshes.get(window['bone'])
        if setup is None:
            raise RuntimeError('Missing mesh mapping for %s on %s' % (window['bone'], sequence.get_name()))
        mesh = unreal.load_asset(setup['mesh'])
        if mesh is None:
            raise RuntimeError('Missing prop mesh: ' + setup['mesh'])
        intervals = window.get('windows_s') or [(window.get('show_from_s', 0.0), window.get('show_to_s', length))]
        for begin, finish in intervals:
            start = max(0.0, float(begin))
            end = min(length, float(finish))
            if end - start < 0.02:
                continue
            notify = LIB.add_animation_notify_state_event(sequence, NOTIFY_TRACK, start, end - start,
                                                          unreal.AnimNotifyState_TeamWeaponCrewProp)
            scale = setup.get('scale', [1.0, 1.0, 1.0])
            transform = unreal.Transform(location=unreal.Vector(*setup.get('offset', [0.0, 0.0, 0.0])),
                                         rotation=unreal.Rotator(roll=setup.get('roll', 0.0),
                                                                 pitch=setup.get('pitch', 0.0),
                                                                 yaw=setup.get('yaw', 0.0)),
                                         scale=unreal.Vector(*scale))
            notify.set_editor_property('prop_mesh', mesh)
            notify.set_editor_property('attach_bone', window['bone'])
            notify.set_editor_property('relative_transform', transform)
            added += 1
    return added


def ensure_montage(sequence, folder, montage_name, clip_kind, slot=SLOT):
    path = folder + '/' + montage_name
    if slot != SLOT and EAL.does_asset_exist(path):
        return unreal.load_asset(path), 'kept'
    if not EAL.does_asset_exist(path):
        factory = unreal.AnimMontageFactory()
        factory.set_editor_property('source_animation', sequence)
        factory.set_editor_property('target_skeleton', unreal.load_asset(SKELETON))
        AT.create_asset(montage_name, folder, unreal.AnimMontage, factory)
    montage = unreal.load_asset(path)
    # Squad crew clips only show through the FullBody slot; a new montage is made on DefaultSlot.
    reply = unreal.UECPScriptBridge.dispatch('animation', 'set_montage_slot_name',
                                             json.dumps({'montage_path': path, 'new_slot_name': slot}))
    if not json.loads(reply).get('ok'):
        raise RuntimeError('Slot assignment failed: ' + str(reply))
    if clip_kind == 'reload':
        # Keep the last pickup frame before the return to idle begins.
        montage.set_editor_property('blend_out_trigger_time', 0.0)
    for blend_name in ('blend_in', 'blend_out'):
        blend = montage.get_editor_property(blend_name)
        blend.set_editor_property('blend_time', BLEND_SECONDS)
        montage.set_editor_property(blend_name, blend)
    return montage, str(reply)[:160]


def main():
    manifest_path = os.environ['TWCREW_MANIFEST']
    with open(manifest_path) as handle:
        manifest = json.load(handle)
    report = []
    for clip in manifest['clips']:
        fbx = clip['fbx']
        name = clip.get('name') or os.path.splitext(os.path.basename(fbx))[0]
        folder = (clip.get('root', manifest.get('root', ANIMS)) + clip['folder']).rstrip('/')
        info_path = os.path.splitext(fbx)[0] + '.json'
        clip_info = json.load(open(info_path)) if os.path.exists(info_path) else {}
        sequence = import_sequence(fbx, folder, name, clip.get('fps'))
        notifies = set_prop_notifies(sequence, clip_info, clip.get('props', {}))
        montage_name = clip.get('montage', 'Montage_' + name.split('_', 1)[1])
        montage, slot_reply = None, 'no montage'
        if montage_name:
            montage, slot_reply = ensure_montage(sequence, folder, montage_name, clip_info.get('kind'),
                                                 manifest.get('slot', SLOT))
        saved = EAL.save_loaded_asset(sequence, False) and (montage is None or EAL.save_loaded_asset(montage, False))
        entry = {'clip': name, 'sequence': folder + '/' + name,
                 'montage': folder + '/' + montage_name if montage else None,
                 'length_s': sequence.get_play_length(), 'montage_length_s': montage.get_play_length() if montage else 0.0,
                 'authored_length_s': clip_info.get('length_s'), 'prop_windows': notifies, 'saved': bool(saved)}
        report.append(entry)
        log('%s len=%.3f montage_len=%.3f props=%d saved=%s slot=%s' % (
            name, entry['length_s'], entry['montage_length_s'], notifies, saved, slot_reply))
    out_name = 'import_' + os.path.splitext(os.path.basename(manifest_path))[0] + '.json'
    with open(unreal.Paths.project_saved_dir() + 'TWCrewAnims/' + out_name, 'w') as handle:
        json.dump(report, handle, indent=1)
    if failed := [entry['clip'] for entry in report if not entry['saved']]:
        raise RuntimeError('Failed to save clips: ' + ', '.join(failed))
    log('DONE %d clips' % len(report))


main()
