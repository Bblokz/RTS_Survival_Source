"""The two edits of the Poles in shared assets. Run by after_restart.sh, never by hand.
POLES_DO=apply   adds what is missing, saves only an asset that changed       POLES_DO=verify   reads both from disk in a new process
POLES_UNTIL=<epoch seconds>   apply stays loaded until then and saves each file in the first moment in which no other program holds it
POLES_COPY=1     works on copies in Squads/Pol/Test instead; POLES_DO=clean removes them"""
import json
import os
import re
import subprocess
import sys
import time

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from patient_save import disk, others  # noqa: E402

DO, COPY = os.environ.get("POLES_DO", "verify"), os.environ.get("POLES_COPY") == "1"
BP = "/Game/RTS_Survival/Blueprints/"
SPAWNER, WIDGET = BP + "Player/RTS_BP_RTSAsyncSpawner", BP + "GameUI/Announcer/W_BP_Portrait"
TEST = BP + "Squads/Pol/Test"
FACES = "/Game/RTS_Survival/Textures/GameUI/WarsawPortraits/SB_Portrait_Pole"
EAL = unreal.EditorAssetLibrary
BAD = []
LISTS = ["SetupLightRusVehicles", "SetupLightGerVehicles", "SetupMediumRusVehicles", "SetupMediumGerVehicles", "SetupHeavyRusVehicles", "SetupHeavyGerVehicles",
         "SetupRusSquads", "SetupGerSquads", "SetupRusNomadics", "SetupGerNomadics", "SetupRusAircraft", "SetupGerAircraft"]
KEPT = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/poles/after_restart_before_%s.json"          # every entry before the change; verify compares with it


def log(*a):
    unreal.log("POLES " + " ".join(str(x) for x in a))


def bad(*a):
    BAD.append(a); log("FAILED", *a)


def where(path):
    return TEST + "/" + path.rsplit("/", 1)[1] if COPY else path


def cdo_of(path):
    bp = unreal.load_asset(path)
    return bp, unreal.get_default_object(bp.generated_class())


def squads():
    return {unreal.SquadSubtype.SQUAD_POL_RIFLES: "Squad_Pol_Rifles", unreal.SquadSubtype.SQUAD_POL_SUPPORT: "Squad_Pol_Support"}


def faces():
    return {unreal.RTSPortraitTypes.POLISH_LEADER: "Zawada", unreal.RTSPortraitTypes.POLISH_FIGHTER: "Fighter"}


def rows_missing(cdo):
    have = {}
    for r in cdo.get_editor_property("SetupGerSquads"):
        have.setdefault(r.get_editor_property("squad_subtype"), []).append(r.get_editor_property("unit_class"))
    for k in squads():
        if len(have.get(k, [])) > 1:
            bad("two rows for", k)
    return [k for k, n in squads().items() if not have.get(k) or have[k][0] is None or have[k][0].get_name() != n + "_C"], sum(len(v) for v in have.values())


def faces_missing(cdo):
    pics, names = cdo.get_editor_property("PortraitBrushes"), cdo.get_editor_property("SpeakerNames")
    for k in faces():
        if k not in names:
            bad("no speaker name for", k)                  # comes from W_Portrait.cpp
    return [k for k, n in faces().items() if k not in pics or pics[k] is None or pics[k].get_name() != "SB_Portrait_Pole" + n], len(pics)


def add_rows(cdo, missing):
    rows = [r for r in cdo.get_editor_property("SetupGerSquads") if r.get_editor_property("squad_subtype") not in missing]
    for k in missing:
        n, r = squads()[k], unreal.SquadTrainingOptionSetup()
        r.set_editor_property("squad_subtype", k)
        r.set_editor_property("unit_class", unreal.load_asset(BP + "Squads/Pol/" + n).generated_class())
        rows.append(r)
    cdo.set_editor_property("SetupGerSquads", rows)


def add_faces(cdo, missing):
    pics = cdo.get_editor_property("PortraitBrushes")
    for k in missing:
        pics[k] = unreal.load_asset(FACES + faces()[k])
    cdo.set_editor_property("PortraitBrushes", pics)


def content(path, cdo):
    """Every entry of the asset as text, so that nothing of another team can get lost unseen."""
    if path == WIDGET:
        return {"PortraitBrushes": sorted("%s = %s" % (k, v.get_path_name() if v else None) for k, v in cdo.get_editor_property("PortraitBrushes").items())}
    return {n: [r.export_text() for r in cdo.get_editor_property(n)] for n in LISTS}


def compare(name, before, now, mine):
    gone = [x for n in before for x in before[n] if x not in now[n]]
    new = [x for n in now for x in now[n] if x not in before[n]]
    was, are = sum(len(v) for v in before.values()), sum(len(v) for v in now.values())
    log(name, "all entries", was, "->", are, {n: "%d -> %d" % (len(before[n]), len(now[n])) for n in now}, "lost", gone, "new", new)
    if gone or are != was + mine or len(new) != mine:
        bad(name, "is not the old content plus", mine)
        return False
    return True


def unknown_types(path, cdo):
    """Unit types that stand in the file but in no loaded row: this build is older than the file and would lose them when it saves."""
    if path != SPAWNER:
        return []
    names = set(re.findall(rb"E[A-Za-z]*Subtype::([A-Za-z0-9_]+)", open(disk(where(path)), "rb").read())) if os.path.exists(disk(where(path))) else set()
    text = " ".join(x for rows in content(path, cdo).values() for x in rows)
    return sorted(n.decode() for n in names if n.decode() not in text)


def owner_plays():
    said = subprocess.run(["powershell", "-NoProfile", "-File", "D:/UE5Projects/RTS_Survival/Source/Tools/AgentEditor/status.ps1"], capture_output=True, text=True,
                          creationflags=0x08000000).stdout.split()
    return not said or said[0] not in ("AWAY", "WORKING")


def stamp(path):
    if COPY and not os.path.exists(disk(path)):
        return 0, 0                                           # a new copy, only in memory so far
    st = os.stat(disk(path))
    return st.st_mtime_ns, st.st_size


def save_when_free(ready):
    """ready: (path, stamp from before loading, text). A file that somebody changed since then is never saved over."""
    until, asked, told, stop = float(os.environ.get("POLES_UNTIL", "0")), 0.0, 0.0, False
    log("changed in memory and checked, now waiting for a free moment:", [p.rsplit("/", 1)[1] for p, _, _ in ready])
    while ready:
        if not COPY and time.time() - asked > 60:
            asked, stop = time.time(), owner_plays()
        for one in list(ready):
            path, was, text = one; name = path.rsplit("/", 1)[1]
            if stamp(path) != was:
                ready.remove(one); bad("CHANGED ON DISK", name, "since it was loaded; not saved, start again"); continue
            if stop or others(path) or stamp(path) != was:
                continue
            if EAL.save_asset(path, only_if_is_dirty=False) and stamp(path) != was:
                ready.remove(one); log("saved", time.strftime("%H:%M:%S"), name, text, "bytes", was[1], "->", stamp(path)[1])
        if not ready or time.time() > until:
            break
        if time.time() - told > 120:
            told = time.time(); log("wait", time.strftime("%H:%M:%S"), "owner plays" if stop else "", {p.rsplit("/", 1)[1]: others(p) for p, _, _ in ready})
        time.sleep(1.0)
    for path, _, _ in ready:
        bad("STILL HELD", path.rsplit("/", 1)[1], "by", others(path), "- not saved, unchanged")


def main():
    ready = []
    if DO == "clean":
        return log("test folder removed", EAL.delete_directory(TEST) if EAL.does_directory_exist(TEST) else "was not there")
    for path, look, add in ((SPAWNER, rows_missing, add_rows), (WIDGET, faces_missing, add_faces)):
        at = where(path); name = at.rsplit("/", 1)[1]
        if COPY and DO == "apply" and not EAL.does_asset_exist(at):
            EAL.duplicate_asset(path, at)
        was = stamp(at); bp, cdo = cdo_of(at); missing, count = look(cdo)
        kept = KEPT % (name + ("_copy" if COPY else "")); now = content(path, cdo)
        if DO == "verify" and not missing and os.path.exists(kept):
            old = json.load(open(kept, encoding="utf8")); compare(name, old["content"], now, old["mine"])
        lost = unknown_types(path, cdo)
        if lost:
            bad("BUILD TOO OLD", name, "this editor does not know", lost, "- nothing changed"); continue
        if not missing:
            log("OK", name, "has both entries already, entries in all:", count); continue
        if DO != "apply":
            bad(name, "lacks", missing); continue
        json.dump({"content": now, "mine": len(missing)}, open(kept, "w", encoding="utf8"), indent=1)
        bp.modify(); add(cdo, missing)
        if path == WIDGET:
            unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        still, after = look(unreal.get_default_object(bp.generated_class()))
        if still or after != count + len([m for m in missing]):
            bad(name, "not saved: entries", count, "->", after, "still missing", still); continue
        if not compare(name, now, content(path, unreal.get_default_object(bp.generated_class())), len(missing)):
            continue                                      # not saved
        ready.append((at, was, "entries %d -> %d" % (count, after)))
    if ready:
        save_when_free(ready)


try:
    main()
except Exception as e:                                     # noqa: BLE001
    import traceback
    bad(repr(e), traceback.format_exc()[-700:].replace("\n", " | "))
log("DONE OK" if not BAD else "DONE WITH %d FAILURES" % len(BAD))
