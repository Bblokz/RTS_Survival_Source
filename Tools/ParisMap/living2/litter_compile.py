"""Forced compile of NS_PAR_LIV2_StreetLitter: compiles on load, then a temporary copy is compiled, saved (saving waits for the compile) and deleted.
    bash run_headless.sh <this file> litter_compile      then look for LogNiagara errors in the log"""
import unreal
A = "/Game/RTS_Survival/Blueprints/Environment/Paris/Living2/NS_PAR_LIV2_StreetLitter"; T = A.rsplit("/", 1)[0] + "/TMP_PAR_LIV2_LitterCompile"
E = unreal.EditorAssetLibrary; say = lambda *a: unreal.log("PARLIV2 " + " ".join(str(x) for x in a))
for c in ("fx.ForceCompileOnLoad 1", "log LogNiagara Verbose", "log LogNiagaraEditor Verbose"): unreal.SystemLibrary.execute_console_command(None, c)
if E.does_asset_exist(T): E.delete_asset(T)
say("load", unreal.load_asset(A).get_name()); t = E.duplicate_asset(A, T); say("copy", t.get_name(), "saved", E.save_asset(T, False)); say("deleted", E.delete_asset(T)); say("DONE")
