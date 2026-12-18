"""Headless (infcamo live): merges the job's test DA entries into the live DA_VeterancyCamo.

Merge, never replace: an entry whose stock material is already live keeps its plain material and every mesh key it
had; the job only adds mesh keys (a key already mapped to a different camo is an error, nothing is saved). New stock
materials are appended. Checks afterwards that every old (stock material, plain, mesh -> camo) pair is still there and
that the file on disk was rewritten (a running game holds the DA open and the save then fails).

Args: --job=<json> (written by infcamo.py: "da" = the test DA to merge, "live_da", "report").
"""
import json
import os
import sys
import traceback

import unreal

ARGS = dict(a[2:].split("=", 1) for a in sys.argv[1:] if a.startswith("--") and "=" in a)
JOB = json.load(open(ARGS["job"]))
eal = unreal.EditorAssetLibrary
report = {}


def key(obj):
    return obj.get_path_name() if obj else None


def pairs(swaps):
    out = set()
    for s in swaps:
        camo = key(s.get_editor_property("camo_material"))
        out.add((camo, "plain", key(s.get_editor_property("plain_veterancy_material"))))
        for mesh, mat in s.get_editor_property("marked_material_per_mesh").items():
            out.add((camo, key(mesh), key(mat)))
    return out


try:
    live = unreal.load_asset(JOB["live_da"])
    test = unreal.load_asset(JOB["da"])
    old_swaps = list(live.get_editor_property("m_swaps"))
    before = pairs(old_swaps)
    level_before = live.get_editor_property("m_veterancy_level_index")
    by_camo = {key(s.get_editor_property("camo_material")): i for i, s in enumerate(old_swaps)}
    merged, added, extended, conflicts = list(old_swaps), 0, 0, []
    for s in test.get_editor_property("m_swaps"):
        camo = key(s.get_editor_property("camo_material"))
        if camo not in by_camo:
            merged.append(s)
            added += 1
            continue
        target = merged[by_camo[camo]]
        per_mesh = dict(target.get_editor_property("marked_material_per_mesh"))
        for mesh, mat in s.get_editor_property("marked_material_per_mesh").items():
            have = per_mesh.get(mesh)
            if have is not None and key(have) != key(mat):
                conflicts.append("%s: %s already -> %s" % (camo, key(mesh), key(have)))
            per_mesh[mesh] = mat
        target.set_editor_property("marked_material_per_mesh", per_mesh)
        merged[by_camo[camo]] = target
        extended += 1
    report.update(entries_before=len(old_swaps), added=added, extended=extended, conflicts=conflicts)
    if conflicts:
        raise RuntimeError("conflicts, nothing saved")
    live.set_editor_property("m_swaps", merged)
    disk = unreal.SystemLibrary.get_project_content_directory() + JOB["live_da"][len("/Game/"):] + ".uasset"
    mtime = os.path.getmtime(disk)
    report["saved"] = bool(eal.save_loaded_asset(live, only_if_is_dirty=False))
    report["file_rewritten"] = os.path.getmtime(disk) > mtime
    after_swaps = unreal.load_asset(JOB["live_da"]).get_editor_property("m_swaps")
    after = pairs(after_swaps)
    report.update(entries_after=len(after_swaps), others_unchanged=before <= after,
                  missing_pairs=sorted(map(str, before - after))[:20],
                  level_index=[level_before, live.get_editor_property("m_veterancy_level_index")])
except Exception:
    report["error"] = traceback.format_exc()
finally:
    json.dump(report, open(JOB["report"], "w"), indent=1)
    unreal.SystemLibrary.quit_editor()
