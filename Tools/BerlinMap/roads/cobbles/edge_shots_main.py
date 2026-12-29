"""Road edge blend tested inside Ger_Berlin with unsaved copies. Never saves anything."""
import json, math, os, sys, time, traceback
HERE = "D:/UE5Projects/RTS_Survival/Saved/CobbleDepth/"
sys.path.insert(0, HERE)
import unreal as ue
import edge_material, edge_meshes
from cobble_material import EDIT as E
OUT = HERE + "shots/" + os.environ["COBBLE_RUN_TAG"] + "/"; os.makedirs(OUT, exist_ok=True)
ROAD = edge_meshes.ROAD; TMP = "/Game/__CobbleTmp"
SUB = ue.get_editor_subsystem(ue.EditorActorSubsystem)
SPOTS = ["D_A_north_lane_011", "M_A_road_east_007", "S_A_flank_spur_001", "D_A_south_lane1_007", "D_A_flank_lane3_005"]
VIEWS = {"far": (42, 52), "near": (13, 45)}
VARIANTS = {"before": None, "thin": {"EdgeWidthM": 1.2, "EdgeDust": 0.2}, "wide": {"EdgeWidthM": 2.4, "EdgeDust": 0.4}, "full": {"EdgeWidthM": 2.4, "EdgeDust": 0.4}}
T0 = time.monotonic(); S = {"i": -1, "f": 0, "busy": False}
log = lambda m: ue.log_warning("RENDER " + str(m))

def setup():
    world = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
    tools = ue.AssetToolsHelpers.get_asset_tools()
    master = tools.duplicate_asset("M_EdgeTest", TMP, ue.load_asset(ROAD + "/M_BerlinRoadCobble"))
    edge_material.add_edge(master)
    rich = tools.duplicate_asset("M_EdgeTestFull", TMP, ue.load_asset(ROAD + "/M_BerlinRoadCobble"))
    edge_material.add_edge(rich, True)
    mis = {}
    for t in ("D_A", "M_A", "S_A"):
        live = ue.load_asset(f"{ROAD}/MI_BerlinRoad_{t}"); mis[t] = {"before": live}
        for v, vals in VARIANTS.items():
            if not vals: continue
            mi = tools.duplicate_asset(f"MI_{t}_{v}", TMP, live)
            E.set_material_instance_parent(mi, rich if v == 'full' else master)
            for k, x in vals.items():
                E.set_material_instance_scalar_parameter_value(mi, k, x * (0.6 if t == "S_A" and k == "EdgeWidthM" else 1))
            E.update_material_instance(mi); mis[t][v] = mi
        log(f"{t} instructions before {E.get_statistics(live).num_pixel_shader_instructions} "
            f"after {E.get_statistics(mis[t]['thin']).num_pixel_shader_instructions}")
    folder = HERE + "edges/Ger/fbx"
    names = {f[:-4] for f in os.listdir(folder)}
    new = edge_meshes.import_fbx(folder, TMP + "/Meshes", names)
    parts = []; bad = 0
    for a in SUB.get_all_level_actors():
        for c in a.get_components_by_class(ue.StaticMeshComponent):
            m = c.static_mesh
            if m and m.get_name() in new:
                n = new[m.get_name()]
                if edge_meshes.facts(m)[1:] != edge_meshes.facts(n)[1:]:  # triangles are the Nanite fallback, they vary
                    bad += 1; log(f"DIFFERENT {m.get_name()} {edge_meshes.facts(m)} {edge_meshes.facts(n)}")
                over = [x for x in c.get_editor_property("override_materials") if x]
                if over: log(f"OVERRIDE {m.get_name()} {over}")
                live_mats = [c.get_material(i) for i in range(c.get_num_materials())]
                parts.append((c, m, n, live_mats, [x.get_name()[-3:] if x and x.get_name()[-3:] in mis else None for x in live_mats]))
    log(f"pieces {len(parts)} of {len(new)}, different {bad}")
    if len(parts) < 80: raise RuntimeError("road pieces missing")
    spots = json.load(open(HERE + "edges/spots.json"))
    S["q"] = []
    for s in SPOTS:
        p = spots[s]
        for v in VIEWS:
            for k in VARIANTS: S["q"].append((s, v, k, ue.Vector(*map(float, p))))
    cam = SUB.spawn_actor_from_class(ue.SceneCapture2D, ue.Vector(0, 0, 0)); cap = cam.capture_component2d
    rt = ue.RenderingLibrary.create_render_target2d(world, 1600, 900, ue.TextureRenderTargetFormat.RTF_RGBA8)
    rt.set_editor_property("target_gamma", 2.2)
    for k, v in (("texture_target", rt), ("capture_source", ue.SceneCaptureSource.SCS_FINAL_COLOR_LDR), ("capture_every_frame", False),
                 ("capture_on_movement", False), ("always_persist_rendering_state", True), ("fov_angle", 60.0)):
        cap.set_editor_property(k, v)
    S.update(world=world, cam=cam, cap=cap, rt=rt, parts=parts, mis=mis)
    ue.SystemLibrary.execute_console_command(world, "r.TextureStreaming 0")
    ue.AutomationLibrary.finish_loading_before_screenshot()
    log(f"queued {len(S['q'])}")

def swap(k):
    for c, old, new, mats, tiers in S["parts"]:
        c.set_static_mesh(old if k == "before" else new)
        for i, (m, t) in enumerate(zip(mats, tiers)): c.set_material(i, S["mis"][t][k] if t else m)

def stop():
    ue.unregister_slate_post_tick_callback(S["h"]); ue.SystemLibrary.quit_editor()

def tick(_):
    if S["busy"]: return
    S["busy"] = True
    try:
        if time.monotonic() - T0 > 1200: raise TimeoutError("20 minutes")
        if S["i"] < 0:
            S["f"] += 1
            if S["f"] >= 60: setup(); S["i"] = 0; S["f"] = 0
            return
        if S["i"] >= len(S["q"]): log("MAP DONE"); stop(); return
        s, v, k, p = S["q"][S["i"]]
        if S["f"] == 0:
            swap(k); arm, pitch = VIEWS[v]; a = math.radians(pitch); az = math.radians(25)
            loc = p + ue.Vector(-math.cos(a) * math.cos(az), -math.cos(a) * math.sin(az), math.sin(a)) * (arm * 100)
            rot = ue.MathLibrary.find_look_at_rotation(loc, p)
            S["cam"].set_actor_location_and_rotation(loc, rot, False, True)
            ue.get_editor_subsystem(ue.UnrealEditorSubsystem).set_level_viewport_camera_info(loc, rot)
        S["cap"].capture_scene(); S["f"] += 1
        if S["f"] < (200 if S["i"] < 4 else 30): return
        ue.RenderingLibrary.export_render_target(S["world"], S["rt"], OUT, f"{s}_{v}_{k}.png")
        S["i"] += 1; S["f"] = 0
    except Exception:
        ue.log_error("RENDER FAILED\n" + traceback.format_exc()); stop()
    finally: S["busy"] = False
S["h"] = ue.register_slate_post_tick_callback(tick)
