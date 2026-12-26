"""Sets FlameDamageFactor (environment DEA_FACTOR) in DA_WAR_PurpleDeath and nothing else. Run through set_factor.sh."""
import os, unreal
PATH, value = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/Death/DA_WAR_PurpleDeath", float(os.environ["DEA_FACTOR"])
data = unreal.load_asset(PATH)
before = data.get_editor_property("flame_damage_factor")
data.set_editor_property("flame_damage_factor", value)
ok = unreal.EditorAssetLibrary.save_asset(PATH, only_if_is_dirty=False)
unreal.log("WARDEA factor %s -> %s, bloom hits %s, saved %s; WARDEA DONE fails=%d" % (before, data.get_editor_property("flame_damage_factor"), data.get_editor_property("bloom_hits"), ok, not ok))
