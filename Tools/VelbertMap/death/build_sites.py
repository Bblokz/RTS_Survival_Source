"""Round 6 assets: the three stories, all under new names. Headless: DTH_STEPS=none sh run_assets.sh <this file> sites
    S_AGAIN=1 imports textures and meshes anew. S_BP=0 skips the Blueprints. Uses the helpers of build_assets.py; old assets are only read."""
import json
import math
import os
import sys
import traceback

sys.path[:0] = ["D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/death", "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/ruinkit"]
os.environ["DTH_STEPS"] = "none"
import unreal  # noqa: E402
import build_assets as ba  # noqa: E402
import cover_build as cb  # noqa: E402  (navigation box of things that tanks may crush)
import sites_layout as SL  # noqa: E402

AGAIN = os.environ.get("S_AGAIN") == "1"
ONLY = os.environ.get("S_ONLY", "").split()                         # parts of asset names; empty = all
wanted = lambda asset: not ONLY or any(o in asset for o in ONLY)
left_out = lambda asset: ba.HOME != ba.LIVE and not wanted(asset)             # a trial folder gets only what was asked for, live also what is missing
RECORD = json.load(open(ba.SRC + "maps/sites.json"))
# Canister: no steps, there are only three of 8,400 triangles. (The holes once blamed on the reducer were faces turned inwards.)
LODS = {"Canister": [(1, 1)], "Torn": [(1, 1), (.45, .12), (.15, .04)], "Tree": [(1, 1), (.5, .12), (.2, .04)], "Soil": [(1, 1), (.4, .12)],
        "Basket": [(1, 1), (.5, .10), (.25, .035)], "Wagon": [(1, 1), (.5, .13), (.2, .045)], "Shelter": [(1, 1), (.5, .13), (.2, .045)]}
CUES, COLLAPSE = "/Game/RTS_Survival/Sounds/Environment/KurskCrush/Cue_KU_Crush_", "/Game/RTS_Survival/Sounds/Settings/Collapse/"
DUST = "/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Effects/NS_DestructionSmoke_Dusty"
# mesh: crushed by, health, cue, tip speed, sink depth, sink seconds, navigation box (centre x, y, half x, half y, height), aim height
BREAKS = {"S1_Wagon": ("MEDIUM_OR_HEAVY_TANK", 350, "FenceWood", .10, 260, 2.6, (20, -35, 170, 125, 150), 70),
          "S2_Tree_A": ("ANY_TANK", 250, "Stump", .45, 430, 2.6, (0, 0, 32, 32, 180), 120), "S2_Tree_B": ("ANY_TANK", 250, "Stump", .45, 400, 2.6, (0, 0, 32, 32, 180), 120),
          "S2_Tree_C": ("ANY_TANK", 250, "Stump", .10, 260, 2.6, (40, 0, 150, 45, 100), 50)}


def textures():
    C, G = unreal.TextureCompressionSettings, unreal.TextureGroup
    kinds = {"BC": (True, C.TC_DEFAULT, G.TEXTUREGROUP_WORLD), "N": (False, C.TC_NORMALMAP, G.TEXTUREGROUP_WORLD_NORMAL_MAP), "ORM": (False, C.TC_MASKS, G.TEXTUREGROUP_WORLD)}
    for name in ("Soil", "SoilOld", "Story", "DeadWood"):
        for kind, (srgb, compression, group) in kinds.items():
            asset = "T_VEL_DTH_%s_%s" % (name, kind)
            if left_out(asset) or ba.eal.does_asset_exist(ba.TEX + "/" + asset) and not (AGAIN and wanted(asset)):
                continue
            t = ba.bring(ba.SRC + "textures/%s.png" % asset, ba.TEX, asset)
            for k, v in dict(srgb=srgb, compression_settings=compression, lod_group=group).items():
                t.set_editor_property(k, v)
            ba.save(ba.TEX + "/" + asset)
        if left_out(name):
            continue
        ba.instance(name, ba.PBR, {"BaseColor": name + "_BC", "Normal": name + "_N", "ORM": name + "_ORM"})


def meshes():
    sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    for asset, info in RECORD.items():
        if asset == "story" or left_out(asset):
            continue
        path = ba.MESHES + "/" + asset
        if ba.eal.does_asset_exist(path):
            if not (AGAIN and wanted(asset)):
                continue
            sub.remove_lods(unreal.load_asset(path))
        unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
        try:
            mesh = ba.bring(ba.SRC + "fbx/%s.fbx" % asset, ba.MESHES, asset, ba.options())
        finally:
            unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
        kind = next((k for k in ("Torn", "Canister", "Tree", "Soil", "Basket", "Wagon", "Shelter") if k in asset), None)
        if kind:
            reduce = unreal.EditorScriptingMeshReductionOptions()
            reduce.set_editor_property("auto_compute_lod_screen_size", False)
            reduce.set_editor_property("reduction_settings", [unreal.EditorScriptingMeshReductionSettings(percent_triangles=p, screen_size=s) for p, s in LODS[kind]])
            sub.set_lods(mesh, reduce)
        slots = [str(m.material_slot_name) for m in mesh.static_materials]
        ba.check(len(slots) == len(info["slots"]), "%s slots %s, wanted %s" % (asset, slots, info["slots"]))
        for i, slot in enumerate(slots):
            want = next((m for m in info["slots"] if m.lower() in slot.lower()), info["slots"][0] if len(slots) == 1 else None)
            if ba.check(want, "%s: slot %s unknown" % (asset, slot)):
                skin = ba.MATS + ("/M_VEL_DTH_Magnesium" if "Embers" in asset else "/MI_VEL_DTH_" + ("SoilOld" if "S0_Soil" in asset else want))
                mesh.set_material(i, unreal.load_asset(skin))
                ba.check(mesh.get_material(i) and mesh.get_material(i).get_path_name().startswith(skin + "."), "%s slot %d has %s" % (asset, i, mesh.get_material(i)))
        if "Briar" in info["slots"]:
            ba.check(sub.has_vertex_colors(mesh), asset + " vertex colours")
            for side in ("positive_bounds_extension", "negative_bounds_extension"):
                mesh.set_editor_property(side, unreal.Vector(10, 10, 10))
        sub.set_nanite_settings(mesh, unreal.MeshNaniteSettings(enabled=False), apply_changes=True)
        if not info["hulls"]:
            sub.remove_collisions(mesh)
            mesh.get_editor_property("body_setup").set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
        hulls = sub.get_simple_collision_count(mesh) + sub.get_convex_collision_count(mesh)
        ba.check((hulls > 0) == (info["hulls"] > 0), "%s has %d hulls" % (asset, hulls))
        box, lo, hi = mesh.get_bounding_box(), info["min_cm"], info["max_cm"]
        off = max(abs(a - b) for a, b in zip((box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z), (lo[0], -hi[1], lo[2], hi[0], -lo[1], hi[2])))
        ba.check(off < (14 if "Briar" in info["slots"] else 4), "%s: off by %.1f cm" % (asset, off))
        ba.save(path)
        ba.say("mesh %s tris %s slots %s hulls %d off %.1f" % (asset, [mesh.get_num_triangles(n) for n in range(sub.get_lod_count(mesh))], slots, hulls, off))


def tilted(c, tilt):
    if tilt:
        r = c.get_editor_property("relative_rotation")
        c.set_editor_property("relative_rotation", unreal.Rotator(roll=0, pitch=-tilt, yaw=r.yaw))


def site(n):
    mesh = lambda name: unreal.load_asset(ba.MESHES + "/SM_VEL_DTH_" + name)
    own = lambda part: mesh("S%d_%s" % (n, part))
    bp = ba.make_bp("BP_VEL_DemeterSite_" + SL.NAMES[n], unreal.VelbertDemeterSite)
    north, east, yaw = SL.PARTS[n]["basket"]
    fire = (north, east, SL.z(n, north, east), yaw)
    baskets = ("Basket", "BasketFallen", "Embers") if n == 1 else ("S%d_Basket" % n, "S%d_BasketFallen" % n, "S%d_Embers" % n)
    canister, basket, embers = (ba.native(bp, "M_" + p) for p in ("Canister", "Basket", "Embers"))
    for c, m, at, blocks in ((canister, own("Canister"), (0, 0, 0, 0), True), (basket, mesh(baskets[0]), fire, True)):
        c.set_editor_property("static_mesh", m)
        ba.put(c, at)
        ba.solid(c, blocks)
    embers.set_editor_property("static_mesh", mesh(baskets[2]))
    ba.put(embers, fire)
    a, (fx, fy, fz) = math.radians(yaw), SL.FIRE[n]
    flame_at = (north + fx * math.cos(a) - fy * math.sin(a), east + fx * math.sin(a) + fy * math.cos(a), fire[2] + fz, 0)
    flame, light, sound = (ba.native(bp, "M_" + p) for p in ("Flame", "FlameLight", "FireSound"))
    flame.set_asset(unreal.load_asset(ba.STEAM))
    ba.put(flame, flame_at, 0, False)
    ba.put(light, flame_at, 110, False)
    for k, v in dict(light_color=unreal.Color(r=214, g=240, b=255, a=255), intensity_units=unreal.LightUnits.CANDELAS, intensity=190.0, attenuation_radius=1200.0,
                     source_radius=45.0, volumetric_scattering_intensity=.6).items():
        light.set_editor_property(k, v)
    sound.set_editor_property("sound", unreal.load_asset(ba.SOUNDS + "/S_VEL_DTH_Magnesium"))
    sound.set_editor_property("attenuation_settings", unreal.load_asset(ba.SOUNDS + "/Att_VEL_DTH"))
    ba.put(sound, flame_at, 0, False)
    ba.added(bp, "Soil", "S%d_Soil" % n, (0, 0, 0, 0))
    north, east, yaw, tilt = SL.PARTS[n]["sign"]
    ba.added(bp, "Sign", "Sign", (north, east, SL.z(n, north, east), yaw))
    handles = {str(ba.SDL.get_variable_name(ba.SDL.get_data(h))): h for h in ba.SDS.k2_gather_subobject_data_for_blueprint(bp)}
    tilted(ba.SDL.get_object_for_blueprint(ba.SDL.get_data(handles["Sign"]), bp), tilt)
    if n == 3:
        ba.added(bp, "Shelter", "S3_Shelter", (0, 0, 0, 0), True)
    made = ba.finish(bp, tuning=unreal.load_asset(ba.HOME + "/DA_VEL_PurpleDeath"), site_number=n, whole_canister=own("Canister"), torn_canister=own("CanisterTorn"),
                     standing_basket=mesh(baskets[0]), fallen_basket=mesh(baskets[1]), ignite_sound=unreal.load_asset(ba.SOUNDS + "/S_VEL_DTH_Ignite"),
                     hiss_sound=unreal.load_asset(ba.SOUNDS + "/S_VEL_DTH_Warning"))
    cdo = unreal.get_default_object(made)
    for k in ("tuning", "whole_canister", "torn_canister", "standing_basket", "fallen_basket", "ignite_sound", "hiss_sound"):
        ba.check(cdo.get_editor_property(k), "site %d keeps %s" % (n, k))


def breakable(name):
    rule, health, cue, tip, sink, seconds, (x, y, hx, hy, high), aim = BREAKS[name]
    bp = ba.make_bp("BP_VEL_DTH_" + name, unreal.VelbertLivingProp)
    named = cb._named(bp)
    main = cb._own(bp, named, "MainMesh")
    for k, v in dict(static_mesh=unreal.load_asset(ba.MESHES + "/SM_VEL_DTH_" + name), mobility=unreal.ComponentMobility.MOVABLE, receives_decals=False, cast_shadow=True, ld_max_draw_distance=15000.0,
                     shadow_cache_invalidation_behavior=unreal.ShadowCacheInvalidationBehavior.RIGID).items():
        main.set_editor_property(k, v)
    cb.setup_nav_box(cb._own(bp, named, "NavBlock"), dict(cx=x, cy=y, hu=hx, hv=hy, yaw=0.0, z0=0.0, z1=float(high)), cb.nav_area_class(cb.CRUSH_NAV_AREA[rule]))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    fall, look = cdo.get_editor_property("fall"), unreal.VelbertLivingLook()
    for k, v in dict(crushed_by=getattr(unreal.CrushDestructionType, rule), tip_speed_scale=tip, sink_depth=float(sink), sink_seconds=seconds, sound=unreal.load_asset(CUES + cue),
                     attenuation=unreal.load_asset(COLLAPSE + "Att_Collapse"), concurrency=unreal.load_asset(COLLAPSE + "SC_Collapse"), dust=unreal.load_asset(DUST)).items():
        ba.check(v is not None, "%s: %s" % (name, k))
        fall.set_editor_property(k, v)
    for k, v in dict(is_visible=True, runs=False, sounds=False, has_effects=False, glow=0.0, soot=0.0).items():
        look.set_editor_property(k, v)
    made = ba.finish(bp, health=float(health), damage_reduction=4.0, aim_offset_points=[unreal.Vector(0, 0, aim)], fall=fall, can_be_hit=True, default_look=look, hear_distance=0.0)
    cdo = unreal.get_default_object(made)
    ba.check(cdo.get_editor_property("main_mesh").get_editor_property("static_mesh") and cdo.get_editor_property("can_be_hit"), name + " keeps its mesh")


def blueprints():
    for n in (1, 2, 3):
        site(n)
    for name in BREAKS:
        breakable(name)
    dead = ba.make_bp("BP_VEL_DTH_DeadCanister_Bare", unreal.Actor)          # no sign of danger here: this one is empty
    ba.added(dead, "Canister", "CanisterTorn", (0, 0, 0, 90), True)
    ba.added(dead, "Soil", "S0_Soil", (0, 0, 0, 0))
    ba.finish(dead)


for work in (textures, meshes) + ((blueprints,) if os.environ.get("S_BP") != "0" else ()):
    try:
        work()
    except Exception:
        ba.check(False, "%s: %s" % (work.__name__, traceback.format_exc()))
ba.say("SITES DONE fails=%d %s" % (len(ba.fails), ba.fails))
