"""Trial of the corrected meshes: copies of the live ones in Tests/Turn, the new files imported over them, every slot compared. Live assets are only read.
Then, read only: which materials on Velbert's meshes are two-sided (for check_winding.py). Headless: sh run_assets.sh <this file> trial"""
import json
import os
import sys

os.environ.update(DTH_STEPS="none", S_BP="0", S_AGAIN="1", S_ONLY="Canister Basket Embers Wagon Shelter Story_none", DTH_TRIAL="Tests/Turn")
sys.path[:0] = ["D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/death"]
import unreal  # noqa: E402
import build_assets as ba  # noqa: E402

LIVE, HERE = ba.LIVE + "/Meshes", ba.MESHES
names = [a.rsplit("/", 1)[1].split(".")[0] for a in ba.eal.list_assets(LIVE, recursive=False)]
for n in names:
    if not ba.eal.does_asset_exist(HERE + "/" + n):
        ba.check(ba.eal.duplicate_asset(LIVE + "/" + n, HERE + "/" + n), "copy " + n)
OLD = ["Canister", "CanisterTorn", "Basket", "BasketFallen", "Embers", "Sign", "Briar_A", "Briar_B", "Briar_C"]
ba.AGAIN[:] = ["SM_VEL_DTH_" + n for n in OLD]
ba.meshes()
import build_sites  # noqa: E402,F401
bad = 0
for n in names:
    a, b = unreal.load_asset(LIVE + "/" + n), unreal.load_asset(HERE + "/" + n)
    x, y = ([m.material_interface.get_name() if m.material_interface else None for m in q.static_materials] for q in (a, b))
    if x != y:
        bad += 1
        ba.say("BAD slots %s live %s trial %s" % (n, x, y))
ba.say("TRIAL DONE meshes %d bad %d fails %s" % (len(names), bad, ba.fails))
out, reg = {}, unreal.AssetRegistryHelpers.get_asset_registry()
for data in reg.get_assets_by_path("/Game/RTS_Survival/Blueprints/Environment/Velbert", recursive=True):
    if str(data.asset_class_path.asset_name) != "StaticMesh" or "/Tests/" in str(data.package_name):
        continue
    mesh = data.get_asset()
    if mesh:
        out[str(data.package_name)] = [[str(m.material_slot_name), m.material_interface.get_name() if m.material_interface else None, bool(m.material_interface and m.material_interface.is_two_sided()) if hasattr(unreal.MaterialInterface, "is_two_sided") else None] for m in mesh.static_materials]
json.dump(out, open("V:/RR_Velbert/death/runs/slots_two_sided.json", "w"), indent=1)
ba.say("LIST %d meshes, is_two_sided known: %s" % (len(out), hasattr(unreal.MaterialInterface, "is_two_sided")))
