"""Runs place.py on this package's private copy of Ger_Warschau (made by dry_run.sh) and saves the copy only. Twice: the second run must remove what the first one made."""
import collections, json, os, sys, time, traceback, zlib
HERE = "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/"
sys.path[:0] = [HERE + "livingcity", HERE + "terrain"]
import unreal
COPY = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/LivingCity/TMP_WarsawCity"
SAVED = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/livingcity/"
if os.path.exists(SAVED + "READY.txt") and not os.environ.get("WAR_LCT_TRY"): os.remove(SAVED + "READY.txt")      # a run that breaks off leaves no old promise
def log(*a): unreal.log_warning("WARLCT " + " ".join(str(x) for x in a))
try:
    unreal.EditorLoadingAndSavingUtils.load_map(COPY); world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world(); assert world.get_path_name().startswith(COPY), world.get_path_name()
    import warsaw_common as pc
    pc.load_layout(); actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    log("map", world.get_path_name(), "actors", len(actors), dict(collections.Counter("_".join(a.get_actor_label().split("_")[:2]) for a in actors).most_common(40)))
    if "others" in sys.argv:                                  # a map that has no houses yet: let the other packages place first
        import warsaw_placement_import as imp
        pc.require_map = lambda *a, **k: None
        for name in sorted(n for n in imp.packages() if n not in imp.LATE and imp.delivered(n)):
            try: log("other package", name, imp.run(name))
            except Exception: log("other package failed", name, traceback.format_exc()[-600:])      # noqa: BLE001
    import place
    results = []
    for turn in (1, 2): t = time.time(); text = place.run(world); results.append(json.load(open(SAVED + "placed.json"))); log("RUN", turn, text, "%.0f s" % (time.time() - t))
    a, b = results; no_cause = [o["label"] for o in b["actors"] if o["bp"].startswith("ATM:Smoulder") and not o.get("cause")]; count = len(b["actors"])
    [log("CELLAR", c) for c in b["cellars"]]; log("FINGERPRINT", zlib.crc32(json.dumps([(o["label"], o["at"], o["yaw"]) for o in b["actors"]]).encode())); log("CAUSES", b["causes"], "IN VIEW", b["smoke_in_view_percent"]); saved = unreal.EditorLoadingAndSavingUtils.save_map(world, COPY); log("SAVED", saved)
    houses = place.read_city(unreal, unreal.get_editor_subsystem(unreal.EditorActorSubsystem), pc.ground_z); points = [(x, y) for x in range(-34000, 34001, 1700) for y in range(-38000, 38001, 1900)]      # what the plan is made from: compare two starts of the editor when the fingerprints differ
    json.dump(dict(parts=[(p["owner"], p["mesh"], [[round(v, 1) for v in row] for row in p["m"]]) for p in houses[0].parts], houses=[(h["label"], h["at"], h["yaw"], h["height"]) for h in houses[1]], heaps=[(h["label"], h["at"], h["yaw"], h["height"]) for h in houses[2]], tops=houses[3], ground=[(x, y, round(pc.ground_z(x, y), 1)) for x, y in points], actors=b["actors"]), open(SAVED + "inputs_%s.json" % time.strftime("%H%M"), "w"))
    faults = [k for k, bad in dict(two_runs_differ=a["actors"] != b["actors"], left_behind=b["removed"] != count, in_a_house=b["in_a_house"], problems=b["problems"], no_cause=no_cause, narrow=[c for c in b["cellars"] if any(w["free_cm"] < min(1000, w["free_without_cm"]) for w in c["ways"])], not_saved=not saved, few_views=min(b["smoke_in_view_percent"].values()) < 70).items() if bad]
    # the switch: the same places without a search; then once more with one house gone. Only in memory, the copy is saved already
    import shutil; shutil.copyfile(SAVED + "placed.json", SAVED + "frozen_test.json"); same = lambda rows: [(o["label"], o["at"]) for o in rows]      # noqa: E731
    log("RUN frozen", place.run(world, frozen=True, last=SAVED + "frozen_test.json")); again = json.load(open(SAVED + "placed.json"))
    if same(again["actors"]) != same(b["actors"]) or again["frozen"]: faults.append("frozen run differs")
    label = next(k for k in sorted(b["hosts"]) if "Fire" not in b["hosts"][k][0] and "TEN_House" in k); sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem); sub.destroy_actor(next(a for a in sub.get_all_level_actors() if a.get_actor_label() == label))
    log("RUN frozen without", label, place.run(world, frozen=True, last=SAVED + "frozen_test.json")); less = json.load(open(SAVED + "placed.json"))
    if not less["frozen"] or len(less["actors"]) >= count: faults.append("a house is gone and its smoke stays")
    json.dump(b, open(SAVED + "placed.json", "w"), indent=1); os.remove(SAVED + "frozen_test.json")
    if faults: log("NOT READY", faults, no_cause)
    else: open(SAVED + "READY.txt", "w").write("%s, %d actors (%d smoke and fire systems), dry run passed on Ger_Warschau.umap saved %s\n" % (time.strftime("%Y-%m-%d %H:%M"), count, b["systems"], sys.argv[-1])); log("READY")
except Exception: log("ERROR", traceback.format_exc())      # noqa: BLE001
log("DONE")
