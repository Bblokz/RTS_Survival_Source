"""Points the Soviet base Blueprints at their band materials and opts them into team colour. Headless with the
DebugGame editor: -run=pythonscript "-script=<this> --manifest=<json> --report=<json> [--only=a,b]"
- mesh component slots and hole/rubble materials from the manifest; a slot that holds neither the expected original nor
  a band copy is left alone and reported.
- Children that keep their own look (the _Soviet walls and gates) must read exactly the same before and after.
- Class default bShowPlayerTeamColor on; the _Soviet walls have it already. Safe to re-run."""
import json, os, sys, traceback
import unreal
ARGS = dict(a[2:].split("=", 1) for a in sys.argv[1:] if a.startswith("--") and "=" in a)
EAL, BEL = unreal.EditorAssetLibrary, unreal.BlueprintEditorLibrary
R = {"log": [], "saved": {}, "errors": []}
P = lambda o: o.get_path_name() if o else None
SAME = lambda a, b: (a or "").split(".")[0] == b.split(".")[0]


def templates(bp):
    sds, lib, out = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem), unreal.SubobjectDataBlueprintFunctionLibrary, {}
    for h in sds.k2_gather_subobject_data_for_blueprint(bp):
        d = lib.get_data(h); o = lib.get_object_for_blueprint(d, bp)
        if o: out.setdefault(str(lib.get_variable_name(d)), o)
    return out


def damage(ts):
    for o in ts.values():
        if isinstance(o, unreal.WallHoleDamageComponent): return o, "damaged_materials"
        if isinstance(o, unreal.WallChunkDamageComponent): return o, "damaged_material_overrides"
    return None, None


def save(bp):
    path = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir() + bp.get_path_name().split(".")[0][6:] + ".uasset")
    before = os.stat(path).st_mtime_ns; ok = EAL.save_loaded_asset(bp, only_if_is_dirty=False); after = os.stat(path).st_mtime_ns
    R["saved"][bp.get_path_name().split(".")[0]] = bool(ok and after > before)
    if not ok or after <= before: R["errors"].append("not saved: " + path)


def update(e):
    name = e["path"].rsplit("/", 1)[1]; bp = unreal.load_asset(e["path"]); ts = templates(bp)
    for component, slot, source, band in e["slots"]:
        t = ts.get(component)
        if t is None: R["errors"].append("%s: no component %s" % (name, component)); continue
        now = P(t.get_material(slot))
        if now is None and isinstance(t, unreal.SkeletalMeshComponent):  # the crane: a template reports overrides only
            now = P(t.get_editor_property("skeletal_mesh_asset").get_editor_property("materials")[slot].get_editor_property("material_interface"))
        if SAME(now, band): continue
        if not SAME(now, source) and not (now or "").startswith(FOLDER): R["errors"].append("%s %s:%d holds %s, not %s: left alone" % (name, component, slot, now, source)); continue
        t.modify(); t.set_material(slot, unreal.load_asset(band))
        if not SAME(P(t.get_material(slot)), band): R["errors"].append("%s %s:%d did not take" % (name, component, slot))
    for slot, band in e.get("mesh_slots", []):  # the HQ: its mesh only arrives at run time, so nothing can be compared
        ts["BuildingMeshComp"].modify(); ts["BuildingMeshComp"].set_material(slot, unreal.load_asset(band))
    if e["damaged"]:
        o, prop = damage(ts); mats = list(o.get_editor_property(prop))
        for slot, band in e["damaged"].items():
            while len(mats) <= int(slot): mats.append(None)
            mats[int(slot)] = unreal.load_asset(band)
        o.set_editor_property(prop, mats)
    BEL.compile_blueprint(bp)
    if e.get("deploy"):  # the HQ's own copy of the Forge's deploy animation
        unreal.get_default_object(BEL.generated_class(bp)).set_editor_property("deploy_animation_data", unreal.load_asset(FOLDER + "/" + e["deploy"]["data"][1]))
    if e["flag"]: unreal.get_default_object(BEL.generated_class(bp)).set_editor_property("show_player_team_color", True)
    save(bp)
    if e.get("mesh_slots"): R["log"].append("HQ overrides: %s" % [P(m) for m in templates(bp)["BuildingMeshComp"].get_editor_property("override_materials")])


try:
    M = json.load(open(ARGS["manifest"])); FOLDER = M["folder"]; only = ARGS["only"].split(",") if ARGS.get("only") else None
    todo = [e for e in M["blueprints"] + [M["hq"]] if not only or e["path"].rsplit("/", 1)[1] in only]
    missing = [b for e in todo for b in [s[3] for s in e["slots"]] + list(e["damaged"].values()) + [m for _, m in e.get("mesh_slots", [])]
               if not EAL.does_asset_exist(b)]
    if missing: raise RuntimeError("missing materials %s" % sorted(set(missing)))
    for e in todo:
        try: update(e); R["log"].append(e["path"].rsplit("/", 1)[1])
        except Exception: R["errors"].append(e["path"] + "\n" + traceback.format_exc())
    for path, slot, source, band, bp in M["meshes"]:
        if only and bp not in only: continue
        mesh = unreal.load_asset(path); now = P(mesh.get_material(slot))
        if not SAME(now, source) and not SAME(now, band): R["errors"].append("%s holds %s, left alone" % (path, now)); continue
        mesh.set_material(slot, unreal.load_asset(band)); save(mesh)
except Exception: R["errors"].append(traceback.format_exc())
finally: json.dump(R, open(ARGS["report"], "w"), indent=1)
