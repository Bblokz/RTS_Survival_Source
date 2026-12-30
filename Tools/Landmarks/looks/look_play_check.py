"""Live roads: with PLAY=1 first in Play mode from the player camera (texture streaming on, as in the game), then sharp editor pictures. Never saves."""
import json, math, os, time, traceback
from pathlib import Path
import unreal as ue
import gpu_timing
from cobble_material import EDIT as E, ROAD_DIR
HERE = Path("D:/UE5Projects/RTS_Survival/Saved/CobbleDepth"); TAG = os.environ["COBBLE_RUN_TAG"]
OUT = str(HERE / "shots" / TAG) + "/"; os.makedirs(OUT, exist_ok=True)
SUB = ue.get_editor_subsystem(ue.EditorActorSubsystem)
VIEWS = {"far": (125, 48), "near": (70, 35)}
KEYS = {"SM_BF_FlakTower_Damaged": "flak_damaged", "SM_BF_FlakTower_LightDamage": "flak_light", "SM_BrandenburgGate_Ruin": "gate", "SM_BLV_VictoryColumn": "column", "SM_Berlin_BreweryHall": "hall", "SM_Berlin_BreweryVaults": "vaults"}
TEX = {"flak_damaged": "FlakTowerDamaged", "flak_light": "FlakTowerLight", "gate": "BrandenburgGate", "column": "VictoryColumn", "hall": "BreweryHall", "vaults": "BreweryVaults", "reichstag": "Reichstag"}
T0 = time.monotonic(); S = {"i": -1, "f": 0, "busy": False, "bench": None}
log = lambda m: ue.log_warning("RENDER " + str(m))
def setup():
    world = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world(); log("map " + world.get_name())
    box = {}
    for act in SUB.get_all_level_actors():
        for k in act.get_components_by_class(ue.StaticMeshComponent):
            m = k.static_mesh
            if not m: continue
            n = m.get_name(); key = KEYS.get(n) or ("reichstag" if n.startswith("SM_RT_") and "Reichstag" in act.get_name() else None)
            if not key: continue
            o, e, _ = ue.SystemLibrary.get_component_bounds(k); r = box.setdefault(key, [1e9, 1e9, 1e9, -1e9, -1e9, -1e9, set()])
            for i, (p, q) in enumerate(((o.x, e.x), (o.y, e.y), (o.z, e.z))): r[i] = min(r[i], p - q); r[i + 3] = max(r[i + 3], p + q)
            r[6].add(n + ":" + ",".join(x.get_name() for x in k.get_materials() if x))
    for k, r in box.items(): log(f"{k} {[round(x) for x in r[:6]]} {len(r[6])} pieces, not new look: {[x for x in r[6] if 'MI_LL_' not in x]}")
    S["q"] = [(k, v, ue.Vector((r[0] + r[3]) / 2, (r[1] + r[4]) / 2, r[2] + (r[5] - r[2]) * .4)) for k, r in box.items() for v in VIEWS]
    if {"flak_damaged", "reichstag"} - set(box): raise RuntimeError("landmark missing: " + str(list(box)))
    cam = SUB.spawn_actor_from_class(ue.SceneCapture2D, ue.Vector(0, 0, 0)); cap = cam.capture_component2d
    rt = ue.RenderingLibrary.create_render_target2d(world, 1600, 900, ue.TextureRenderTargetFormat.RTF_RGBA8)
    rt.set_editor_property("target_gamma", 2.2)
    for k, v in (("texture_target", rt), ("capture_source", ue.SceneCaptureSource.SCS_FINAL_COLOR_LDR), ("capture_every_frame", False),
                 ("capture_on_movement", False), ("always_persist_rendering_state", True), ("fov_angle", 60.0)):
        cap.set_editor_property(k, v)
    off = []
    for f in ("PostProcessMaterial",):        # the fog of war is a post process material
        q = ue.EngineShowFlagsSetting(); q.set_editor_property("show_flag_name", f); q.set_editor_property("enabled", False); off.append(q)
    cap.set_editor_property("show_flag_settings", off)
    S.update(world=world, cam=cam, cap=cap, rt=rt); ue.AutomationLibrary.finish_loading_before_screenshot()
LES = ue.get_editor_subsystem(ue.LevelEditorSubsystem); UES = ue.get_editor_subsystem(ue.UnrealEditorSubsystem)
def place(p, v):
    arm, pitch = VIEWS[v]; a = math.radians(pitch); az = math.radians(25)
    loc = p + ue.Vector(-math.cos(a) * math.cos(az), -math.cos(a) * math.sin(az), math.sin(a)) * (arm * 100)
    return loc, ue.MathLibrary.find_look_at_rotation(loc, p)
def sharp():
    ue.SystemLibrary.execute_console_command(S["world"], "r.TextureStreaming 0"); ue.AutomationLibrary.finish_loading_before_screenshot(); S["play"] = None; S["i"] = len(S["q"])
def play_begin():
    S["cam"].tags = ["EdgeCam"]; loc, _ = place(S["q"][0][2], "far")
    e = SUB.spawn_actor_from_class(ue.CameraActor, loc); e.tags = ["EdgeEye"]; e.camera_component.set_field_of_view(60)
    e.root_component.set_mobility(ue.ComponentMobility.MOVABLE)
    S["play"] = {"i": 0, "t": None, "t0": time.monotonic()}; LES.editor_request_begin_play(); log("PLAY requested")
def play_tick():
    P = S["play"]; w = UES.get_game_world(); now = time.monotonic()
    if P.get("end"):
        if not LES.is_in_play_in_editor(): sharp()
        return
    if not w:
        if now - P["t0"] > 300: raise TimeoutError("no play world")
        return
    if P["t"] is None:
        P["t"] = now + 40; P["fresh"] = True; log("PLAY world " + w.get_name())      # let the mission start settle
    G = ue.GameplayStatics; eye = G.get_all_actors_with_tag(w, "EdgeEye")[0]; cam = G.get_all_actors_with_tag(w, "EdgeCam")[0]
    pc = G.get_player_controller(w, 0); s, v, p = S["q"][P["i"]]; loc, rot = place(p, v)
    eye.set_actor_location_and_rotation(loc, rot, False, True); cam.set_actor_location_and_rotation(loc, rot, False, True)
    if pc.get_view_target() != eye: pc.set_view_target_with_blend(eye, 0)
    if now < P["t"]: return
    if P["fresh"]: P["fresh"] = False; P["t"] = now + 7; return     # 7 s at every spot for streaming
    if P.get("shot", 0) < 8: cam.capture_component2d.capture_scene(); P["shot"] = P.get("shot", 0) + 1; return
    at = G.get_player_camera_manager(w, 0).get_camera_location()
    log(f"PLAY {s} {v} player camera off by {at.distance(loc):.0f} cm")
    ue.RenderingLibrary.export_render_target(w, cam.capture_component2d.texture_target, OUT, f"{s}_{v}_play.png")
    ue.SystemLibrary.execute_console_command(w, f"InvestigateTexture T_LL_{TEX[s]}_BC"); log("LIST END")
    P["i"] += 1; P["fresh"] = True; P["shot"] = 0; P["t"] = now
    if P["i"] >= len(S["q"]): P["end"] = True; LES.editor_request_end_play()
def bench():
    live = ue.load_asset(ROAD_DIR + "/MI_BerlinRoad_D_A"); tools = ue.AssetToolsHelpers.get_asset_tools()
    off = tools.duplicate_asset("MI_EdgeOff", "/Game/__CobbleTmp", live)
    E.set_material_instance_static_switch_parameter_value(off, "EdgeBlendOn", False); E.update_material_instance(off)
    log(f"instructions off {E.get_statistics(off).num_pixel_shader_instructions} on {E.get_statistics(live).num_pixel_shader_instructions}")
    gpu_timing.VARIANTS = ("off", "on"); gpu_timing.GPU_PATHS = ("nanite",)
    mesh = gpu_timing.import_plane(ue, "/Game/__CobbleTmp/Timing")
    a = SUB.spawn_actor_from_class(ue.StaticMeshActor, ue.Vector(14500, -6300, 20000))
    a.static_mesh_component.set_mobility(ue.ComponentMobility.MOVABLE); a.static_mesh_component.set_static_mesh(mesh)
    rt = ue.RenderingLibrary.create_render_target2d(S["world"], *gpu_timing.GPU_RESOLUTION, ue.TextureRenderTargetFormat.RTF_RGBA16F)
    ue.AutomationLibrary.finish_loading_before_screenshot()
    return gpu_timing.Bench(ue, S["world"], S["cam"], S["cap"], rt, a, {"off": off, "on": live}, HERE / (TAG + ".log"), log)
def stop():
    log("MAP DONE"); ue.unregister_slate_post_tick_callback(S["h"]); ue.SystemLibrary.quit_editor()
def tick(_):
    if S["busy"]: return
    S["busy"] = True
    try:
        if time.monotonic() - T0 > 900: raise TimeoutError("15 minutes")
        if S["bench"]:
            if S["bench"].tick(): S["bench"].report(); stop()
            return
        if S["i"] < 0:
            S["f"] += 1
            if S["f"] >= 60:
                setup(); S["i"] = 0; S["f"] = 0
                if os.environ.get("PLAY") == "1": play_begin()
                else: sharp()
            return
        if S.get("play"): play_tick(); return
        if S["i"] >= len(S["q"]):
            if os.environ.get("EDGE_BENCH") == "1": S["bench"] = bench()
            else: stop()
            return
        s, v, p = S["q"][S["i"]]
        if S["f"] == 0:
            arm, pitch = VIEWS[v]; a = math.radians(pitch); az = math.radians(25)
            loc = p + ue.Vector(-math.cos(a) * math.cos(az), -math.cos(a) * math.sin(az), math.sin(a)) * (arm * 100)
            rot = ue.MathLibrary.find_look_at_rotation(loc, p); S["cam"].set_actor_location_and_rotation(loc, rot, False, True)
            ue.get_editor_subsystem(ue.UnrealEditorSubsystem).set_level_viewport_camera_info(loc, rot)
        S["cap"].capture_scene(); S["f"] += 1
        if S["f"] < (200 if S["i"] < 1 else 40): return
        ue.RenderingLibrary.export_render_target(S["world"], S["rt"], OUT, f"{s}_{v}_live.png"); S["i"] += 1; S["f"] = 0
    except Exception:
        ue.log_error("RENDER FAILED\n" + traceback.format_exc()); ue.unregister_slate_post_tick_callback(S["h"]); ue.SystemLibrary.quit_editor()
    finally: S["busy"] = False
S["h"] = ue.register_slate_post_tick_callback(tick)
