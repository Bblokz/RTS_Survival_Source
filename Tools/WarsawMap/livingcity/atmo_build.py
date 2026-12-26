"""Smoke, steam and fire of Warsaw, below LivingCity/Atmosphere (Docs/Environment/WarsawLivingCity.md). Rerunnable, headless.
    sh run_headless.sh .../atmo_build.py atmo ["only=materials,systems,blueprint"]
Uses the recipe helpers of the Berlin atmosphere with every output path pointed at this folder; no Berlin or Paris asset is written.

  MPC_WarsawAtmosphere     knobs RuinSmoke, FireSmoke, Steam (1 = as built, 0 = off) and their colours
  M_WAR_ATM_Smoulder / _Column / _Steam   soft unlit sprites, lighter towards the pale south-west sun
  NS_WAR_ATM_Flames, Column_Big / _Mid / _Thin, Smoulder_Wisp / _Shell / _Heavy / _Dark, Steam_Thin / _Full / _Leak, Chimney_Grey / _Black
  BP_WAR_ATM_Fire          flames, shadowless flickering light and own fire sound (a copy of the Paris fire)"""
import math
import sys
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/livingcity")
from lct_common import *      # noqa: F401,F403
sys.path.insert(0, ROOT + "Source/Tools/BerlinMap/atmosphere")
import atmosphere_build as ab      # noqa: E402

BERLIN = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Atmosphere/"
PARIS_FIRE = "/Game/RTS_Survival/Blueprints/Environment/Paris/Atmosphere/BP_PAR_ATMO_Fire"
WIND_YAW = 35.0
FAR_FADE = (8500.0, 9800.0)      # cm of depth: what is 150 m away, where the effect type pauses it, stands at least 98 m deep in the picture
PLUME_FADE = (14000.0, 24000.0)      # cm: the 60 m plume over a fire is only for films and overviews; the widest RTS zoom sees about 100 m deep and must not be hidden by it
WARM = {"Column": 26.0, "Smoulder": 14.0}      # s: far smoke is paused before it has grown; without this the first visit to a place saw it start from nothing
NEW = ATMO + "/Threads"      # the first smoke (round puffs) lies beside it in Atmosphere/ and is no longer placed
SMOKE_REACH = 120000.0      # cm; the overview pictures and films look across the whole city
SUN = (0.6037, 0.4716, 0.6428)      # towards the sun: yaw 38, pitch -40 (terrain/warsaw_map_build.py step_light), so it stands in the south-west
SUN = (-SUN[0], -SUN[1], SUN[2])
ab.FOLDER, ab.MPC, ab.RECIPE_FILE = ATMO, ATMO + "/MPC_WarsawAtmosphere", SAVED + "atmo_recipe.json"
ab.WIND = (math.cos(math.radians(WIND_YAW)), math.sin(math.radians(WIND_YAW)))
ab.KNOB_SCALARS = [("RuinSmoke", 1.0), ("FireSmoke", 1.0), ("Steam", 1.0)]
ab.KNOB_COLOURS = [("RuinSmokeColor", (0.200, 0.192, 0.182, 1.0)), ("FireSmokeColor", (0.013, 0.012, 0.011, 1.0)), ("SteamColor", (0.52, 0.53, 0.54, 1.0))]
assert ab.FOLDER.startswith(HOME) and ab.MPC.startswith(HOME)
ONLY = next((a[5:].split(",") for a in sys.argv if a.startswith("only=")), ["materials", "systems", "threads", "reach", "warm", "blueprint"])


def build_knobs():
    if not ASSETS.does_asset_exist(ab.MPC): TOOLS.create_asset("MPC_WarsawAtmosphere", ATMO, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew()); ab.save(unreal.load_asset(ab.MPC))
    return ab.build_collection("reset" in sys.argv)


def sprite_material(name, collection, knob_name, colour_name, fade_distance, camera_fade, shade, far_fade=None, sway=0.0, fold=False):
    """Each puff is a soft ball, brighter towards the sun. Drawn before the fog of war's post process."""
    P = unreal.MaterialProperty; m = ab.fresh_material(name)
    setp(m, blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, shading_model=unreal.MaterialShadingModel.MSM_UNLIT, two_sided=True, used_with_niagara_sprites=True, use_translucency_vertex_fog=False, translucency_pass=unreal.MaterialTranslucencyPass.MTP_BEFORE_DOF)
    puff = ab.node(m, "ParticleSubUV", -1300, 0, texture=unreal.load_asset(ab.PUFFS), blend=False, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS); particle = ab.node(m, "ParticleColor", -1300, 300)
    code = "float3 D = (P - C) / max(R, 1.0);\nfloat Lit = saturate(0.5 + 0.62 * dot(D, float3(%.4f, %.4f, %.4f)));\nreturn K * Tint * lerp(%.3f, %.3f, Lit) * lerp(1.0, 0.74, Billow);" % (SUN + shade)
    c = ab.custom(m, -700, 100, code, ["P", "C", "R", "K", "Tint", "Billow"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, "smoke puff in the Warsaw sun")
    for source, out, pin in ((ab.node(m, "WorldPosition", -1300, 500, world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS), "", "P"), (ab.node(m, "ParticlePositionWS", -1300, 600), "", "C"), (ab.node(m, "ParticleRadius", -1300, 700), "", "R"), (ab.knob_colour(m, collection, colour_name, -1300, 800), "", "K"), (particle, "RGB", "Tint"), (puff, "G", "Billow")): ab.link(source, out, c, pin)
    alpha, scaled = ab.node(m, "Multiply", -900, 350), ab.node(m, "Multiply", -700, 350); ab.link(puff, "R", alpha, "A"); ab.link(particle, "A", alpha, "B"); ab.link(alpha, "", scaled, "A"); ab.link(ab.knob(m, collection, knob_name, -900, 480), "", scaled, "B")
    near = ab.node(m, "Subtract", -700, 600, const_b=camera_fade[0]); ab.link(ab.node(m, "PixelDepth", -900, 600), "", near, "A"); ramp = ab.node(m, "Divide", -550, 600, const_b=camera_fade[1] - camera_fade[0]); ab.link(near, "", ramp, "A")
    clamp = ab.node(m, "Saturate", -400, 600); ab.link(ramp, "", clamp, ""); faded = ab.node(m, "Multiply", -400, 400); ab.link(scaled, "", faded, "A"); ab.link(clamp, "", faded, "B"); sat = ab.node(m, "Saturate", -250, 400)
    if far_fade:
        away = ab.node(m, "Subtract", -700, 760, const_a=far_fade[1]); ab.link(ab.node(m, "PixelDepth", -900, 760), "", away, "B"); fall = ab.node(m, "Divide", -550, 760, const_b=far_fade[1] - far_fade[0]); ab.link(away, "", fall, "A"); hold = ab.node(m, "Saturate", -400, 760); ab.link(fall, "", hold, "")
        both = ab.node(m, "Multiply", -330, 560); ab.link(faded, "", both, "A"); ab.link(hold, "", both, "B"); faded = both
    if sway or fold:
        # sway: the smoke snakes in the wind, more with height, each source in its own rhythm.  fold: nearer than camera_fade[0] a puff shrinks to a point, no pixels, so the RTS camera pays nothing
        code = "float3 L = C - A;\nfloat H = max(L.z, 0.0), Ph = frac(dot(A.xy, float2(0.00137, 0.00231))) * 6.283;\nfloat3 O = %.1f * saturate(H / 1400.0) * float3(sin(0.8 * T - 0.0042 * H + Ph), cos(0.63 * T - 0.0033 * H + Ph), 0.0);\nreturn O + (C - P) * step(length(C - Eye), %.1f);" % (sway, camera_fade[0] if fold else 0.0)
        move = ab.custom(m, -700, 950, code, ["P", "C", "A", "T", "Eye"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, "smoke snakes in the wind")
        for source, pin in ((ab.node(m, "WorldPosition", -1000, 900, world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS), "P"), (ab.node(m, "ParticlePositionWS", -1000, 980), "C"), (ab.node(m, "ActorPositionWS", -1000, 1060), "A"), (ab.node(m, "Time", -1000, 1140), "T"), (ab.node(m, "CameraPositionWS", -1000, 1220), "Eye")): ab.link(source, "", move, pin)
        lib = unreal.NomadicDeployEditorLibrary; assert lib.connect_world_position_offset(move, ""), "World Position Offset not wired"; lib.refresh_material(m)
    ab.link(faded, "", sat, "")
    ab.out(c, "", P.MP_EMISSIVE_COLOR); ab.out(ab.depth_fade(m, -50, 400, sat, fade_distance), "", P.MP_OPACITY); ab.MEL.recompile_material(m); ab.save(m)


def build_materials(collection):
    sprite_material("M_WAR_ATM_Steam", collection, "Steam", "SteamColor", 60.0, (300.0, 900.0), (0.74, 1.18))
    spark = own_copy("/Game/RTS_Survival/Blueprints/Environment/Berlin/Soundscape/M_BerlinSnd_Glow", ATMO + "/M_WAR_ATM_Spark"); spark.set_editor_property("translucency_pass", unreal.MaterialTranslucencyPass.MTP_BEFORE_DOF); ab.MEL.recompile_material(spark); ab.save(spark)


def build_thread_materials(collection):
    """Below Threads/. The shades carry the colour as well (last two numbers), so the shared knobs keep their values."""
    ab.FOLDER = NEW
    sprite_material("M_WAR_ATM_Thread", collection, "RuinSmoke", "RuinSmokeColor", 50.0, (600.0, 2000.0), (0.62, 1.35), FAR_FADE, sway=150.0)
    sprite_material("M_WAR_ATM_Dark", collection, "FireSmoke", "FireSmokeColor", 90.0, (700.0, 2200.0), (1.0, 3.2), sway=190.0)
    sprite_material("M_WAR_ATM_Plume", collection, "FireSmoke", "FireSmokeColor", 300.0, PLUME_FADE, (1.0, 3.2), sway=500.0, fold=True)
    ab.FOLDER = ATMO


def rising(name, material, rate, lifetime, size, rise, lean, alpha, grow, box, glow=0.0, centre=30.0, tint=1.0):
    """Smoke that rises, slows down, leans with the wind and widens. glow: the first moment is lit by the fire under it."""
    drag, (wx, wy), end = 0.2, ab.WIND, lifetime[1]; far = lean[1] / drag * (end - (1.0 - math.exp(-drag * end)) / drag) + 300.0; top, wide, one = rise[1] / drag + 400.0, box + size[1] * grow * 0.6, [(0, 1), (1, 1)]
    colours = ([(0, 1 + 9 * glow), (0.05, 1 + 1.6 * glow), (0.12, 1.0), (1, 1.0)], [(0, 1 + 2.6 * glow), (0.05, 1 + 0.4 * glow), (0.12, 1.0), (1, 1.0)], one) if glow else None
    return ab.layer(name, material, rate=rate, lifetime=lifetime, size=size, color_low=(0.94 * tint,) * 3 + (1.0,), color_high=(tint,) * 3 + (1.0,), velocity=ab.v3range((-20.0, -20.0, rise[0]), (20.0, 20.0, rise[1])), box=(box, box, min(40.0, box)), centre_z=centre,
                    alpha_curve=[(0, 0.0), (0.06, alpha), (0.35, alpha * 0.62), (0.7, alpha * 0.24), (1, 0.0)], size_curve=[(0, 1.0), (0.3, 1.0 + (grow - 1.0) * 0.5), (1, grow)], bounds=((-wide - 300.0, -wide - 300.0, -150.0), (wide + wx * far, wide + wy * far, top)),
                    drag=drag, acceleration=((wx * lean[0], wy * lean[0], 0.0), (wx * lean[1], wy * lean[1], 0.0)), rotation_rate=(-8, 8), colour_curves=colours)


def awake(emitter, offset=(0, 0)):
    """Berlin's layer also puts the emitter itself to sleep by distance and starts it at age 0 when it wakes: smoke that begins as a ball. The effect type's pause is enough, it keeps the smoke as it stood."""
    p = emitter["emitter_properties"]; assert "bEnableDistanceCulling=True" in p["EmitterState"]; p["EmitterState"] = p["EmitterState"].replace("bEnableDistanceCulling=True", "bEnableDistanceCulling=False")
    i = emitter["modules"]["InitializeParticle"]; i["InitialPositionDistribution"] = i["InitialPositionDistribution"].replace("=(0,0,", "=(%d,%d," % offset).replace("X=0,Y=0,", "X=%d,Y=%d," % offset); return emitter


OVERLAP = 0.14      # share of the puffs in a row that really lie over each other: they sway and spread. 0.36 (all on one line) gave smoke that nobody saw at the usual zoom


def thread(name, material, rate, life, size, rise, lean, dense, grow, box, glow=0.0, centre=20.0, tint=1.0, drag=0.1, offset=(0, 0), tail=1.0):
    """A thin thread of smoke that rises past the house and drifts off. Never a ball: many small puffs in a row. dense = how opaque the thread is; each puff's alpha follows from how many of them
    lie over each other there (they come closer together as the smoke slows down and widens), so the thread thins out evenly instead of clotting at its top."""
    hue = tint if isinstance(tint, tuple) else (tint,) * 3
    (wx, wy), end = ab.WIND, life[1]; mean, v0 = 0.5 * (life[0] + life[1]), 0.5 * (rise[0] + rise[1]); at = lambda t: 1.0 + (grow - 1.0) * (t / 0.3 * 0.42 if t < 0.3 else 0.42 + (t - 0.3) / 0.7 * 0.58)      # noqa: E731
    want = [(0.0, 0.0), (0.03, 0.8), (0.08, 1.0), (0.2, 1.0), (0.35, 0.92), (0.5, 0.78), (0.65, 0.58), (0.8, 0.33), (0.92, 0.12), (1.0, 0.0)]; want = [(t, e ** (tail if t > 0.3 else 1.0)) for t, e in want]; alpha = []
    for t, e in want:
        speed = math.hypot(v0, lean[1] / drag * (math.exp(drag * mean * t) - 1.0)) * math.exp(-drag * mean * t); over = max(1.0, OVERLAP * 0.5 * sum(size) * at(t) * rate / speed); alpha.append((t, round(1.0 - (1.0 - dense * e) ** (1.0 / over), 4)))
    far = lean[1] / drag * (end - (1.0 - math.exp(-drag * end)) / drag) + 500.0; top = rise[1] / drag * (1.0 - math.exp(-drag * end)) + 500.0; wide, one = box + size[1] * grow * 0.6 + 550.0, [(0, 1), (1, 1)]
    colours = ([(0, 1 + 9 * glow), (0.04, 1 + 1.6 * glow), (0.10, 1.0), (1, 1.0)], [(0, 1 + 2.6 * glow), (0.04, 1 + 0.4 * glow), (0.10, 1.0), (1, 1.0)], one) if glow else None
    return awake(ab.layer(name, material, rate=rate, lifetime=life, size=size, color_low=tuple(0.94 * v for v in hue) + (1.0,), color_high=tuple(hue) + (1.0,), velocity=ab.v3range((-7.0, -7.0, rise[0]), (7.0, 7.0, rise[1])), box=(box, box, min(30.0, box)), centre_z=centre, alpha_curve=alpha,
                          size_curve=[(0, 1.0), (0.3, at(0.3)), (1, grow)], bounds=((-wide, -wide, -150.0), (wide + wx * far, wide + wy * far, top)), drag=drag, acceleration=((wx * lean[0], wy * lean[0], 0.0), (wx * lean[1], wy * lean[1], 0.0)), rotation_rate=(-10, 10), colour_curves=colours), offset)


def sparks(rate):
    wx, wy = ab.WIND
    e = ab.layer("Sparks", ATMO + "/M_WAR_ATM_Spark", rate=rate, lifetime=(1.4, 3.2), size=(7, 14), color_low=(6.0, 1.7, 0.30, 1.0), color_high=(9.0, 3.0, 0.60, 1.0), velocity=ab.v3range((-70.0, -70.0, 220.0), (110.0, 110.0, 520.0)), box=(130.0, 130.0, 60.0), centre_z=40.0, alpha_curve=[(0, 0.0), (0.05, 1.0), (0.7, 0.8), (1, 0.0)],
                 size_curve=[(0, 1.0), (1, 0.5)], bounds=((-600.0, -600.0, -100.0), (1400.0, 1200.0, 1500.0)), drag=0.5, acceleration=((wx * 60.0, wy * 60.0, 0.0), (wx * 190.0, wy * 190.0, 60.0)), rotation_rate=(0, 0))
    state = e["emitter_properties"]["EmitterState"]; assert state.startswith("(LoopBehavior"), state; e["emitter_properties"]["EmitterState"] = state.replace("(LoopBehavior", "(InactiveResponse=Kill,LoopBehavior", 1)      # the house is gone: no sparks hang in the air
    e["renderer"]["SubImageSize"] = "(X=1,Y=1)"; e["modules"]["SubUVAnimation"] = {"bModuleEnabled": "False"}
    return e


def system(name, *layers, folder=ATMO):
    return {"target": folder + "/NS_WAR_ATM_" + name, "base": ab.FOUNTAIN.split(".")[0], "disable": ["Fountain"], "stateless": [awake(q) if "bEnableDistanceCulling=True" in q["emitter_properties"]["EmitterState"] else q for q in layers]}


def recipe():
    steam = ATMO + "/M_WAR_ATM_Steam"
    return [{"target": ATMO + "/NS_WAR_ATM_Flames", "base": ab.FIRE_RUIN_BASE, "disable": ["Smoke_"], "stateless": []},
            system("Steam_Thin", rising("Steam", steam, 4.0, (1.6, 2.6), (28, 46), (60, 95), (34, 60), 0.34, 3.0, 22, centre=0.0)), system("Steam_Full", rising("Steam", steam, 9.0, (2.2, 3.6), (45, 80), (95, 150), (40, 70), 0.42, 3.2, 34, centre=0.0)),
            system("Steam_Leak", rising("Steam", steam, 14.0, (0.7, 1.3), (14, 24), (150, 240), (120, 190), 0.55, 4.0, 4, centre=0.0))]


def threads():      # every thread is born narrow (1 to 2.8 m) and widens: puffs of 3.5 m at the source read as black smudges on the lens
    """All smoke of ruins, fires and chimneys."""
    smoulder, column, far = (NEW + "/M_WAR_ATM_" + n for n in ("Thread", "Dark", "Plume"))
    def plume(k): return thread("Plume", far, 3.0, (18, 24), (560 * k, 700 * k), (560 * k, 660 * k), (12, 18), 0.80, 3.6, 150, centre=600.0 * k, drag=0.05)
    def new(name, *layers): return system(name, *layers, folder=NEW)
    return [new("Column_Big", thread("Column", column, 9.0, (11, 14), (240, 280), (600, 680), (40, 54), 0.90, 4.1, 110, glow=0.42, tail=1.7), plume(1.0), sparks(12.0)), new("Column_Mid", thread("Column", column, 9.0, (11, 14), (190, 220), (540, 610), (40, 54), 0.88, 4.2, 75, glow=0.42, tail=1.7), plume(0.85), sparks(6.0)),
            new("Column_Thin", thread("Column", column, 10.0, (10, 13), (140, 165), (470, 530), (38, 50), 0.82, 4.2, 48, glow=0.3, tail=1.7), plume(0.65)),
            new("Smoulder_Wisp", thread("Smoke", smoulder, 12.0, (10, 13), (62, 72), (330, 370), (30, 40), 0.66, 4.4, 14)),
            new("Smoulder_Shell", thread("Smoke", smoulder, 11.0, (10, 14), (92, 106), (380, 425), (32, 42), 0.72, 4.2, 28), thread("Smoke2", smoulder, 12.0, (8, 11), (54, 62), (320, 360), (34, 44), 0.56, 4.2, 12, offset=(190, -120))),
            new("Smoulder_Heavy", thread("Smoke", smoulder, 9.0, (11, 14), (165, 190), (450, 505), (34, 44), 0.80, 3.9, 65, tint=0.55), thread("Smoke2", smoulder, 10.0, (9, 12), (84, 98), (380, 420), (32, 42), 0.62, 4.2, 24, tint=0.8, offset=(-260, 180))),
            new("Smoulder_Dark", thread("Smoke", smoulder, 11.0, (10, 14), (112, 130), (430, 485), (38, 48), 0.74, 4.2, 32, glow=0.3, tint=(0.34, 0.29, 0.245))),
            new("Chimney_Grey", thread("Smoke", smoulder, 9.0, (8, 11), (62, 72), (230, 270), (34, 46), 0.62, 4.6, 26, centre=0.0, tint=1.15)), new("Chimney_Black", thread("Smoke", column, 8.0, (8, 11), (95, 110), (280, 320), (34, 46), 0.74, 4.2, 45, centre=0.0))]


def build_reach():
    """The columns over the 14 fires are seen from afar (films, overview) and must stand when the camera arrives: a paused one needs 8 s to grow. Only the reach differs from
    Berlin's type. Smoulders, kitchen smoke, flames and steam keep the 150 m of NET_BerlinAtmosphere; the smoulder material has faded out before (FAR_FADE)."""
    path = ATMO + "/NET_WAR_ATM_Column"; own_copy(BERLIN + "NET_BerlinAtmosphere", path); kind = unreal.load_asset(path); rules = kind.get_editor_property("system_scalability_settings"); text = rules.export_text()
    far = text.replace("MaxDistance=15000.000000", "MaxDistance=%.6f" % SMOKE_REACH)
    if far == text and "%.6f" % SMOKE_REACH not in text: error("reach not set", text[:600]); return
    if far != text: rules.import_text(far); kind.set_editor_property("system_scalability_settings", rules); ab.save(kind)
    log("reach", kind.get_editor_property("system_scalability_settings").export_text()[:500])
    for s in threads():
        if "Column" in s["target"]: n = unreal.load_asset(s["target"]); n.set_editor_property("effect_type", kind); ab.save(n); log("far", n.get_name(), n.get_editor_property("effect_type").get_name())


def build_systems(systems=None):
    systems = systems or recipe(); json.dump({"systems": systems}, open(ab.RECIPE_FILE, "w"), indent=1); unreal.SystemLibrary.execute_console_command(None, "RTS.ImpactVfx.BuildFromRecipe " + ab.RECIPE_FILE)
    kind = unreal.load_asset(BERLIN + "NET_BerlinAtmosphere")      # pauses beyond 150 m; shared, read only; build_reach gives the smoke its own
    for s in systems:
        n = unreal.load_asset(s["target"])
        if n is None: error("not built", s["target"]); continue
        n.set_editor_property("effect_type", kind); ab.save(n)
    log("systems", len(systems))


def build_warm():
    for s in threads():
        time = next((t for k, t in WARM.items() if k in s["target"]), 0.0)
        if not time: continue
        n = unreal.load_asset(s["target"]); n.set_editor_property("warmup_tick_delta", 0.25); n.set_editor_property("warmup_time", time); ticks = n.get_editor_property("warmup_tick_count"); ab.save(n); log("warm", n.get_name(), n.get_editor_property("warmup_time"), "s", ticks, "ticks")
        if ticks < time * 3: error("no warm-up", s["target"], ticks)


def build_blueprint():
    path = ATMO + "/BP_WAR_ATM_Fire"; own_copy(PARIS_FIRE, path); t = templates(path); log("fire parts", {k: v.get_class().get_name() for k, v in t.items()})
    setp(t["Fire"], asset=unreal.load_asset(ATMO + "/NS_WAR_ATM_Flames"), ld_max_draw_distance=15000.0); setp(t["FireLight"], max_draw_distance=30000.0, max_distance_fade_range=3000.0)
    setp(t["Sound"], sound=unreal.load_asset(SOUNDS + "/S_WAR_LCT_FireSmall"), attenuation_settings=unreal.load_asset(SOUNDS + "/Att_WAR_LCT_FireSmall"), concurrency_set=[unreal.load_asset(SOUNDS + "/SC_WAR_LCT_Fire")], auto_activate=False)
    unreal.BlueprintEditorLibrary.compile_blueprint(unreal.load_asset(path)); save(path)


mpc = build_knobs()
for step, make in (("materials", lambda: build_materials(mpc)), ("systems", build_systems), ("threads", lambda: (build_thread_materials(mpc), build_systems(threads()))), ("reach", build_reach), ("warm", build_warm), ("blueprint", build_blueprint)):
    if step in ONLY: make()
log("DONE atmo", ONLY, "errors:", len(ERRORS))
