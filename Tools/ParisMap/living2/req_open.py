import os, sys, json, math, time
unreal.EditorLoadingAndSavingUtils.load_map(os.environ["LIV2_MAP"])
W2 = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
if W2.get_path_name().split(".")[0] != os.environ["LIV2_MAP"]:
    raise RuntimeError("wrong map open: " + W2.get_path_name())
print("open", W2.get_path_name(), len(unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()), "actors")
_t0 = time.time()
_defer = lambda: time.time() - _t0 > 15.0        # collision and instances settle
