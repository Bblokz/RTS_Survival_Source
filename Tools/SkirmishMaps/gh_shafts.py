"""Green light shafts through the intact hexagon panes of SK_Greenhouse (owner 2026-12-12: "add some green light rays
coming from still intact hex panels of slightly green tinted glass. Look at domruine there we use this too").

Same rule as SK_Domruine's stained glass ("they have to make sense"): every shaft starts at a whole pane that is still
in its frame and runs along the evening light until it meets the floor or a standing wall. The only standing hexagon
glass in the map is the honeycomb curtain walls (SM_GH_Curtain_Hex_A/B/C); their glass slot gets a slightly green
glass, and the whole panes facing the low sun throw the shafts.

Offline (plain python, no Unreal), recomputed from the dress file on every run because the generator moves walls:
    python gh_shafts.py            -> Saved/SkirmishMaps/Greenhouse/shafts/GH_shafts.json + plan.png
Unreal (throwaway editor on SK_Greenhouse, additive, own label prefix GH_Shaft_):
    import gh_shafts as S; S.step_shafts()     # after G.step_instances(); then save the map package
Pane table: gh_hex_panes.json (from the r2_out FBX through gh_hex_panes_dump_blender.py).
Kept out of gh_terrain_gen.py on purpose: that file belongs to the walls / paths work; this pass only reads its output.
"""
import json
import math
import os
import random
import re

HERE = os.path.dirname(os.path.abspath(__file__))
SAVED = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Greenhouse/"
DRESS_FILE = SAVED + "terrain/GH_dress.json"
LAYOUT_FILE = SAVED + "terrain/GH_layout.json"
HEIGHT_FILE = SAVED + "terrain/GH_height.raw"
OUT = SAVED + "shafts/"
PLAN = OUT + "GH_shafts.json"
PANES = os.path.join(HERE, "gh_hex_panes.json")
KIT_SRC = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/Greenhouse/Model/"

V, QUAD_CM = 820, 100.0
SIZE = (V - 1) * QUAD_CM
# The sun of gh_map_build.step_lighting (read from its source so the two never drift; roll, pitch, yaw).
SUN_FALLBACK = (0.0, -28.0, 40.0)
BEAM_EL = 42.0            # a shaft falls steeper than the 28 degree sun, or a 20 m pane would light 38 m of floor
# Owner 2026-12-12 (after the first look): "more wide and in their light you can see the hexagons behind them; less
# numerous of these rays but each individual one needs to be larger. Vary their sizes too." A shaft is now the light of
# a patch of several whole panes: SIZES are its width in panes (weights), the honeycomb frame shows in it as hexagons.
MAX_SHAFTS = 11
MIN_GAP_CM = 1900.0       # between the pane groups that throw a shaft
SIZES = ((1.6, 2), (2.3, 3), (3.0, 3), (3.8, 2))    # (width in panes, weight)
HEX_CELL_CM = 250.0       # the honeycomb cell: 2.5 m across
MIN_LEN_CM = 450.0
START_CLEAR_CM = 6000.0   # no shaft lands this close to a start (HQ and the first buildings)
MIN_ROW = 2               # the two lowest rows would throw stubs
GREEN = (0.42, 1.0, 0.36)  # shaft colour: the tint of the glass at full strength for light
POOL_EVERY = 1            # a shadowless pool light under every floor shaft (they are few now)


def sun_rotation():
    try:
        src = open(os.path.join(HERE, "gh_map_build.py")).read()
        m = re.search(r"def step_lighting\(\):.*?set_actor_rotation\(unreal\.Rotator\(([-\d.]+),\s*([-\d.]+),\s*([-\d.]+)\)",
                      src, re.S)
        if m:
            return tuple(float(v) for v in m.groups())
    except OSError:
        pass
    print("WARNING: sun rotation not found in gh_map_build.step_lighting, using", SUN_FALLBACK)
    return SUN_FALLBACK


# ===================================================================================================== offline plan
class Heights:
    def __init__(self):
        import numpy as np
        raw = np.fromfile(HEIGHT_FILE, dtype="<u2").reshape(V, V)
        self.Z = ((raw.astype("f8") - 32768.0) * 100.0 / 128.0).T[::-1, :]     # undo Gen.to_grid: row = north..south

    def __call__(self, x, y):
        fi = min(max((SIZE / 2.0 - x) / QUAD_CM, 0.0), V - 1.001)
        fj = min(max((y + SIZE / 2.0) / QUAD_CM, 0.0), V - 1.001)
        i, j = int(fi), int(fj)
        ti, tj = fi - i, fj - j
        f = self.Z
        return float(f[i, j] * (1 - ti) * (1 - tj) + f[i + 1, j] * ti * (1 - tj) + f[i, j + 1] * (1 - ti) * tj +
                     f[i + 1, j + 1] * ti * tj)


def _kit_bounds():
    out = {}
    for name in ("gh_kit.json", "gh_r2_kit.json"):
        try:
            for mesh, info in json.load(open(KIT_SRC + name))["meshes"].items():
                if "bounds_m_unreal" in info:
                    out[mesh] = info["bounds_m_unreal"]
        except (OSError, KeyError):
            pass
    return out


def _walls(dress, bounds):
    """Standing walls as segments (x0, y0, x1, y1, half thickness, top z) from the dress instances."""
    segs = []
    for k, e in enumerate(dress["inst"]):
        name = e["mesh"].rsplit("/", 1)[1]
        if not any(t in name for t in ("Curtain", "Wall_", "Retain", "Parapet", "Pylon", "DomeRib_Tall")):
            continue
        b = bounds.get(name)
        if not b:
            continue
        s = e["s"]
        a = math.radians(e["yaw"])
        ux, uy = math.cos(a), math.sin(a)
        x0, x1 = b[0][0] * 100.0 * s[0], b[1][0] * 100.0 * s[0]
        mid_y = (b[0][1] + min(b[1][1], 0.6)) * 50.0 * s[1]     # the lean of a curtain is above head height: core only
        ox, oy = e["x"] - uy * mid_y, e["y"] + ux * mid_y
        segs.append((ox + ux * x0, oy + uy * x0, ox + ux * x1, oy + uy * x1, 45.0, e["z"] + b[1][2] * 100.0 * s[2], k))
    return segs


def _seg_dist(x, y, s):
    x0, y0, x1, y1 = s[:4]
    ln2 = (x1 - x0) ** 2 + (y1 - y0) ** 2
    t = max(0.0, min(1.0, ((x - x0) * (x1 - x0) + (y - y0) * (y1 - y0)) / ln2)) if ln2 else 0.0
    return math.hypot(x - x0 - t * (x1 - x0), y - y0 - t * (y1 - y0))


def plan(write=True, verbose=True):
    from shapely.geometry import Point, Polygon
    dress = json.load(open(DRESS_FILE))
    layout = json.load(open(LAYOUT_FILE))
    panes = json.load(open(PANES))
    z = Heights()
    bounds = _kit_bounds()
    walls = _walls(dress, bounds)
    campus = Polygon([tuple(p) for p in next(r for r in layout["regions"] if r["id"] == "campus")["points"]])
    starts = [tuple(v) for v in layout["starts"].values()]
    roll, pitch, yaw = sun_rotation()
    el = math.radians(BEAM_EL)
    a = math.radians(yaw)
    D = (math.cos(a) * math.cos(el), math.sin(a) * math.cos(el), -math.sin(el))
    hexes = [(k, e) for k, e in enumerate(dress["inst"]) if "Curtain_Hex" in e["mesh"]]
    ends = []                                       # module end points: a seam pane is whole where two modules meet
    for k, e in hexes:
        ay = math.radians(e["yaw"])
        ends.append((e["x"], e["y"], k))
        ends.append((e["x"] + math.cos(ay) * 500.0 * e["s"][0], e["y"] + math.sin(ay) * 500.0 * e["s"][0], k))
    rng = random.Random("gh:shafts")
    cands, why = [], {}

    def drop(reason):
        why[reason] = why.get(reason, 0) + 1

    for k, e in hexes:
        name = e["mesh"].rsplit("/", 1)[1]
        ay = math.radians(e["yaw"])
        ux, uy = math.cos(ay), math.sin(ay)
        nx, ny = -uy, ux                            # local +y: inside of the hall, the side the top leans to
        for p in panes["meshes"].get(name, []):
            if not p["intact"] or p["row"] < MIN_ROW:
                continue
            lx = p["x_cm"] * e["s"][0]
            if p["seam"]:
                sx, sy = e["x"] + ux * lx, e["y"] + uy * lx
                if not any(j != k and math.hypot(sx - qx, sy - qy) < 40.0 for qx, qy, j in ends):
                    drop("seam pane at a run end")
                    continue
            ly = p["y_cm"] * e["s"][1]
            gx, gy = e["x"] + ux * lx + nx * ly, e["y"] + uy * lx + ny * ly
            gz = e["z"] + p["z_cm"] * e["s"][2]
            facing = D[0] * nx + D[1] * ny
            if abs(facing) / math.cos(el) < 0.3:
                drop("light grazes the pane")
                continue
            # walk the beam from the middle of the pane until it meets the floor or a standing wall
            t, foot, floor = 0.0, None, False
            while t < 6000.0:
                t += 25.0
                x, y, zz = gx + D[0] * t, gy + D[1] * t, gz + D[2] * t
                g = z(x, y)
                if zz <= g + 8.0:
                    foot, floor = (x, y, g + 8.0), True
                    break
                if t > 150.0 and any(s[6] != k and zz < s[5] and _seg_dist(x, y, s) < s[4] for s in walls):
                    foot = (x, y, zz)
                    break
            if foot is None:
                drop("no floor in reach")
                continue
            if t < MIN_LEN_CM:
                drop("too short")
                continue
            if not campus.contains(Point(foot[0], foot[1])):
                drop("lands outside the glasshouse")
                continue
            if any(math.hypot(foot[0] - sx_, foot[1] - sy_) < START_CLEAR_CM for sx_, sy_ in starts):
                drop("lands in a start")
                continue
            score = (2.0 if p["lean"] else 0.0) + p["row"] * 0.1 + rng.random() * 0.8
            cands.append({"score": score, "module": k, "mesh": name, "row": p["row"], "lean": p["lean"],
                          "g": [round(gx, 1), round(gy, 1), round(gz, 1)], "f": [round(v, 1) for v in foot],
                          "floor": floor, "len": round(t, 1), "into": "inside" if facing > 0 else "outside",
                          "w": round(panes["pane_width_cm"] * e["s"][0], 1), "h": round(panes["pane_height_cm"], 1)})
    cands.sort(key=lambda c: -c["score"])
    shafts, per_module = [], {}
    for c in cands:
        if len(shafts) >= MAX_SHAFTS:
            drop("over the cap")
            continue
        if per_module.get(c["module"], 0) >= 1:
            drop("one per module")
            continue
        if any(math.hypot(c["g"][0] - s["g"][0], c["g"][1] - s["g"][1]) < MIN_GAP_CM for s in shafts):
            drop("too close to another shaft")
            continue
        k = _pick_size(rng)
        # the group must stand on honeycomb: enough hexagon modules round the pane to carry a beam this wide
        need = max(1, int(math.ceil(k * panes["pane_width_cm"] / 500.0)))
        near = sum(1 for _j, e in hexes if math.hypot(e["x"] - c["g"][0], e["y"] - c["g"][1]) < k * panes["pane_width_cm"] / 2.0 + 500.0)
        while near < need and k > SIZES[0][0]:
            k = max(SIZES[0][0], k - 0.7)
            need = max(1, int(math.ceil(k * panes["pane_width_cm"] / 500.0)))
        if near < need:
            drop("not enough honeycomb round it")
            continue
        c["size"] = round(k, 2)
        c["w"] = round(c["w"] * k, 1)
        c["h"] = round(c["h"] * (0.75 + 0.35 * k), 1)
        c["cells_across"] = round(c["w"] / HEX_CELL_CM, 2)
        per_module[c["module"]] = 1
        shafts.append(c)
    floor_n = 0
    for s in shafts:
        s.pop("score")
        s["pool"] = False
        if s["floor"]:
            s["pool"] = floor_n % POOL_EVERY == 0
            floor_n += 1
    out = {"sun": [roll, pitch, yaw], "beam": {"yaw": yaw, "elevation": BEAM_EL}, "colour": list(GREEN),
           "modules": len(hexes), "candidates": len(cands), "dropped": why, "shafts": shafts,
           "dress_mtime": os.path.getmtime(DRESS_FILE)}
    if write:
        os.makedirs(OUT, exist_ok=True)
        json.dump(out, open(PLAN, "w"), indent=1)
        draw(out)
    if verbose:
        print("shafts: %d hexagon modules, %d candidate panes, %d shafts (%d on the floor, %d pools), dropped %s" % (
            len(hexes), len(cands), len(shafts), floor_n, sum(s["pool"] for s in shafts), why))
    return out


def _pick_size(rng):
    total = sum(w for _k, w in SIZES)
    r = rng.uniform(0.0, total)
    for k, w in SIZES:
        r -= w
        if r <= 0.0:
            return k
    return SIZES[-1][0]


def draw(out):
    from PIL import Image, ImageDraw
    img = Image.open(SAVED + "terrain/preview.png").convert("RGB")
    d = ImageDraw.Draw(img)

    def px(x, y):
        return ((y + SIZE / 2.0) / QUAD_CM * 2.0, (SIZE / 2.0 - x) / QUAD_CM * 2.0)

    for s in out["shafts"]:
        a, b = px(*s["g"][:2]), px(*s["f"][:2])
        d.line([a, b], fill=(90, 255, 80), width=max(3, int(s["w"] / 60.0)))
        d.ellipse([a[0] - 5, a[1] - 5, a[0] + 5, a[1] + 5], fill=(255, 255, 255))
        r = 14 if s["pool"] else 8
        d.ellipse([b[0] - r, b[1] - r, b[0] + r, b[1] + r], outline=(90, 255, 80), width=3)
    half = 30600.0
    a, b = px(half, -half), px(-half, half)
    img.crop((int(a[0]), int(a[1]), int(b[0]), int(b[1]))).save(OUT + "plan.png")


# ===================================================================================================== Unreal step
PREFIX = "GH_Shaft_"
SHAFT_STRENGTH = 0.6
POOL = dict(intensity=4.0, radius=760.0)     # round 2: the hexagon patch carries the floor light; the pool only warms it
GLASS_GREEN = ("(0.22, 0.47, 0.27)", "(0.50, 0.70, 0.52)")      # clear, milky (wall glass was 0.30 0.42 0.36)
HEX_MESHES = ("SM_GH_Curtain_Hex_A", "SM_GH_Curtain_Hex_B", "SM_GH_Curtain_Hex_C")
CLOUD = "/Game/Brushify/Materials/Fog/Textures/T_Cloud_01"


def _custom(mat, code, names, x, y):
    import unreal
    node = unreal.MaterialEditingLibrary.create_material_expression(mat, unreal.MaterialExpressionCustom, x, y)
    node.set_editor_property("code", code)
    node.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    ins = []
    for n in names:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    node.set_editor_property("inputs", ins)
    return node


def _unlit(path, blend, build, rebuild):
    """An unlit two-sided material in the map's data folder (copied from dom_map_build, not imported: importing it
    retargets the shared world helper at SK_Domruine)."""
    import unreal
    mel = unreal.MaterialEditingLibrary
    eal = unreal.EditorAssetLibrary
    if eal.does_asset_exist(path):
        mat = unreal.load_asset(path)
        if not rebuild:
            return mat
        mel.delete_all_material_expressions(mat)
    else:
        home, name = path.rsplit("/", 1)
        mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, home, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", blend)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("translucency_pass", unreal.MaterialTranslucencyPass.MTP_BEFORE_DOF)   # under the fog of war
    build(mat, mel)
    mel.recompile_material(mat)
    eal.save_asset(path, False)
    return mat


# The honeycomb frame as seen through the light: hexagon cells (across = 1 unit), frame lines dark. p in cell units.
HEX_LATTICE = ("float2 hs = float2(1.0, 1.7320508); float2 ha = (frac(p / hs) - 0.5) * hs; "
               "float2 hb = (frac((p - hs * 0.5) / hs) - 0.5) * hs; float2 hg = dot(ha, ha) < dot(hb, hb) ? ha : hb; "
               "float2 hc = abs(hg); float hx = max(dot(hc, hs * 0.5), hc.x); "      # 0.5 on a cell edge
               "float frame = smoothstep(0.405, 0.465, hx); ")


def _scalar(mat, mel, name, value, x, y):
    import unreal
    node = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", value)
    return node


def _build_shaft(mat, mel):
    """Light shaft on a card (additive): soft across, faded at both ends, slow drifting haze and dust motes (the
    SK_Domruine stained-glass shaft, with a hexagon-soft edge on the long side)."""
    import unreal
    E, C = mel.create_material_expression, mel.connect_material_expressions
    uv = E(mat, unreal.MaterialExpressionTextureCoordinate, -1100, 0)
    # face: a card seen edge-on fades out, or the crossed card draws a hard bright line from the high game camera
    cam = E(mat, unreal.MaterialExpressionCameraVectorWS, -1100, -140)
    nrm = E(mat, unreal.MaterialExpressionVertexNormalWS, -1100, -60)
    # round 2 (owner): wide shafts with the honeycomb in their light. Across: a soft-shouldered band (wide, not a
    # thin glowing rod); inside it the hexagon cells of the frame, stretched along the beam (CellsAcross / CellsAlong
    # per shaft instance), the frame lines dark.
    across = _scalar(mat, mel, "CellsAcross", 2.0, -1100, -260)
    along = _scalar(mat, mel, "CellsAlong", 6.0, -1100, -200)
    shape = _custom(mat, "float a = smoothstep(0.0, 0.22, UV.y) * smoothstep(0.0, 0.22, 1.0 - UV.y); "
                         "float b = smoothstep(0.0, 0.40, UV.x) * smoothstep(0.0, 0.40, 1.0 - UV.x); "
                         "float f = pow(saturate(abs(dot(normalize(Cam), normalize(N))) * 1.4), 1.6); "
                         "float2 p = float2(UV.y * CA, UV.x * CL); " + HEX_LATTICE +
                         "return a * b * f * lerp(1.0, 0.12, frame);", ("UV", "Cam", "N", "CA", "CL"), -700, 0)
    C(uv, "", shape, "UV")
    C(cam, "", shape, "Cam")
    C(nrm, "", shape, "N")
    C(across, "", shape, "CA")
    C(along, "", shape, "CL")
    uv2 = E(mat, unreal.MaterialExpressionTextureCoordinate, -1100, 260)
    uv2.set_editor_property("u_tiling", 0.35)
    uv2.set_editor_property("v_tiling", 1.6)
    pan = E(mat, unreal.MaterialExpressionPanner, -900, 260)
    pan.set_editor_property("speed_x", 0.012)
    pan.set_editor_property("speed_y", 0.004)
    C(uv2, "", pan, "Coordinate")
    tex = E(mat, unreal.MaterialExpressionTextureSample, -700, 260)
    tex.set_editor_property("texture", unreal.load_asset(CLOUD))
    C(pan, "", tex, "UVs")
    uv3 = E(mat, unreal.MaterialExpressionTextureCoordinate, -1100, 520)
    time = E(mat, unreal.MaterialExpressionTime, -1100, 640)
    dust = _custom(mat, "float2 p = UV * float2(46.0, 9.0) + float2(T * 0.11, T * 0.035); float2 c = floor(p); "
                        "float2 fr = frac(p) - 0.5; float h = frac(sin(dot(c, float2(127.1, 311.7))) * 43758.5453); "
                        "float tw = 0.5 + 0.5 * sin(T * (1.0 + h * 3.0) + h * 40.0); "
                        "float mote = step(0.88, h) * saturate(1.0 - length(fr) * 5.5) * tw; "
                        "return 0.45 + 1.1 * N + mote * 4.0;", ("N", "UV", "T"), -450, 260)
    C(tex, "R", dust, "N")
    C(uv3, "", dust, "UV")
    C(time, "", dust, "T")
    col = E(mat, unreal.MaterialExpressionVectorParameter, -700, -260)
    col.set_editor_property("parameter_name", "Color")
    col.set_editor_property("default_value", unreal.LinearColor(GREEN[0], GREEN[1], GREEN[2], 1.0))
    gain = E(mat, unreal.MaterialExpressionScalarParameter, -700, -80)
    gain.set_editor_property("parameter_name", "Strength")
    gain.set_editor_property("default_value", SHAFT_STRENGTH)
    fade = E(mat, unreal.MaterialExpressionDepthFade, -450, 460)
    fade.set_editor_property("fade_distance_default", 70.0)
    prev = col
    for k, node in enumerate((gain, shape, dust, fade)):
        mul = E(mat, unreal.MaterialExpressionMultiply, -200 + k * 140, -100 + k * 60)
        C(prev, "", mul, "A")
        C(node, "", mul, "B")
        prev = mul
    mel.connect_material_property(prev, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)


def _build_patch(mat, mel):
    """Where a shaft lands: a soft hexagon of green light on the floor (flat additive card, stretched along the beam),
    with the pane's frame faintly printed in it."""
    import unreal
    E, C = mel.create_material_expression, mel.connect_material_expressions
    uv = E(mat, unreal.MaterialExpressionTextureCoordinate, -900, 0)
    # round 2: the shadow of the honeycomb frame on the floor, cells stretched along the light (CellsAcross /
    # CellsAlong per instance), inside a soft-cornered patch
    across = _scalar(mat, mel, "CellsAcross", 2.0, -900, -260)
    along = _scalar(mat, mel, "CellsAlong", 1.4, -900, -200)
    shape = _custom(mat, "float e = smoothstep(0.0, 0.2, UV.x) * smoothstep(0.0, 0.2, 1.0 - UV.x) * "
                         "smoothstep(0.0, 0.2, UV.y) * smoothstep(0.0, 0.2, 1.0 - UV.y); "
                         "float2 p = float2(UV.y * CA, UV.x * CL); " + HEX_LATTICE +
                         "return e * lerp(1.0, 0.08, frame);", ("UV", "CA", "CL"), -600, 0)
    C(uv, "", shape, "UV")
    C(across, "", shape, "CA")
    C(along, "", shape, "CL")
    col = E(mat, unreal.MaterialExpressionVectorParameter, -600, -220)
    col.set_editor_property("parameter_name", "Color")
    col.set_editor_property("default_value", unreal.LinearColor(GREEN[0], GREEN[1], GREEN[2], 1.0))
    gain = E(mat, unreal.MaterialExpressionScalarParameter, -600, -60)
    gain.set_editor_property("parameter_name", "Strength")
    gain.set_editor_property("default_value", 0.4)
    m1 = E(mat, unreal.MaterialExpressionMultiply, -300, -100)
    C(col, "", m1, "A")
    C(gain, "", m1, "B")
    m2 = E(mat, unreal.MaterialExpressionMultiply, -150, 0)
    C(m1, "", m2, "A")
    C(shape, "", m2, "B")
    mel.connect_material_property(m2, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)


def step_glass(rebuild=False):
    """The honeycomb curtains' glass slot: a slightly green glass (same surface as the kit glass, tinted)."""
    import unreal
    import gh_map_build as G
    import gh_pbr

    def build(mat):
        mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE)
        mat.set_editor_property("translucency_pass", unreal.MaterialTranslucencyPass.MTP_BEFORE_DOF)
        gh_pbr._glass_graph(mat, GLASS_GREEN[0], GLASS_GREEN[1], True)

    green = G._master("M_GH_GlassGreen", build, unreal.BlendMode.BLEND_TRANSLUCENT, True, rebuild=rebuild)
    done = []
    for name in HEX_MESHES:
        mesh = unreal.load_asset(G.KIT_HOME + "/" + name)
        if mesh is None:
            continue
        for i, sm in enumerate(mesh.get_editor_property("static_materials")):
            if str(sm.get_editor_property("material_slot_name")).startswith("M_GH_Glass") and \
                    sm.get_editor_property("material_interface") != green:
                mesh.set_material(i, green)
                unreal.EditorAssetLibrary.save_asset(mesh.get_path_name(), False)
                done.append(name)
    G.log("shafts: green glass on %s" % (done or "nothing new"))
    return done


def _card(label, folder, material, centre, rotation, sx, sy, sort):
    import unreal
    import gh_map_build as G
    # From the mesh asset, never by class (a -nullrhi editor divides by zero in the class fallback), and the
    # NoCollision profile, not only the flag: a Plane keeps BlockAll on load otherwise (SK_Domruine's invisible walls).
    actor = G.actors_sub().spawn_actor_from_object(unreal.load_asset("/Engine/BasicShapes/Plane"), centre, rotation)
    comp = actor.static_mesh_component
    comp.set_material(0, material)
    comp.set_mobility(unreal.ComponentMobility.STATIC)
    comp.set_collision_profile_name("NoCollision")
    try:
        comp.set_editor_property("use_default_collision", False)
    except Exception:  # noqa: BLE001
        pass
    comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    comp.set_editor_property("can_ever_affect_navigation", False)
    comp.set_editor_property("cast_shadow", False)
    comp.set_editor_property("receives_decals", False)
    comp.set_editor_property("translucency_sort_priority", sort)
    actor.set_actor_scale3d(unreal.Vector(sx, sy, 1.0))
    actor.set_actor_label(PREFIX + label)
    actor.set_folder_path(G.FOLDER + "Atmosphere/" + folder)
    return actor


def _mi(name, parent, home, scalars):
    import unreal
    mel = unreal.MaterialEditingLibrary
    path = home + "/" + name
    mi = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if mi is None:
        mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, home, unreal.MaterialInstanceConstant,
                                                                    unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, unreal.load_asset(parent))
    for key, value in scalars.items():
        mel.set_material_instance_scalar_parameter_value(mi, key, float(value))
    mel.update_material_instance(mi)
    unreal.EditorAssetLibrary.save_loaded_asset(mi, False)
    return mi


def _pool(label, x, y, z, size=1.0):
    import unreal
    import gh_map_build as G
    light = G.actors_sub().spawn_actor_from_class(unreal.PointLight, unreal.Vector(x, y, z), unreal.Rotator(0.0, 0.0, 0.0))
    light.set_actor_label(PREFIX + label)
    light.set_folder_path(G.FOLDER + "Atmosphere/ShaftPools")
    light.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    comp = light.light_component
    comp.set_editor_property("intensity_units", unreal.LightUnits.UNITLESS)
    comp.set_intensity(POOL["intensity"] * (0.8 + 0.2 * size))
    comp.set_attenuation_radius(POOL["radius"] * (0.6 + 0.3 * size))
    comp.set_light_color(unreal.LinearColor(GREEN[0], GREEN[1], GREEN[2], 1.0))
    comp.set_cast_shadows(False)
    comp.set_editor_property("use_inverse_squared_falloff", False)
    comp.set_editor_property("light_falloff_exponent", 2.4)
    comp.set_editor_property("affect_translucent_lighting", False)
    comp.set_editor_property("indirect_lighting_intensity", 0.0)
    comp.set_editor_property("volumetric_scattering_intensity", 0.0)
    comp.set_editor_property("specular_scale", 0.3)
    comp.set_editor_property("can_ever_affect_navigation", False)
    return light


def step_shafts(rebuild_materials=False, replan=False):
    """Clear the GH_Shaft_ actors and place the planned shafts: two crossed additive cards per beam (one as wide as the
    pane, one as tall as it), a green hexagon patch where a beam meets the floor, a pool light under every second
    one. Nothing here collides or touches the navmesh. Saves nothing: save the map package afterwards."""
    import unreal
    import gh_map_build as G
    G.W.require_map()
    data = plan(write=True, verbose=False) if replan else json.load(open(PLAN))     # editor python has no shapely: run `python gh_shafts.py` first
    removed = G.W.clear_prefix(PREFIX)
    step_glass(False)                     # the glass is rebuilt only through step_glass(True)
    home = G.DATA.rstrip("/")
    _unlit(home + "/M_GH_Shaft", unreal.BlendMode.BLEND_ADDITIVE, _build_shaft, rebuild_materials)
    _unlit(home + "/M_GH_ShaftPatch", unreal.BlendMode.BLEND_ADDITIVE, _build_patch, rebuild_materials)
    pools = 0
    stretch = 1.0 / max(0.35, math.sin(math.radians(data["beam"]["elevation"])))
    for k, sh in enumerate(data["shafts"]):
        g, f = unreal.Vector(*sh["g"]), unreal.Vector(*sh["f"])
        length = (f - g).length()
        beam = (f - g) / length
        across = unreal.Vector(-beam.y, beam.x, 0.0).normal()
        rot = unreal.MathLibrary.make_rot_from_xy(beam, across)
        rot_b = unreal.MathLibrary.make_rot_from_xy(beam, beam.cross(across))
        centre = g + beam * (length * 0.5)
        cells = sh.get("cells_across", sh["w"] / HEX_CELL_CM)
        # cells along the beam: the frame's cross-section repeats down the shaft, drawn as long hexagons
        shaft = _mi("MI_GH_Shaft_%02d" % k, home + "/M_GH_Shaft", home,
                    {"CellsAcross": cells * 1.1, "CellsAlong": length / (HEX_CELL_CM * stretch * 2.2)})
        _card("%02d_a" % k, "Shafts", shaft, centre, rot, length / 100.0, sh["w"] * 1.1 / 100.0, 5)
        _card("%02d_b" % k, "Shafts", shaft, centre, rot_b, length / 100.0, sh["h"] * 0.6 / 100.0, 5)
        if sh["floor"]:
            # the patch: the panes' light on the floor, stretched along the light by 1 / sin(elevation), with the
            # honeycomb frame's shadow in it
            flat = unreal.Vector(beam.x, beam.y, 0.0).normal()
            yaw = math.degrees(math.atan2(flat.y, flat.x))
            plen, pwid = sh["h"] * stretch * 1.15, sh["w"] * 1.15
            patch = _mi("MI_GH_ShaftPatch_%02d" % k, home + "/M_GH_ShaftPatch", home,
                        {"CellsAcross": pwid / HEX_CELL_CM, "CellsAlong": plen / (HEX_CELL_CM * stretch)})
            _card("%02d_patch" % k, "ShaftPatches", patch, unreal.Vector(f.x, f.y, f.z + 4.0),
                  unreal.Rotator(0.0, 0.0, yaw), plen / 100.0, pwid / 100.0, 4)
            if sh["pool"]:
                _pool("Pool_%02d" % k, f.x, f.y, f.z + 220.0, sh.get("size", 1.0))
                pools += 1
    G.log("shafts: removed %d, shafts %d, pools %d (dropped %s)" % (removed, len(data["shafts"]), pools, data["dropped"]))
    return len(data["shafts"])


def check_actors():
    """FAIL on any GH_Shaft_ card that can block a unit, a trace or the navmesh."""
    import unreal
    import gh_map_build as G
    bad, n = [], 0
    for actor in G.W.all_actors():
        if not actor.get_actor_label().startswith(PREFIX) or not isinstance(actor, unreal.StaticMeshActor):
            continue
        n += 1
        comp = actor.static_mesh_component
        if comp.get_collision_enabled() != unreal.CollisionEnabled.NO_COLLISION or \
                str(comp.get_collision_profile_name()) != "NoCollision" or comp.get_editor_property("can_ever_affect_navigation"):
            bad.append(actor.get_actor_label())
    G.log("shaft blockers: %d cards, %d bad %s -> %s" % (n, len(bad), bad[:5], "FAIL" if bad else "PASS"))
    return not bad


if __name__ == "__main__":
    plan()
