# saves the PRIVATE trial copy (run_trial8.sh with PARIS_KEEP=1), so that the frame cost of a trial can be measured before the real map is touched
import os
assert os.environ.get("PARIS_MAP") and "/TMP_Paris_terrain" in pc.MAP_PATH and not pc.nav_busy()
unreal.SystemLibrary.collect_garbage()
print("private copy saved", unreal.EditorLoadingAndSavingUtils.save_packages([pc.world().get_outermost()], False), os.path.getsize(pc.UMAP))
