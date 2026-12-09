"""One-off (2026-12-09): the pools now spawn their own crystals (URadixitePoolCrystalsComponent), so the
Resource_Radixite_Crystal_NoDecal actors rp_place.py used to put around them on the test map would double the field.
Loads the test map, deletes the RPOOL_*_Crystal_* actors and saves it. Run it in the throwaway rendering editor
(rp_server.py / rp_cmd.py): saving this landscape map from a -run=pythonscript commandlet crashes (2026-12-09).
Not run yet."""
import unreal

DST = "/Game/RTS_Survival/Maps/TestRadixitePools/RTS_RadixitePools_Test"
LES = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
LES.load_level(DST)
gone = 0
for a in EAS.get_all_level_actors():
    if a.get_actor_label().startswith("RPOOL_") and "_Crystal_" in a.get_actor_label():
        EAS.destroy_actor(a)
        gone += 1
pools = [a.get_actor_label() for a in EAS.get_all_level_actors() if a.get_actor_label().startswith("RPOOL_")]
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
# SaveCurrentLevel crashes in a commandlet (no level editor); save_map works headless.
saved = unreal.EditorLoadingAndSavingUtils.save_map(world, DST) if gone else "nothing to do"
print("RP_STRIP removed %d crystal actors; pools left %s; saved %s" % (gone, pools, saved))
