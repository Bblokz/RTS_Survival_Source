"""Before/after of the live cobbles inside the real Berlin map. Never saves anything.
'before' = same instance with CobbleOn off, which is the old look."""
import math, os, time, traceback
import unreal as ue
HERE = "D:/UE5Projects/RTS_Survival/Saved/CobbleDepth/"
OUT = HERE + "shots/" + os.environ["COBBLE_RUN_TAG"] + "/"
os.makedirs(OUT, exist_ok=True)
ROAD = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Roads"
SUB = ue.get_editor_subsystem(ue.EditorActorSubsystem)
E = ue.MaterialEditingLibrary
VIEWS = {"max": (52, 52), "mid": (20, 50), "close": (8, 38)}
T0 = time.monotonic()
log = lambda m: ue.log_warning("RENDER " + str(m))
S = {"i": -1, "f": 0, "busy": False}

def setup():
    world = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
    log("map " + world.get_path_name())
    tools = ue.AssetToolsHelpers.get_asset_tools()
    S["mi"] = {}
    for t in ("D_A", "M_A", "S_A"):
        live = ue.load_asset(f"{ROAD}/MI_BerlinRoad_{t}")
        off = tools.duplicate_asset(f"MI_Off_{t}", "/Game/__CobbleTmp", live)
        E.set_material_instance_static_switch_parameter_value(off, "CobbleOn", False)
        E.update_material_instance(off)
        S["mi"][t] = {"before": off, "after": live}
        log(f"{t} parent {live.get_editor_property('parent').get_name()}")
    S["comps"] = {t: [] for t in S["mi"]}
    for a in SUB.get_all_level_actors():
        for c in a.get_components_by_class(ue.StaticMeshComponent):
            m = c.static_mesh
            if not m: continue
            for t in S["mi"]:
                if m.get_name().startswith("SM_BerlinRoad_" + t):
                    for i in range(c.get_num_materials()):
                        got = c.get_material(i)
                        if got and got.get_name() == "MI_BerlinRoad_" + t:
                            S["comps"][t].append((c, i))
    for t, l in S["comps"].items(): log(f"{t} pieces {len(l)}")
    cam = SUB.spawn_actor_from_class(ue.SceneCapture2D, ue.Vector(0, 0, 0))
    cap = cam.capture_component2d
    rt = ue.RenderingLibrary.create_render_target2d(world, 1600, 900, ue.TextureRenderTargetFormat.RTF_RGBA8)
    rt.set_editor_property("target_gamma", 2.2)
    for k, v in (("texture_target", rt), ("capture_source", ue.SceneCaptureSource.SCS_FINAL_COLOR_LDR),
                 ("capture_every_frame", False), ("capture_on_movement", False),
                 ("always_persist_rendering_state", True), ("fov_angle", 60.0)):
        cap.set_editor_property(k, v)
    S.update(world=world, cam=cam, cap=cap, rt=rt)
    # queue: middle pieces of each road type; all "before" and "after" of a view together
    S["q"] = []
    for t, l in [(k, x) for k, x in S["comps"].items() if k in os.environ.get("TIERS","D_A,M_A,S_A").split(",")]:
        for n, frac in enumerate((0.35, 0.7)):
            if not l: continue
            c = l[int(len(l) * frac)][0]
            origin, extent, _ = ue.SystemLibrary.get_component_bounds(c)
            for v in VIEWS:
                for w in ("before", "after"): S["q"].append((t, n, v, w, origin, ))
    ue.SystemLibrary.execute_console_command(world, "r.TextureStreaming 0")
    ue.AutomationLibrary.finish_loading_before_screenshot()
    log(f"queued {len(S['q'])}")
    if len(S["q"]) != 12 * len(os.environ.get("TIERS","D_A,M_A,S_A").split(",")): raise RuntimeError("wrong picture count")

def tick(_):
    if S["busy"]: return
    S["busy"] = True
    try:
        if time.monotonic() - T0 > 900: raise TimeoutError("15 minutes")
        if S["i"] < 0:
            S["f"] += 1
            if S["f"] < 90: return
            setup(); S["i"] = 0; S["f"] = 0; return
        if S["i"] >= len(S["q"]):
            log("MAP DONE"); ue.unregister_slate_post_tick_callback(S["h"]); ue.SystemLibrary.quit_editor(); return
        t, n, v, w, o = S["q"][S["i"]]
        if S["f"] == 0:
            for c, i in S["comps"][t]: c.set_material(i, S["mi"][t][w])
            arm, pitch = VIEWS[v]; p = math.radians(pitch); az = math.radians(25)
            loc = o + ue.Vector(-math.cos(p) * math.cos(az), -math.cos(p) * math.sin(az), math.sin(p)) * (arm * 100)
            S["cam"].set_actor_location_and_rotation(loc, ue.MathLibrary.find_look_at_rotation(loc, o), False, True)
        S["cap"].capture_scene(); S["f"] += 1
        if S["f"] < (240 if S["i"] < 2 else 24): return
        ue.RenderingLibrary.export_render_target(S["world"], S["rt"], OUT, f"{t}{n}_{v}_{w}.png")
        S["i"] += 1; S["f"] = 0
    except Exception:
        ue.log_error("RENDER FAILED\n" + traceback.format_exc())
        ue.unregister_slate_post_tick_callback(S["h"]); ue.SystemLibrary.quit_editor()
    finally:
        S["busy"] = False
S["h"] = ue.register_slate_post_tick_callback(tick)
