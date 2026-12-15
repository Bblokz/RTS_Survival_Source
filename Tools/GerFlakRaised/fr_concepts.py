"""Raised German Flak 37 pit concepts (2026-12-15): SM_GerPit_Flak with its sandbags on 1 m of German concrete.

The field trench kit is dug at ground level (floor z 3, sandbag rim 128), so every design keeps a way down at the rear and
moves TrenchPort_Rear (old (-558, 0, 0), yaw 180) out to the foot of it, still at z 0: the trench and the pit's
SM_GerPit_Flak_TrenchNeck_Rear join there as before. Each scene shows the neck and two trench pieces on that port.

Reuses the Pak concept machinery (../GerPakRaised/pr_concepts.py) and writes scenes FL_* next to the Pak scenes, so
../GerPakRaised/pr_render.py renders them (PR_ONLY=FL_A,FL_B,FL_C,FL_D).
Run: D:/Blender/BlenderSoftware/5/Blender5.0.exe -b --factory-startup -P fr_concepts.py -- [FL_A,FL_B]
"""
import json
import math
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "GerPakRaised"))
import pr_concepts as pc  # noqa: E402

G = pc.G
FLAK_PIT = G + "Meshes/SM_GerPit_Flak"
FLAK = G + "Turrets/RTS_BP_EmbTurret_GerPit_Flak37"
NECK = G + "Meshes/SM_GerPit_Flak_TrenchNeck_Rear"
TRENCH = pc.TRENCH
H = 100.0              # the plinth: 1 m of concrete
PIT_TOP_GAP = 3.0      # plinth top this far under the pit floor (a cap at the floor height covers it)
BURY = -30.0
PIT_R = 575.0          # SM_GerPit_Flak reaches x -568..498, y +-524
STEP_RISE = 20.0
STEP_RUN = 32.0


def flak():
    pc.SCENE["statics"].append({"mesh": FLAK_PIT, "loc": [0, 0, H], "rot": [0, 0, 0]})
    pc.SCENE["bps"].append({"bp": FLAK, "loc": [0, 0, H + 4], "rot": [0, 0, 0]})
    pc.SCENE["deck_z"] = H


def trench_on_port(port_x):
    """What the player's trench looks like on the moved rear port: the pit's neck and two kit straights out the back."""
    pc.SCENE["port"] = [port_x, 0, 0]
    pc.SCENE["statics"].append({"mesh": NECK, "loc": [port_x, 0, 0], "rot": [0, 0, 0]})
    for i in range(2):
        pc.SCENE["statics"].append({"mesh": TRENCH, "loc": [port_x - 500 * i, 0, 0], "rot": [0, 180, 0]})


def conc_steps(x_face, x_foot, y0, y1, z_top, cheeks=True):
    """Concrete steps from the plinth face (x_face, z_top) down to the ground at x_foot (x_foot < x_face)."""
    n = max(2, int(round(z_top / STEP_RISE)))
    run = (x_face - x_foot) / (n - 1)
    with pc.island():
        for i in range(n - 1):
            pc.box((x_face - run * (i + 1), y0, BURY), (x_face, y1, z_top - STEP_RISE * (i + 1)), "conc")
    if cheeks:
        with pc.island():
            for ya, yb in ((y0 - 30, y0), (y1, y1 + 30)):
                pc.poly([(x_foot, ya), (x_face, ya), (x_face, yb), (x_foot, yb)], BURY, 25, "conc",
                        pts_top=None)
                pc.poly([(x_foot + 20, ya), (x_face, ya), (x_face, yb), (x_foot + 20, yb)], 25, z_top + 25, "conc",
                        pts_top=[(x_face - 10, ya), (x_face, ya), (x_face, yb), (x_face - 10, yb)])


def wedge(x_top, x_foot, y0, y1, z_top, reg="conc"):
    """Solid concrete ramp: top face from (x_top, z_top) down to (x_foot, 0), vertical sides, buried base."""
    import bmesh
    tmp = bmesh.new()
    P = pc.P
    a = [tmp.verts.new(P(p)) for p in ((x_top, y0, z_top), (x_top, y1, z_top), (x_foot, y1, 0), (x_foot, y0, 0))]
    b = [tmp.verts.new(P(p)) for p in ((x_top, y0, BURY), (x_top, y1, BURY), (x_foot, y1, BURY), (x_foot, y0, BURY))]
    tmp.faces.new(a)
    tmp.faces.new(b[::-1])
    for i in range(4):
        tmp.faces.new((a[i], b[i], b[(i + 1) % 4], a[(i + 1) % 4]))
    pc.commit(tmp, reg)


def rear_rail(z, x0, x1, y):
    pc.rail([(x1, y), (x0, y)], z, h=95, reg="steel", post_every=120)


# ---------------------------------------------------------------- designs
def design_FL_A():
    """Rundsockel: a round 1 m concrete plinth just wider than the bag ring, chamfered lip, the pit's rear entrance
    continued by six concrete steps with cheek walls; the trench port sits at the foot of the steps."""
    top = H - PIT_TOP_GAP
    pc.prism((0, 0), PIT_R + 40, PIT_R + 25, BURY, top - 12, 32, "conc")
    pc.prism((0, 0), PIT_R + 25, PIT_R + 5, top - 12, top, 32, "conc")
    x_face = -(PIT_R + 20)
    x_foot = x_face - 190
    conc_steps(x_face, x_foot, -95, 95, top)
    flak()
    trench_on_port(x_foot)
    pc.foreground()
    pc.cameras((x_foot, 0), H)


def design_FL_B():
    """Achteck mit Rampe: an octagonal plinth with battered faces; a long concrete ramp out of the rear (gun and crates
    can be run up and down), low kerbs either side; the trench joins at the ramp's foot."""
    top = H - PIT_TOP_GAP
    oct_lo = pc.ngon((0, 0), PIT_R + 120, 8, math.pi / 8)
    oct_hi = pc.ngon((0, 0), PIT_R + 60, 8, math.pi / 8)
    pc.poly(oct_lo, BURY, top, "conc", pts_top=oct_hi)
    x_face = -(PIT_R + 40) * math.cos(math.pi / 8)
    x_foot = x_face - 380
    wedge(x_face + 10, x_foot, -110, 110, top)
    with pc.island():
        for ya, yb in ((-130, -110), (110, 130)):
            pc.poly([(x_foot, ya), (x_face, ya), (x_face, yb), (x_foot, yb)], BURY, 18, "conc",
                    pts_top=None)
    rear_rail(top, x_face, x_face - 160, -125)
    rear_rail(top, x_face, x_face - 160, 125)
    flak()
    trench_on_port(x_foot)
    pc.foreground()
    pc.cameras((x_foot, 0), H)


def design_FL_C():
    """Stufensockel: two 50 cm concrete terraces; the outer one is a walkway and fire step for riflemen round the pit.
    At the rear the terraces themselves are the stair: a third half-step brings the trench port to ground level."""
    top = H - PIT_TOP_GAP
    pc.prism((0, 0), PIT_R + 230, PIT_R + 220, BURY, 50, 32, "conc")
    pc.prism((0, 0), PIT_R + 30, PIT_R + 20, 50, top, 32, "conc")
    # half steps in the rear: 100 -> 50 is the upper terrace's face, 50 -> 0 at the outer edge
    x_upper = -(PIT_R + 20)
    pc.box((x_upper - 45, -90, 50), (x_upper, 90, 75), "conc")
    x_outer = -(PIT_R + 220)
    pc.box((x_outer - 45, -90, BURY), (x_outer + 2, 90, 25), "conc")
    flak()
    trench_on_port(x_outer - 45)
    pc.foreground()
    pc.cameras((x_outer - 45, 0), H)


def design_FL_D():
    """Kasemattensockel: a square plinth with chamfered corners and steel ammunition niches in the flanks; the trench
    runs into a concrete-lined cut in the rear face, and a short stair at the inner end climbs to the deck."""
    top = H - PIT_TOP_GAP
    hw = PIT_R + 70
    slot = 115.0
    x_cut = -hw + 260          # inner end of the cut
    # U-shaped footprint: main block + two cheeks either side of the cut
    pc.poly(pc.chamfer_rect(x_cut, hw, -hw, hw, 140), BURY, top, "conc")
    with pc.island():
        for ya, yb in ((-hw, -slot), (slot, hw)):
            pts = [(-hw, ya + (140 if ya < 0 else 0)), (x_cut + 1, ya), (x_cut + 1, yb), (-hw, yb - (140 if yb > 0 else 0))]
            pc.poly(pts, BURY, top, "conc")
    conc_steps(x_cut, x_cut - 180, -slot + 5, slot - 5, top, cheeks=False)
    # steel ammunition niches in both flanks
    with pc.island():
        for y in (-hw - 2, hw + 2):
            for x in (-150, 170):
                pc.box((x - 55, y - 3, 8), (x + 55, y + 3, 82), "steel")
    rear_rail(top, -hw, x_cut, -slot - 10)
    rear_rail(top, -hw, x_cut, slot + 10)
    flak()
    trench_on_port(-hw)
    pc.foreground()
    pc.cameras((-hw, 0), H)


DESIGNS = {
    "FL_A": ("Rundsockel_Treppe", design_FL_A),
    "FL_B": ("Achtecksockel_Rampe", design_FL_B),
    "FL_C": ("Stufensockel", design_FL_C),
    "FL_D": ("Kasemattensockel_Einschnitt", design_FL_D),
}


def main():
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    only = set(args[0].split(",")) if args and args[0] else None
    for did, (title, fn) in DESIGNS.items():
        if only and did not in only:
            continue
        pc.reset()
        pc.BM = pc.bmesh.new()
        pc.GROUPS.clear()
        pc._ISL[0] = 0
        pc.RNG.seed(sum(map(ord, did)))
        pc.SCENE.clear()
        pc.SCENE.update({"id": did, "title": title, "doc": " ".join(fn.__doc__.split()), "bps": [], "statics": []})
        fn()
        pc.export(did)
        json.dump(pc.SCENE, open(os.path.join(pc.OUT, did + ".json"), "w"), indent=1)
        print("FR_CONCEPT %s statics=%d bps=%d port=%s" % (did, len(pc.SCENE["statics"]), len(pc.SCENE["bps"]),
                                                          pc.SCENE.get("port")))


main()
