"""Commandlet step: .../Paris/Terrain/NS_Paris_BarrelFire, the ruin fire of the project without any smoke.  Seen from above the smoke column of the
big fire was one flat grey disc over the barrel.  Same recipe command as Berlin's fires; nothing of Berlin is changed."""
import json
import unreal

TARGET = "/Game/RTS_Survival/Blueprints/Environment/Paris/Terrain/NS_Paris_BarrelFire"
RECIPE = "D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/barrel_fire.json"
with open(RECIPE, "w") as handle:
    json.dump({"systems": [{"target": TARGET, "base": "/Game/RTS_Survival/SpecialEffects/Fire/N_RTS_Fire05_DitherAA", "disable": ["Smoke_"], "stateless": []}]}, handle)
unreal.SystemLibrary.execute_console_command(None, "RTS.ImpactVfx.BuildFromRecipe " + RECIPE)
system, like = unreal.load_asset(TARGET), unreal.load_asset("/Game/RTS_Survival/Blueprints/Environment/Berlin/Atmosphere/NS_BerlinAtmo_Fire_Ruin")
if system is None:
    raise RuntimeError("system not built")
if like is not None:
    system.set_editor_property("effect_type", like.get_editor_property("effect_type"))
unreal.log_warning("PARIS_FIRE saved %s effect type %s" % (unreal.EditorAssetLibrary.save_loaded_asset(system, False), system.get_editor_property("effect_type")))
