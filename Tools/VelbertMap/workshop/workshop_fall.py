"""The fall of a mill (round 7, only with WS_BIG=1): what burns in the first 60 to 80 seconds and what stays. Two effects for each mill, both in the space of the mill:
    NS_VEL_Works_Burn_<n>   tag Burning: four fires at different places and heights, sparks of the first seconds, a pale column with a lit underside. Every part burns out by itself.
    NS_VEL_Works_Dust_<n>   played with the first blow: stone and lime dust that hides the change of the model, then sinks and thins out over 8 to 12 s, along the walls and into the yard.
    NS_VEL_Works_Late_<n>   tag Destroyed: embers at the four places and thin smoke; with living's WreckFire this is also what a checkpoint shows.
Places come from fire_places.py: open to the game camera, z on the rubble there. Metres of the mill, x north, y east."""
import json
import os
import sys

import workshop_layout as L

BURN_SECONDS = 72                                                              # then the second light is out as well
PLACES = {                                                                     # the first is the big fire, and the place where a small one stays
    1: dict(big=(3.0, 8.8, .5), mid=(5.5, 12.2, 1.5), small=(-7.5, .8, .2), line=((2.6, -10.2, 1.9), (6.0, -10.6, 2.5))),          # the last: a fallen tie beam
    2: dict(big=(-4.5, 5.5, 1.9), mid=(5.2, -5.5, 1.6), small=(-4.5, -14.5, 1.9), line=((-7.9, -.35, 5.4), (-4.2, -.35, 6.3))),      # the torn edge of the tarred roof
    3: dict(big=(2.0, 11.0, .4), mid=(5.0, -13.2, .8), small=(-2.2, -6.5, 1.5), line=((-1.4, -9.5, 1.1), (5.6, -9.1, 3.9))),        # a fallen tie beam
}
KIND = {                                                                       # flames: wide, tall (cm), source, a second, how long they burn
    "big": [("Body", (250, 380), (500, 720), 190, 4.5, (62, 74), False), ("Tongues", (150, 250), (270, 440), 270, 6.0, (62, 74), True)],
    "mid": [("Body", (150, 230), (260, 400), 130, 4.5, (50, 62), False), ("Tongues", (90, 150), (150, 260), 170, 4.5, (50, 62), True)],
    "small": [("Body", (120, 180), (190, 300), 110, 5.0, (42, 54), False)],
}
LINE = dict(parts=3, wide=(95, 180), tall=(140, 270), across=50, rate=8.0)                # each part burns along its whole third of the beam: single points were a string of beads
DIM, BRIGHT = ((3.0, 1.0, .22), (4.4, 1.7, .45)), ((3.2, 1.05, .20), (4.5, 1.65, .36))        # colours on the project's flame, measured orange in the film p2
SOOT = (.150, .138, .132)                                                      # paler than the night ground (about .042): dark smoke cannot be seen there
LIT = [[(0, 4.2), (.12, 2.6), (.28, 1.35), (.45, 1), (1, .9)], [(0, 1.35), (.12, 1.1), (.28, 1.0), (.45, 1), (1, .95)], [(0, .30), (.12, .45), (.28, .8), (.45, 1), (1, 1.05)]]      # the underside in the light of the fire, moonlight above
SPARK = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/LivingCity/Atmosphere/M_WAR_ATM_Spark"
DUST = ((.128, .105, .080), (.146, .120, .092))                                  # stone and lime in moonlight: brown, a little above the ground. Each channel is drawn on its own, so a wide range gives green and red puffs
GAIN = {n: float(g) for n, g in zip((1, 2, 3), os.environ.get("WS_GAIN", "1.5,1.5,1.5").split(","))}      # how thick the dust of each mill is; film q3 compared 1, .65 and 1.5
BURST_SCALE = .45                                                              # of NS_VEL_Works_Stones: the stones of the shared explosion without its smoke, which rolled over the roofs as blue rings
BLAZE_LIGHT, GLOW = (L.FURNACE, 120, 1200), (L.FURNACE, 60, 1150)                # candela, reach; two real lights a ruin, the first goes out with the fires


def cm(p):
    return tuple(100.0 * v for v in p)


def burning(n, fx):
    """Rows for mill_like: (name, kind, place, system or light, tags)."""
    big, mid = PLACES[n]["big"], PLACES[n]["mid"]
    return dict(dust=fx + "Dust_%d" % n, stones=fx + "Stones", effects=[((*big[:2], big[2] + .2), L.LIV + "WreckFire", "Destroyed"), ((0, 0, 0), fx + "Late_%d" % n, "Destroyed"), ((0, 0, 0), fx + "Burn_%d" % n, "Burning")],
                lights=[((*big[:2], big[2] + 2.2), *GLOW, "Destroyed"), ((*mid[:2], mid[2] + 2.8), *BLAZE_LIGHT, "Burning")])


def build(W, fx):
    """fx: folder and start of the names. W: workshop_build."""
    sys.path[:0] = [W.TOOLS + "BerlinMap/atmosphere", W.TOOLS + "WarsawMap/vault"]
    import vault_fx as VF
    ab, puff = VF.ab, L.PUFF
    room = "(Min=(X=-2600,Y=-2700,Z=-200),Max=(X=3600,Y=3700,Z=4200),IsValid=True)"          # one box for all: the effects stand at the middle of the mill

    def life(e, seconds=None):
        p = e["emitter_properties"]
        state = p["EmitterState"].replace("bEnableDistanceCulling=True", "bEnableDistanceCulling=False")
        if seconds:
            i, j = state.index("LoopDuration=("), state.index("),bRecalculate")
            state = (state[:i] + "LoopDuration=" + ab.frange(*seconds) + state[j + 1:]).replace("LoopBehavior=Infinite", "LoopBehavior=Once")
            assert "LoopBehavior=Once" in state, state
        assert "bEnableDistanceCulling=False" in state, state
        p["EmitterState"], p["FixedBounds"] = state, room
        return e

    def flame(name, place, box, wide, tall, rate, seconds, colours):
        e = VF.flames(name, cm(place), box if isinstance(box, tuple) else (box, box, 20), wide, tall, rate)
        e["modules"]["InitializeParticle"]["ColorDistribution"] = ab.color_range((*colours[0], 1.0), (*colours[1], 1.0))
        return life(e, seconds)

    def at(e, place):
        e["modules"]["InitializeParticle"]["InitialPositionDistribution"] = VF.at(cm(place))
        return e

    def smoke(name, place, rate, seconds, sizes, rise, live, alpha, grow, tint, lit, lean=45):
        e = ab.layer(name, puff, rate=rate, lifetime=live, size=sizes, color_low=tuple(.9 * v for v in tint) + (1.0,), color_high=tint + (1.0,), velocity=ab.v3range((-14, -14, rise[0]), (14, 14, rise[1])),
                     box=(150, 150, 40), centre_z=0, alpha_curve=[(0, 0.0), (.07, alpha), (.3, alpha * .85), (.6, alpha * .42), (1, 0.0)], size_curve=[(0, .8), (.3, .8 + (grow - .8) * .45), (1, grow)],
                     bounds=((0, 0, 0), (1, 1, 1)), drag=.25, acceleration=((lean * .5, lean * .4, 0), (lean * .8, lean * .6, 0)), rotation_rate=(-10, 10), colour_curves=LIT if lit else None, sort=True)
        return life(at(e, place), seconds)

    def dust(name, middle, box, rate, seconds, sizes, out, rise, live, alpha, grow, sink=-9, slow=True):
        """middle, box: metres. out: speed in x and y as (low, high). slow: stays for a while before it thins out."""
        fade = ((0, 0.0), (.05, 1.0), (.2, .82), (.4, .52), (.65, .25), (1, 0.0)) if slow else ((0, 0.0), (.05, 1.0), (.25, .80), (.55, .35), (1, 0.0))
        e = ab.layer(name, puff, rate=rate, lifetime=live, size=sizes, color_low=(*DUST[0], 1.0), color_high=(*DUST[1], 1.0), velocity=ab.v3range((out[0][0], out[1][0], rise[0]), (out[0][1], out[1][1], rise[1])),
                     box=cm(box), centre_z=0, alpha_curve=[(t, min(1.0, alpha) * v) for t, v in fade], size_curve=[(0, .75), (.2, 1.15), (1, grow)],
                     bounds=((0, 0, 0), (1, 1, 1)), drag=.55, acceleration=((5, 4, sink), (16, 12, sink * .4)), rotation_rate=(-7, 7), sort=True)
        return life(at(e, middle), seconds)

    def sparks(name, place, rate, seconds, up, box):
        e = ab.layer(name, SPARK, rate=rate, lifetime=(1.3, 3.0), size=(6, 13), color_low=(6.0, 1.7, .30, 1.0), color_high=(9.0, 3.0, .60, 1.0), velocity=ab.v3range((-150, -150, up[0]), (190, 190, up[1])),
                     box=(box, box, 60), centre_z=0, alpha_curve=[(0, 1.0), (.6, 1.0), (1, 0.0)], size_curve=[(0, 1.0), (1, .4)], bounds=((0, 0, 0), (1, 1, 1)), drag=.45, rotation_rate=(0, 0))
        e["modules"]["SubUVAnimation"], e["renderer"]["SubImageSize"] = {"bModuleEnabled": "False"}, "(X=1,Y=1)"
        return life(at(e, place), seconds)

    def embers(name, place, rate, box):
        e = ab.layer(name, SPARK, rate=rate, lifetime=(3.0, 6.0), size=(5, 15), color_low=(3.2, .62, .07, 1.0), color_high=(6.5, 1.7, .24, 1.0), velocity=ab.v3range((0, 0, 0), (0, 0, 1)),
                     box=(box, box, 70), centre_z=0, alpha_curve=[(0, 0.0), (.2, 1.0), (.45, .45), (.7, 1.0), (1, 0.0)], size_curve=[(0, 1.0), (1, 1.0)], bounds=((0, 0, 0), (1, 1, 1)), rotation_rate=(0, 0))
        e["modules"]["SubUVAnimation"], e["renderer"]["SubImageSize"] = {"bModuleEnabled": "False"}, "(X=1,Y=1)"
        return life(at(e, place))

    systems = []
    for n, p in PLACES.items():
        big, mid, small, (a, b) = p["big"], p["mid"], p["small"], p["line"]
        fires = [flame(kind.title() + name, p[kind], box, wide, tall, rate, burns, BRIGHT if hot else DIM) for kind, rows in KIND.items() for name, wide, tall, box, rate, burns, hot in rows]
        for i in range(LINE["parts"]):                                           # it licks along the beam and dies from its low end
            t, along = (i + .5) / LINE["parts"], 100 * abs(b[0] - a[0]) / LINE["parts"] + 40     # all three beams lie along x
            fires.append(flame("Line%d" % i, tuple(a[q] + t * (b[q] - a[q]) for q in range(3)), (along, LINE["across"], 30), LINE["wide"], LINE["tall"], LINE["rate"], (34 + 22 * t, 40 + 22 * t), BRIGHT if i % 2 else DIM))
        up = lambda q, h: (q[0], q[1], q[2] + h)
        fires += [smoke("Column", up(big, 2.6), 6.5, (62, 74), (270, 400), (500, 680), (5.6, 8.0), .66, 2.6, SOOT, True), smoke("Wisp", up(mid, 1.6), 3.0, (48, 58), (130, 190), (260, 360), (2.6, 3.8), .42, 2.2, SOOT, True),
                  sparks("Sparks", up(big, .8), 55, (9, 9), (320, 1000), 260), sparks("SparksMid", up(mid, .6), 20, (6, 6), (250, 700), 160), sparks("SparksFew", up(big, 1.2), 5, (55, 60), (240, 620), 200)]
        late = [embers("EmbersBig", up(big, .15), 13, 330), embers("EmbersMid", up(mid, .1), 7, 230), embers("EmbersSmall", up(small, .1), 5, 190), embers("EmbersLine", tuple((a[q] + b[q]) / 2 for q in range(3)), 4, 160),
                smoke("Thin", up(big, 1.0), 4.0, None, (90, 140), (170, 240), (4.0, 6.0), .38, 2.9, (.150, .150, .160), False, 55)]
        g = GAIN[n]
        cloud = [dust("Veil", (0, 0, 4.5), (17, 36, 7), 300 * g, (.55, .55), (420, 640), ((-160, 160), (-160, 160)), (-20, 90), (2.6, 4.0), .95, 1.7, slow=False),
                 dust("Settle", (0, 0, 2.2), (22, 40, 3), 62 * g, (2.0, 2.0), (380, 620), ((-90, 90), (-90, 90)), (0, 55), (8.0, 12.0), .62, 2.0),
                 dust("Yard", (-9.5, 0, 1.0), (2, 36, 1), 44 * g, (1.6, 1.6), (300, 520), ((-330, -120), (-60, 60)), (0, 25), (8.0, 11.0), .50, 2.1),
                 dust("Back", (9.5, 0, 1.0), (2, 36, 1), 24 * g, (1.6, 1.6), (300, 480), ((90, 240), (-60, 60)), (0, 25), (7.0, 10.0), .48, 2.0)]
        for name, layers in (("Burn_%d" % n, fires), ("Late_%d" % n, late), ("Dust_%d" % n, cloud)):
            systems.append({"target": fx + name, "base": ab.FOUNTAIN.split(".")[0], "disable": ["Fountain"], "stateless": layers})
    small = [dust("Veil", (0, 0, 2.5), (6, 10, 4), 90, (.5, .5), (300, 480), ((-150, 150), (-150, 150)), (-10, 70), (2.4, 3.6), .95, 1.7, slow=False),      # chimney and goods shed
             dust("Settle", (0, 0, 1.2), (9, 13, 1.5), 22, (1.6, 1.6), (280, 460), ((-130, 130), (-130, 130)), (0, 35), (7.0, 10.0), .55, 2.0)]
    systems.append({"target": fx + "Dust_Small", "base": ab.FOUNTAIN.split(".")[0], "disable": ["Fountain"], "stateless": small})
    systems.append({"target": fx + "Stones", "base": L.BURST, "disable": ["GroundSmoke"], "spawn_scale": {"GroundDebris": .6}})
    recipe = W.V + "fall_recipe.json"
    with open(recipe, "w") as f:
        json.dump({"systems": systems}, f, indent=1)
    W.unreal.SystemLibrary.execute_console_command(None, "RTS.ImpactVfx.BuildFromRecipe " + recipe)
    kind = W.need(L.PAUSE)
    for s in systems:
        system = W.need(s["target"])
        if "Stones" not in s["target"]:
            system.set_editor_property("effect_type", kind)
        if "Late" in s["target"]:
            try:
                system.set_editor_property("warmup_time", 4.0)                      # a checkpoint shows embers and smoke that are already there
            except Exception as why:  # noqa: BLE001
                W.log("no warmup: %s" % why)
        W.save(system)
    W.log("FALL systems %d, emitters %s" % (len(systems), [len(s.get("stateless", [])) for s in systems]))
