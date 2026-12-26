"""Game camera pictures of the escarpment on Ger_Warschau (scalability 3); the map is never saved. Request of esc_shots.sh.
One job of at most 8 minutes: the views stand in order of importance, and no new one begins later than 6.5 minutes after the editor started.
Result: Saved/Warsaw/escarpment/pics2/<name>.png"""
import os
import sys
import time

import unreal

R = "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/"
WORK = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/escarpment/"
for p in ("terrain", "escarpment"):
    if R + p not in sys.path:
        sys.path.insert(0, R + p)
sys.dont_write_bytecode = True
import warsaw_common as pc  # noqa: E402
import warsaw_shots as shots  # noqa: E402
import esc_line as E  # noqa: E402

# counted from the ready editor, about 25 s after its start; not from the lock log, because a job may wait inside its slot for an import window
END = os.path.getmtime("D:/UE5Projects/RTS_Survival/Saved/Warsaw/cmd/escarpment-pics/server_ready.txt") + 365
mid = lambda x: (x, (E.top_y(x) + E.foot_y(x)) / 2)
# the critic's views first, from terrain's own list. Then own ones: name, x, y, pitch down, yaw (-90 looks west, up the slope, like the opening camera)
VIEWS = [("t" + v[0], *v[1:]) for v in shots.VIEWS if v[0].startswith(("09_", "13_", "17_", "44_", "03_", "40_", "43_"))]
VIEWS += [("08_mostowa", 12500, -6300, 52, -90), ("10_ksiazeca", -22000, -3500, 52, -90), ("03_karowa", -6700, -6900, 52, -90),
          ("02_stair_south", *mid(-10300), 55, -90), ("04_stair_mid", *mid(-1500), 55, -90), ("07_stair_north", *mid(8200), 55, -90),
          ("20_church", 2500, 23600, 50, -90), ("23_zoo", 24200, 10800, 58, -90), ("22_goods", -21000, 31800, 55, -90), ("21_station", -15300, 29000, 52, 180),
          ("40_city_south", *mid(-16500), 52, 90), ("41_city_north", *mid(18500), 52, 90), ("01_wall_south", *mid(-16500), 55, -90), ("09_wall_north", *mid(18500), 55, -90)]
LIT = [("31_palm_lit", -23700, -35800, 50, -60)]


PALM = [("50_palm_dark", None, None), ("51_palm_now", 160.0, (255, 222, 168)), ("52_palm_090", 90.0, (255, 190, 118)), ("53_palm_120", 120.0, (255, 190, 118))]
if os.path.exists(WORK + "shots_second"):                                # second look, 12:15: one weaker lamp, and stone that is really 10 % darker
    PALM = [("54_palm_060", 60.0, (255, 190, 118))]


STONE = [("60_stone_now", 1.0), ("61_stone_080", 0.80), ("62_stone_065", 0.65)]    # name, factor on the dust colour, dust amount (0.5 when left out)
if os.path.exists(WORK + "shots_second"):
    STONE = [("65_stone_now", 1.0), ("66_stone_030", 0.30), ("67_stone_a80_040", 0.40, 0.80)]


def stone(factor, amount=0.5):
    """Dust colour of the parapet stone, in memory only: this editor saves nothing."""
    mi = unreal.load_asset("/Game/RTS_Survival/Blueprints/Environment/Warsaw/Escarpment/Materials/MI_WAR_Esc_Stone")
    unreal.MaterialEditingLibrary.set_material_instance_vector_parameter_value(mi, "DustColor", unreal.LinearColor(0.30 * factor, 0.26 * factor, 0.19 * factor, 1.0))
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi, "DustAmount", amount)
    unreal.MaterialEditingLibrary.update_material_instance(mi)
    print("stone dust times", factor, "amount", amount)


def palm(candela, colour):
    """Shows or hides the lamps by their tag. Not by set_warsaw_state: the house collects its lamps only when a game starts, so in the editor that call shows nothing.
    Strength and colour change in memory only."""
    lit = 0
    for a in pc.all_actors():
        if a.actor_has_tag("WAR_PalmHouse"):
            for c in a.get_components_by_class(unreal.SceneComponent):
                if c.component_has_tag("WarsawLit"):
                    c.set_visibility(candela is not None)
                    lit += 1
                    if candela and isinstance(c, unreal.PointLightComponent):
                        c.set_intensity(candela)
                        c.set_light_color(unreal.LinearColor(*[(v / 255.0) ** 2.2 for v in colour], 1.0))
    print("palm house: %d lit parts, candela %s" % (lit, candela))
    return lit


def name_decals():
    """Decals seen in the wide palm house picture, with the pixel (1600 x 900, 90 degrees) where they lie: for the question of the black slabs."""
    import math
    p, w, arm = math.radians(-50), math.radians(-60), 5200.0
    f = (math.cos(p) * math.cos(w), math.cos(p) * math.sin(w), math.sin(p))
    r = (-math.sin(w), math.cos(w), 0.0)
    u = (-math.sin(p) * math.cos(w), -math.sin(p) * math.sin(w), math.cos(p))
    g = (-23700.0, -35800.0, pc.ground_z(-23700, -35800))
    eye = [g[i] - arm * f[i] for i in range(3)]
    for a in pc.all_actors():
        for c in a.get_components_by_class(unreal.DecalComponent):
            l = c.get_world_location()
            d = [v - e for v, e in zip((l.x, l.y, l.z), eye)]
            z = sum(q * k for q, k in zip(d, f))
            if z > 100:
                x, y = 800 + 800 * sum(q * k for q, k in zip(d, r)) / z, 450 - 800 * sum(q * k for q, k in zip(d, u)) / z
                if 1100 < x < 1800 and -100 < y < 1100:
                    m = c.get_decal_material()
                    print("DECAL pixel %d,%d at %d,%d %s %s" % (x, y, l.x, l.y, a.get_actor_label(), m.get_name() if m else None))


def run():
    pc.load_layout()
    pc.open_map()
    if os.path.exists(WORK + "shots_second"):
        try:
            name_decals()
        except Exception as problem:                                       # the pictures matter more
            print("DECAL list failed", problem)
    unreal.SystemLibrary.execute_console_command(pc.world(), "scalability 3")
    pc.WORK = WORK
    shots.SPECIAL = [v for v in shots.SPECIAL if v[0].startswith("20_")]
    shots.ZOOM_VIEWS = []
    only_palm = os.path.exists(WORK + "shots_palm_only")            # made by the caller: three minutes for the palm house alone
    jobs = [(None, None, VIEWS)] if not only_palm else []
    jobs += [(c, k, [(n, -23700, -35800, 50, -60)]) for n, c, k in PALM if only_palm or n.startswith("51")]
    if only_palm:
        shots.SPECIAL = []
        for n, *dust in STONE:                                   # the pale parapets in three strengths, two ramps and a stair
            jobs.append(("stone", dust, [(n + "_ksiazeca", -22000, -3500, 52, -90), (n + "_mostowa", 12500, -6300, 52, -90), (n + "_stair", *mid(-1500), 55, -90)]))
    steps = {"i": 0, "now": None}

    def tick():
        if time.time() > END:
            print("time is up, pictures so far:", sorted(f for f in os.listdir(WORK + "pics2") if os.path.getmtime(WORK + "pics2/" + f) > END - 365))
            return True
        if steps["now"] is None:
            if steps["i"] >= len(jobs):
                return True
            candela, colour, shots.VIEWS = jobs[steps["i"]]
            if candela == "stone":
                stone(*colour)
                shots.ZOOM_VIEWS = []
            else:
                palm(candela, colour)
                if only_palm:                                # the zoom players use most (arm 30 m) and the widest one
                    shots.ZOOMS, shots.ZOOM_VIEWS, shots.VIEWS = (("usual", 3000.0), ("wide", 5200.0)), shots.VIEWS, []
            steps["now"] = shots.start("pics2", warm=200 if steps["i"] == 0 else 60)
            shots.SPECIAL = []
        if steps["now"]():
            steps["now"], steps["i"] = None, steps["i"] + 1
        return False
    return tick


_defer = run()
