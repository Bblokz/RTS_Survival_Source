"""Reads only: the birds of the flocks as they are saved, in a fresh editor.  Prints BIRDS OK or the fault."""
import sys
sys.path[:0] = ["D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/livingcity"]
from lct_common import *      # noqa: E402,F401,F403
WANT = {"FlockPigeon": 0.9, "FlockSwift": 1.6, "FlockGull": 1.1, "RoostPigeonAir": 1.0, "RoostGullAir": 1.0}; got = {}
for n, size in WANT.items():
    mi, mesh = unreal.load_asset(MATERIALS + "/MI_WAR_LCT_" + n), unreal.load_asset(MESHES + "/SM_WAR_LCT_" + n)
    if mi is None or mesh is None: error("does not load", n); continue
    got[n] = round(MEL.get_material_instance_scalar_parameter_value(mi, "Size"), 3)
    if abs(got[n] - size) > 0.001: error("size", n, got[n], "wanted", size)
    if mesh.get_material(0) != mi or mi.get_base_material().get_name() != "M_WAR_LCT_Bird": error("material", n)
for k in ("Pigeons", "Swifts", "Gulls"):
    c = unreal.load_class(None, HOME + "/BP_WAR_LCT_Flock%s.BP_WAR_LCT_Flock%s_C" % (k, k))
    if c is None or not unreal.get_default_object(c).get_editor_property("bird_instances").get_editor_property("cast_shadow"): error("flock", k)
log("BIRDS OK" if not ERRORS else "BIRDS FAULT", got, ERRORS[:3])
base = open(ROOT + "Content" + HOME[5:] + "/BP_WAR_LCT_Base.uasset", "rb").read(); white = b"Effects/NS_DestructionSmoke\x00" in base; dusty = b"NS_DestructionSmoke_Dusty\x00" in base
bad = [a for a in ("SignBoot", "SignKey", "WashingLine", "ArmbandLine", "GrainHoist", "SoupKitchen", "StreetClock", "Scarecrow") if unreal.load_class(None, HOME + "/BP_WAR_LCT_%s.BP_WAR_LCT_%s_C" % (a, a)) is None]
named = unreal.AssetRegistryHelpers.get_asset_registry().get_dependencies(HOME + "/BP_WAR_LCT_Base", unreal.AssetRegistryDependencyOptions()); log("base uses", [str(n).split("/")[-1] for n in named or [] if "Destruction" in str(n)])
log("DUST OK" if dusty and not white and not bad else "DUST FAULT", "white", white, "dusty", dusty, "do not load", bad)
