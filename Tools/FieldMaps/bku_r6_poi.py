"""Field_BerlinKanal POIs that replace small ruin clusters (owner goal item 4, rounds 5-6) -> r6/poi_<tag>.json.

    python bku_r6_poi.py r5        # Funkstelle (blk_38, beside the radio post) + Hochbunker (blk_1)
    python bku_r6_poi.py r6        # Tanklager (blk_16) + Werkhof with chimney and water tower (blk_56)

Each POI: the block whose ruins / skirts / heaps / trees are cleared (bku_r6.apply_pois(tag, "remove")), flat terrain
pads under its buildings (bku_r6_features reads every poi_*.json: pad z = median of the baseline ground in the pad,
blended out over `blend` cm), and the actors (bku_r6.apply_pois(tag, "place"), after the terrain is reimported):
z_mode "pad" = on the pad's z, "ground" = current raster, plus dz; align = slope-seat radius (bku_r6.seat_on_slope).
"""
import json
import math
import sys

import numpy as np

import bku_r6_gen as G

ENV = "/Game/RTS_Survival/Blueprints/Environment/"
BERLIN = ENV + "Berlin/"
HEAP = BERLIN + "RuinKit/Cover/BP_BerlinCoverHeap_"
COVER = BERLIN + "RuinKit/Cover/BP_BerlinCover_"
SAND = ENV + "DestructableEnvActor/NaturalCover/SandBagWalls/BP_Cover_RusSandbags_"
TREE = ENV + "DestructableEnvActor/BP_Scorch_Dest_Dead"
POSTAPO = ENV + "DestructableEnvActor/PostApo/BP_Dest_PostApo_"
STEEL = ENV + "DestructableEnvActor/Industrial/SteelTowers/BP_Dest_SteelTower_"
RELAY = BERLIN + "LeitturmRelay/"
RUIN = BERLIN + "RuinKit/Blueprints/BP_BerlinRuin_"
DEC = "/Game/RTS_Survival/Materials/Decals/"
TRACKS = [DEC + "DirtTracks/MI_Decal_Dirt_Tracks_0%d" % k for k in (1, 2, 3)]
CRACK = [DEC + "Concrete/MI_RTS_Decal_Crack%d" % k for k in (1, 4, 6)]
DEBRIS = [DEC + "Concrete/MI_RTS_Decal_Concrete_Debris_0%d" % k for k in (1, 2, 3, 5)]
RUBD = BERLIN + "RubbleDecals/MI_BerlinRubbleDecal_"


class Poi:
    def __init__(self, name, block):
        self.name, self.block = name, block
        self.pads, self.items, self.decals, self.clear_decals = [], [], [], []

    def pad(self, x, y, hx, hy, yaw=0.0, blend=400.0, same_as=None):
        self.pads.append({"x": x, "y": y, "hx": hx, "hy": hy, "yaw": yaw, "blend": blend, "poi": self.name,
                          "same_as": same_as})
        return len(self.pads) - 1

    def add(self, label, x, y, yaw, bp=None, mesh=None, s=1.0, z_mode="ground", pad=None, dz=0.0, align=0.0,
            kind="prop"):
        self.items.append({"label": "BKU_R6_POI_%s_%s" % (self.name, label), "bp": bp, "mesh": mesh,
                           "x": round(float(x), 1), "y": round(float(y), 1), "yaw": round(float(yaw) % 360.0, 2),
                           "s": s, "z_mode": z_mode, "pad": pad, "dz": dz, "align": align, "kind": kind,
                           "folder": "R6/POI/" + self.name})


    def decal(self, kind, mat, x, y, half, yaw, color=None, sort=2):
        e = {"mat": mat, "x": round(float(x), 1), "y": round(float(y), 1), "yaw": round(float(yaw) % 360.0, 2),
             "half": round(float(half), 1), "depth": 170.0, "sort": sort, "kind": kind}
        if color is not None:
            e["color"] = color
        self.decals.append(e)

    def track(self, a, b, half=180.0, step=320.0):
        """worn tyre tracks a -> b (lane-decal convention: yaw = heading + 90)"""
        L = math.hypot(b[0] - a[0], b[1] - a[1])
        hd = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
        n = max(1, int(L / step))
        for k in range(n + 1):
            f = k / n
            self.decal("tracks", TRACKS[k % 3], a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f, half, hd + 90.0)


def rot(dx, dy, yaw):
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    return dx * c - dy * s, dx * s + dy * c


def funkstelle():
    """the repaired Leitturm relay bunker as a field signals post (Funkstelle) beside the radio outpost, a guyed lattice
    mast at its east end and a phone-pole line west across the street to the Funkbude."""
    p = Poi("Funkstelle", "blk_38")
    cx, cy, yaw = 14600.0, -2450.0, 90.0
    # relay design frame (metres, Blender) -> Unreal local -> world (berlin poi/leitturm_relay_place.py)
    def design(dx, dy):
        lx, ly = (dx - 0.215) * 100.0, -(dy - 1.295) * 100.0
        ox, oy = rot(lx, ly, yaw)
        return cx + ox, cy + oy
    # pad over the bunker footprint (local X -7.3..5.6 m, local Y -4.4..12.8 m) -> its world centre + extents
    lxc, lyc = (-7.34 + 5.57) / 2.0 * 100.0, (-4.38 + 12.80) / 2.0 * 100.0
    ox, oy = rot(lxc, lyc, yaw)
    pad = p.pad(cx + ox, cy + oy, 17.2 / 2.0 * 100.0 + 220.0, 12.9 / 2.0 * 100.0 + 220.0, yaw=yaw + 90.0, blend=450.0)
    p.add("Relay", cx, cy, yaw, mesh=RELAY + "SM_Berlin_LeitturmRelay", z_mode="pad", pad=pad, dz=-5.0)
    gx, gy = design(0.4, 7.75)
    p.add("Generator", gx, gy, yaw - 90.0, mesh="/Game/IndustrialArea/Meshes/SM_Trailer_Generator", z_mode="pad", pad=pad,
          align=1.0)
    for k, (nm, mesh, (dx, dy), dyaw, s) in enumerate([
            ("CableDrum_1", "/Game/Hangar/Meshes/SM_cable_spool_b", (-3.2, 8.0), 15.0, 0.8),
            ("CableDrum_2", "/Game/Hangar/Meshes/SM_cable_spool_b", (-4.0, 9.3), -20.0, 0.7),
            ("FuelDrum_1", "/Game/MillitaryBase/Meshes/SM_Barrel_Gasoline", (3.5, 7.4), 0.0, 0.85),
            ("FuelDrum_2", "/Game/MillitaryBase/Meshes/SM_Barrel_Gasoline", (4.0, 8.3), 40.0, 0.85),
            ("FuelDrum_3", "/Game/MillitaryBase/Meshes/SM_Barrel_Gasoline", (3.4, 9.0), 80.0, 0.85)]):
        x, y = design(dx, dy)
        p.add(nm, x, y, yaw + dyaw, mesh=mesh, s=s, z_mode="pad", pad=pad, align=1.0)
    # the relay's own phone pole (its roof wire ends at the insulators: pivot at the bunker z)
    px, py = design(-6.9, -10.2)
    p.add("PhonePole_0", px, py, yaw - 30.0, mesh=RELAY + "SM_LTR_PhonePole", z_mode="pad", pad=pad)
    # pole line to the Funkbude of the radio outpost (9500, -2600)
    tx, ty = 10150.0, -2950.0
    n = 3
    line_yaw = math.degrees(math.atan2(ty - py, tx - px))
    for k in range(1, n + 1):
        f = k / float(n)
        p.add("PhonePole_%d" % k, px + (tx - px) * f, py + (ty - py) * f, line_yaw + 90.0,
              mesh=RELAY + "SM_LTR_PhonePole", z_mode="ground", dz=-25.0)
    # guyed lattice mast east of the bunker
    # SM_steel_tower_007 is a shelled mast: its fallen bracing lies flat on the ground over local x -16..9 m,
    # y -14..7 m, so the pad covers all of it and the yaw lays that debris north, away from the bunker
    mx, my, myaw = 15850.0, -2050.0, 140.0
    ox, oy = rot(-375.0, -350.0, myaw)
    mpad = p.pad(mx + ox, my + oy, 1350.0, 1150.0, yaw=myaw, blend=450.0, same_as=pad)
    p.add("Mast", mx, my, myaw, bp=STEEL + "007", z_mode="pad", pad=mpad, dz=-5.0)
    # sandbag cover: an arc facing the east street, a corner at the north-west
    p.add("Sandbags_E", 15950.0, -3150.0, 90.0, bp=SAND + "LongArc", align=350.0)
    p.add("Sandbags_NW", 13250.0, -1600.0, 225.0, bp=SAND + "Cornered", align=300.0)
    p.add("Heap_0", 13150.0, -3250.0, 40.0, bp=HEAP + "Brick", align=340.0)
    p.add("Heap_1", 16000.0, -1500.0, 200.0, bp=HEAP + "Concrete_A", s=0.85, align=340.0)
    return p


def hochbunker():
    """a Berlin Hochbunker (the shelled Zoo radio bunker mesh) standing alone in its cleared block, rubble slid off
    its walls, a fallen chimney and two dead trees from the gardens that were there."""
    p = Poi("Hochbunker", "blk_1")
    cx, cy, yaw = -31900.0, -16800.0, 8.0
    pad = p.pad(cx, cy, 649.0 + 250.0, 751.0 + 250.0, yaw=yaw, blend=500.0)
    p.add("Bunker", cx, cy, yaw, mesh=BERLIN + "ZooRadioBunker/SM_Berlin_ZooRadioBunker", z_mode="pad", pad=pad,
          dz=-10.0)
    for k, (dx, dy, kind, yw, s) in enumerate([(900, -700, "Collapse_L", 30, 0.9), (-950, 650, "Collapse_S", 160, 1.0),
                                               (-850, -900, "Brick", 75, 1.0), (1150, 600, "Concrete_B", 300, 0.9)]):
        ox, oy = rot(dx, dy, yaw)
        p.add("Heap_%d" % k, cx + ox, cy + oy, yw, bp=HEAP + kind, s=s,
              align=700.0 * s if kind == "Collapse_L" else (540.0 * s if kind == "Collapse_S" else 340.0))
    ox, oy = rot(-1150, -250, yaw)
    p.add("FallenChimney", cx + ox, cy + oy, yaw + 70.0, bp=COVER + "05_FallenChimney", align=250.0)
    for k, (dx, dy) in enumerate([(1250, -1000), (-1200, 1050)]):
        ox, oy = rot(dx, dy, yaw)
        p.add("DeadTree_%d" % k, cx + ox, cy + oy, 40.0 + 110.0 * k, bp=TREE + "Tree", s=1.05, kind="tree")
    ox, oy = rot(150, 1150, yaw)
    p.add("Sandbags", cx + ox, cy + oy, yaw, bp=SAND + "LongArc", align=350.0)
    return p


FENCE = ENV + "DestructableEnvActor/Military/ConcreteWall/BP_Dest_PostApo_ConcreteFence"
INDUSTRIAL = ENV + "DestructableEnvActor/Industrial/BP_Industrial_Dest_"


def fence_run(p, name, a, b, gate_at=None, missing=(), rng=None):
    """concrete fence a -> b of ConcreteFenceLong panels (10.2 m along local Y) stretched to whole panels; `gate_at`
    = panel index replaced by a gate panel, `missing` = shot-out panel indices."""
    a, b = np.asarray(a, float), np.asarray(b, float)
    L = float(np.linalg.norm(b - a))
    n = max(1, int(round(L / 1020.0)))
    t = (b - a) / L
    yaw = math.degrees(math.atan2(t[1], t[0])) - 90.0          # local +Y along the run
    for k in range(n):
        if k in missing:
            continue
        c = a + t * (L / n) * (k + 0.5)
        if k == gate_at:
            p.add("%s_Gate" % name, c[0], c[1], yaw, bp=FENCE + "Gate", align=1.0)
            continue
        p.add("%s_%d" % (name, k), c[0], c[1], yaw, bp=FENCE + "Long", s=1.0, align=1.0)
        p.items[-1]["sy"] = round((L / n) / 1020.0, 3)


def tanklager():
    """fenced fuel depot: two big tanks, a barrel rack and a small tank, a container; the fence has a gate to the street
    and two panels shot out."""
    p = Poi("Tanklager", "blk_16")
    x0, x1, y0, y1 = -21729.0, -18871.0, -17942.0, -15658.0
    p.pad((x0 + x1) / 2.0, (y0 + y1) / 2.0, (x1 - x0) / 2.0 + 120.0, (y1 - y0) / 2.0 + 120.0, blend=450.0)
    fence_run(p, "FenceS", (x0, y0), (x1, y0), missing=(1,))
    fence_run(p, "FenceN", (x1, y1), (x0, y1), gate_at=1)
    fence_run(p, "FenceW", (x0, y1), (x0, y0))
    fence_run(p, "FenceE", (x1, y0), (x1, y1), missing=(0,))
    # two pairs of upright oil tanks (the PostApo silo reads as an open-top hopper from the game camera)
    for k, (x, y) in enumerate([(-21200.0, -16450.0), (-20650.0, -16450.0), (-19750.0, -16450.0), (-19200.0, -16450.0)]):
        p.add("Tank_%d" % k, x, y, 90.0 + 180.0 * (k % 2), bp=INDUSTRIAL + "OilTank2", s=1.3, z_mode="pad", pad=0,
              dz=-5.0)
    p.add("BarrelRack", -21050.0, -17450.0, 90.0, bp=INDUSTRIAL + "OilTankBarrels1", align=1.0)
    p.add("SmallTank", -19250.0, -17420.0, 90.0, bp=INDUSTRIAL + "OilTank2", align=1.0)
    p.add("Container", -20150.0, -17520.0, 4.0, bp=POSTAPO + "Container", align=1.0)
    p.add("Heap_0", -18500.0, -15200.0, 40.0, bp=HEAP + "Concrete_A", s=0.9, align=1.0)
    p.add("Heap_1", -22200.0, -18350.0, 210.0, bp=HEAP + "Brick", align=1.0)
    # a fuel yard, not a house plot: its old house rubble decals go, tracks from the gate, spilt fuel / soot under the
    # tanks and the barrel rack, cracked concrete
    p.clear_decals = [x0, x1, y0, y1]
    p.track((-20300.0, -15500.0), (-20300.0, -17200.0))
    p.track((-20300.0, -16900.0), (-21000.0, -17350.0))
    p.track((-20300.0, -16900.0), (-19350.0, -17300.0))
    for k, (x, y, h) in enumerate([(-20925.0, -16450.0, 420.0), (-19475.0, -16450.0, 400.0), (-21050.0, -17450.0, 260.0),
                                   (-19250.0, -17420.0, 220.0)]):
        p.decal("oil", RUBD + "09_AshSoot", x + 60.0, y - 40.0, h, 37.0 * k, color=[1.0, 0.35, 1.0, 0.9], sort=3)
    for k, (x, y) in enumerate([(-21300.0, -16000.0), (-19900.0, -17700.0), (-19100.0, -15950.0), (-20700.0, -17000.0)]):
        p.decal("crack", CRACK[k % 3], x, y, 300.0, 50.0 * k + 10.0)
    for k, (x, y) in enumerate([(-21500.0, -17700.0), (-19050.0, -16800.0)]):
        p.decal("debris", DEBRIS[k], x, y, 220.0, 70.0 * k)
    return p


def werkhof():
    """a works yard: the stump of a tall brick factory chimney, a water tower on legs, the shell of the machine hall
    (ruin-kit wall core + firewall) with a machine block inside, rubble."""
    p = Poi("Werkhof", "blk_56")
    p.pad(31900.0, 12000.0, 1500.0, 1120.0, blend=450.0)
    p.add("Chimney", 32900.0, 12650.0, 20.0, bp=POSTAPO + "DestroyedChimney", z_mode="pad", pad=0, dz=-20.0)
    p.add("WaterTower", 30850.0, 11300.0, 15.0, bp=POSTAPO + "WaterTower", z_mode="pad", pad=0, dz=-5.0)
    p.add("Hall", 31450.0, 12450.0, 90.0, bp=RUIN + "B7_WallCore", z_mode="pad", pad=0, dz=-10.0)
    p.add("HallFirewall", 32400.0, 11500.0, 0.0, bp=RUIN + "B4_Firewall", z_mode="pad", pad=0, dz=-10.0)
    p.add("Machine", 31500.0, 12350.0, 180.0, bp=POSTAPO + "Engine", align=1.0)
    p.add("Heap_0", 32150.0, 11950.0, 120.0, bp=HEAP + "Collapse_L", s=0.85, align=1.0)
    p.add("Heap_1", 33150.0, 11400.0, 300.0, bp=HEAP + "Brick", align=1.0)
    p.add("Heap_2", 30650.0, 12900.0, 15.0, bp=HEAP + "Concrete_B", s=0.9, align=1.0)
    p.add("Container", 30700.0, 12200.0, 88.0, bp=POSTAPO + "Container", align=1.0)
    fence_run(p, "FenceS", (30388.0, 10886.0), (33412.0, 10886.0), gate_at=2, missing=(0,))
    # soot round the chimney stump, scrap by the machine, tracks in from the gate
    p.decal("soot", RUBD + "09_AshSoot", 32900.0, 12650.0, 420.0, 20.0, color=[1.0, 0.45, 0.0, 0.9], sort=3)
    p.decal("scrap", RUBD + "13_SteelScrap", 31550.0, 12250.0, 260.0, 75.0, sort=3)
    p.decal("scrap", RUBD + "13_SteelScrap", 30800.0, 11450.0, 220.0, 160.0, sort=3)
    gx = 30388.0 + (33412.0 - 30388.0) / 3.0 * 2.5
    p.track((gx, 10700.0), (gx, 11500.0))
    p.track((gx, 11500.0), (31200.0, 11900.0))
    return p


SETS = {"r5": [funkstelle, hochbunker], "r6": [tanklager, werkhof]}


def main():
    tag = sys.argv[1]
    L = json.load(open(G.TERRAIN + "BKU_layout.json"))
    regs = {r["id"]: r for r in L["regions"]}
    out = {"tag": tag, "pois": []}
    for fn in SETS[tag]:
        p = fn()
        out["pois"].append({"name": p.name, "block": p.block, "block_points": regs[p.block]["points"],
                            "pads": p.pads, "items": p.items, "decals": p.decals, "clear_decals": p.clear_decals})
        print(p.name, p.block, "pads", len(p.pads), "items", len(p.items))
    json.dump(out, open(G.R6 + "poi_%s.json" % tag, "w"), indent=1)


if __name__ == "__main__":
    main()
