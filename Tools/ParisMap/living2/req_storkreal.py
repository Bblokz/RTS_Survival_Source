"""Puts the own stork into the REAL stork flock Blueprint (approved 25 Dec on condition that the game pictures are good). Saves this one file and nothing else; no map is open.
Start: LIV2_NAME=storkreal LIV2_MAP=/Engine/Maps/Templates/Template_Default bash session.sh ue 900 req_storkreal.py. Waits LIV2_BIRDWAIT minutes when the file is held."""
import os, shutil, subprocess, sys, time
_R = "D:/UE5Projects/RTS_Survival/"; os.environ["LIV2_IMPORT"] = "1"
for _p in (_R + "Source/Tools/ParisMap/living", _R + "Source/Tools/ParisMap/living2"):
    if _p not in sys.path: sys.path.insert(0, _p)
import living2_build as V
V.FLOCKS = {"Stork": ("Paris", V.STORK[1], None)}      # only this one
_file = lambda path: path.replace("/Game/", _R + "Content/") + ".uasset"
_paths = {k: V.HOME + "/BP_PAR_LIV2_Flock" + k for k in V.FLOCKS}
for _k, _v in V.FLOCKS.items(): assert os.path.exists(_file(V.MATERIALS + "/" + _v[1])), _v[1]
def _busy():
    """Orchestrator, 25 Dec 18:03: only this counts: can the three files be replaced now, and is no Shipping build running. Asked before anything of ours is loaded, or this editor would hold the files itself."""
    try:
        if "shield-rails-ship" in open(_R + "Saved/Paris/locks/build.owner").read(): return "Shipping build"
    except OSError: pass
    for p in _paths.values():
        try: open(_file(p), "r+b").close()
        except OSError:
            who = subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", _R + "Source/Tools/ParisMap/living2/who_holds.ps1", _file(p)], capture_output=True, text=True).stdout
            return "file held: " + who[:400].replace("\n", " ")
    owner = subprocess.run(["powershell", "-NoProfile", "-File", _R + "Source/Tools/AgentEditor/status.ps1"], capture_output=True, text=True).stdout.split()
    return "" if owner and owner[0] == "AWAY" else "owner status " + str(owner[:1])
def _save():
    keep = _R + "Saved/Paris/living2/before_stork/"; os.makedirs(keep, exist_ok=True)
    for k, p in _paths.items():      # the full name: "Flight" alone is also in FlightSettings, and so no old file was kept on 25 Dec
        if not V.on_disk(p, V.FLOCKS[k][1]): shutil.copy2(_file(p), keep)
    print("old file kept:", os.listdir(keep)); assert os.listdir(keep), "no copy of the old file"
    print("free, saving now", time.strftime("%H:%M:%S"))
    for k, p in _paths.items(): unreal.get_default_object(V.generated(p)).set_editor_property("BirdMesh", unreal.load_asset(V.MESHES + "/" + V.STORK[0])); V.dress(p, V.FLOCKS[k][1], None); print(k, "in the saved file:", V.on_disk(p, V.FLOCKS[k][1]), os.path.getsize(_file(p)), "bytes")
    print("BIRDS: ERRORS" if V.B.REPORT["errors"] else "SAVED the stork Blueprint", V.B.REPORT["errors"])
_w8 = {"until": time.time() + 60.0 * float(os.environ.get("LIV2_BIRDWAIT", "12")), "next": 0.0, "why": ""}
def _birds():
    """Waits in the editor, so that a busy moment does not cost another turn in the queue. Never fails the session: the caller reads the words SAVED or NOT SAVED."""
    if all(V.on_disk(p, V.FLOCKS[k][1]) for k, p in _paths.items()): print("SAVED the stork Blueprint already"); return True
    if time.time() < _w8["next"]: return False
    w = _busy(); _w8["next"] = time.time() + 15.0
    if w and w != _w8["why"]: print(time.strftime("%H:%M:%S"), "waiting:", w[:420]); _w8["why"] = w
    if not w: _save(); return True
    if time.time() > _w8["until"]: print("STOP: busy, stork NOT SAVED:", w[:420]); return True
    return False
_defer = _birds
