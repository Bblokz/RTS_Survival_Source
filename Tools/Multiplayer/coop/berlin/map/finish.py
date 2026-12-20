"""Step 6, after every `CoopBerlinData -Generate`: the map definition lists the generated packages and their digest."""
import unreal

ROOT = "/Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Berlin"
A = unreal.CoopBerlinAuthoring
E = unreal.EditorAssetLibrary
MAP = unreal.load_asset(ROOT + "/DA_CoopBerlin_Map")
PATHS = sorted(str(p) for p in E.list_assets(ROOT + "/DataAssets/Generated", False, False))
SEAL = A.get_text(unreal.load_asset(ROOT + "/DataAssets/Generated/DA_CoopBerlin_Manifest"), "Seal")
print("packages", len(PATHS), "seal", SEAL)
print(A.set_text(MAP, "Encounters", "(" + ",".join('"%s"' % p for p in PATHS) + ")") or "encounters ok")
print(A.set_text(MAP, "ManifestDigest", SEAL) or "digest ok")
print("saved", E.save_loaded_asset(MAP, False))
print("gate", A.gate_problem(unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()))
