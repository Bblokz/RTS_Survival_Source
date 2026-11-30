"""Put far cues without a sound class into RTS_SClass_Weapons (one-off after the first rollout build)."""
import unreal
FOLDER = '/Game/RTS_Survival/Sounds/WeaponSounds/FarLayers'
cls = unreal.load_asset('/Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_Weapons')
n = 0
for path in unreal.EditorAssetLibrary.list_assets(FOLDER, recursive=True):
    a = unreal.load_asset(path)
    if isinstance(a, unreal.SoundCue) and a.get_editor_property('sound_class_object') is None:
        a.set_editor_property('sound_class_object', cls)
        unreal.EditorAssetLibrary.save_loaded_asset(a, False)
        n += 1
unreal.log_warning('LR_FIXCLASS set %d' % n)
