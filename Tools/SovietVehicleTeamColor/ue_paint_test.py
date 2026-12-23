"""Paint of every vehicle mesh in an empty scene, base colour only (no light, no enemies), as PNG files.
  --out=<folder>   --only=<regex on the mesh name>
  --cases=a,b      old    the original materials without the chevron, loaded as copies from Saved/ChevronOld (= /Temp/ChevronOld)
                   old2   "old" again, drawn last: the noise of the drawing itself
                   oldholes  the original materials with the "holes" numbers (float 8 hides add-on armour panels in both)
                   none   no custom data at all: must equal "old"
                   color  a team colour but no place (vehicle parts on buildings): must equal it too
                   holes  a team colour and shell-hole numbers in floats 8-34: must equal "oldholes"
                   blue   a team colour and the place from placements.json: shows the chevron
Compare with compare_paint.py. Needs the graphics card: python run_ue.py ue_paint_test.py <tag> --gpu --out=... [--cases=...]"""
import json, os, re, sys, unreal
A = dict(a[2:].split("=", 1) for a in sys.argv[1:] if a.startswith("--") and "=" in a)
W = "D:/UE5Projects/RTS_Survival/Saved/SovietVehicleTeamColor/"; R = {"log": [], "errors": [], "saved": {}}
P = json.load(open(W + "placements.json")); SIZE = 512; PARENTS = set(json.load(open(W + "parents58.json")))
K = ["HullFrontTipX", "HullRearTipX", "CentreY", "HullArm", "HullMinZ", "TurretTipX", "TurretArm", "TurretTopZ", "BoxMinX", "BoxMaxX", "BoxMinZ", "BoxHalfWidth"]
BLUE = [0.02, 0.1, 0.85, 1.0]
def sets():
    seen = {}
    for l in open(W + "inventory.tsv"):
        r = l.rstrip("\n").split("\t")
        if len(r) >= 7 and r[3].startswith("/Game") and "HQ_Truck" not in r[0]: seen.setdefault((r[0], r[1], r[2], r[3]), {})[int(r[4])] = r[5]
    return sorted({(k[3], tuple(sorted(v.items()))) for k, v in seen.items()})
MEL, EAL, OLD = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary, {}
def original(m):
    """The same look on the original parent material: a copy of the instance chain, in memory only."""
    p = m.get_path_name()
    if p not in OLD:
        if isinstance(m, unreal.MaterialInstanceConstant):
            up = m.get_editor_property("parent"); o = original(up)
            if o == up: OLD[p] = m
            else:
                c = EAL.duplicate_asset(p.split(".")[0], "/Game/__ChevronOld/I%d_%s" % (len(OLD), m.get_name())); MEL.set_material_instance_parent(c, o); MEL.update_material_instance(c); OLD[p] = c
        elif p in PARENTS:
            c = unreal.load_asset("/Temp/ChevronOld/%s.%s" % (m.get_name(), m.get_name())); assert c and c != m, "original of " + p
            assert "TC_ChevronHull" not in [str(n) for n in MEL.get_vector_parameter_names(c)], "copy already has the chevron: " + p; OLD[p] = c
        else: OLD[p] = m
    return OLD[p]
def floats(case, mesh):
    v = [0.0] * 36
    if case not in ("none", "old", "old2"): v[4:8] = BLUE
    if case in ("holes", "oldholes"): v[8:35] = [40.0 + 7 * i for i in range(27)]
    if case == "blue" and mesh in P:
        p = [float(P[mesh].get(k, 0)) for k in K]; p[11] = p[11] if p[11] > 0 else 1.0; v[24:36] = p
    return v
def main():
    out = A["out"].rstrip("/") + "/"; os.makedirs(out, exist_ok=True); cases = A.get("cases", "old,none,color,holes,oldholes,blue,old2").split(",")
    L = unreal.EditorLevelLibrary; V = unreal.Vector; RL = unreal.RenderingLibrary
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).new_level("/Temp/PaintTest")
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    for c in ("r.TextureStreaming 0", "r.Nanite 0", "r.VSync 0", "r.ForceLOD 0"): unreal.SystemLibrary.execute_console_command(world, c)
    rt = RL.create_render_target2d(world, SIZE, SIZE, unreal.TextureRenderTargetFormat.RTF_RGBA8)
    cam = L.spawn_actor_from_class(unreal.SceneCapture2D, V(0, 0, 0)); cc = cam.capture_component2d
    for k, v in dict(texture_target=rt, capture_source=unreal.SceneCaptureSource.SCS_BASE_COLOR, capture_every_frame=False, capture_on_movement=False,
                     projection_type=unreal.CameraProjectionMode.ORTHOGRAPHIC, primitive_render_mode=unreal.SceneCapturePrimitiveRenderMode.PRM_USE_SHOW_ONLY_LIST).items(): cc.set_editor_property(k, v)
    todo = [t for t in sets() if re.search(A.get("only", "."), t[0].split(".")[-1])]; R["log"].append("%d looks, cases %s" % (len(todo), cases)); index = {}; skipped = 0
    for i, (mesh, mats) in enumerate(todo):
        m = unreal.load_asset(mesh)
        if not m: R["errors"].append("no mesh " + mesh); continue
        skeletal = isinstance(m, unreal.SkeletalMesh)
        a = L.spawn_actor_from_class(unreal.SkeletalMeshActor if skeletal else unreal.StaticMeshActor, V(0, 0, 0))
        c = a.skeletal_mesh_component if skeletal else a.static_mesh_component
        (c.set_skinned_asset_and_update if skeletal else c.set_static_mesh)(m)
        new = [(s, x) for s, x in ((s, unreal.load_asset(p)) for s, p in mats) if x]; touched = any(original(x) != x for s, x in new)
        if not touched: skipped += 1; L.destroy_actor(a); continue   # guns, tracks, crew: none of its materials was changed
        o, e = a.get_actor_bounds(False); r = max(e.x, e.y, e.z, 20.0)
        rot = unreal.Rotator(roll=0, pitch=-50, yaw=205); cam.set_actor_rotation(rot, False)   # from the front right, high
        f = unreal.MathLibrary.get_forward_vector(rot); cam.set_actor_location(o - f * (r * 4 + 200), False, False)
        cc.set_editor_property("ortho_width", 3.0 * r); cc.clear_show_only_components(); cc.show_only_actor_components(a)
        name = "%03d_%s" % (i, re.sub(r"\W", "_", mesh.split(".")[-1])); index[name] = [mesh, mats, touched]
        for case in cases:
            for s, x in new: c.set_material(s, original(x) if case.startswith("old") else x)
            for n, v in enumerate(floats(case, mesh)): c.set_custom_primitive_data_float(n, v)
            unreal.AutomationLibrary.finish_loading_before_screenshot()
            cc.capture_scene(); cc.capture_scene()
            RL.export_render_target(world, rt, out, "%s.%s.png" % (name, case))
        L.destroy_actor(a)
        if i % 60 == 59: unreal.SystemLibrary.collect_garbage()
    json.dump(index, open(out + "index.json", "w")); R["log"].append("%d looks drawn, %d skipped (no changed material)" % (len(index), skipped))
try: main()
except Exception as e:
    import traceback; R["errors"].append(traceback.format_exc())
json.dump(R, open(A["report"], "w"))
