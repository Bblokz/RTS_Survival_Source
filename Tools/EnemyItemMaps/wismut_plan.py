"""Shared plan data of the EnemyItem_WismutPlateau trench line and detail pass (2026-12-07).

Pure data, no unreal import: read by wismut_terrain_gen.py (keeps the ground level under the line, puts craters in
front of it) and by wismut_polish.py (builds the pits, trenches and garrison in the editor).
Positions are Unreal cm from the map centre, +X north, +Y east; yaw 0 looks north, 90 east.

The line lies at the foot of the Soviet plateau's south face, about 20 m out, between ramp A (main haul road) and
the woods track to ramp C. Two fire trenches, each with a gun pit pushed forward at both ends, and a mortar pit in
the dead ground between ramp A and the face.
"""
BX = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/"

# id, blueprint, x, y, yaw (the way the gun looks), trench socket
PITS = [
    ("AT_Gate", BX + "Rus53KPit/Rus_BXP_53KSectorPit", 6800.0, 4200.0, -110.0, "TrenchPort_Rear"),
    ("MG_Chute", BX + "RusDShKPit/Rus_BXP_DShKPit", 3950.0, 10250.0, 135.0, "TrenchPort_Rear"),
    ("MG_Incline", BX + "RusDShKPit/Rus_BXP_DShKPit", 2700.0, 16000.0, -140.0, "TrenchPort_Rear"),
    ("AT_Woods", BX + "Rus53KPit/Rus_BXP_53KSectorPit", 3300.0, 19600.0, 120.0, "TrenchPort_Rear"),
    # military critique r1: the mortar stood on the road shoulder inside its own minimum range; it now fires from
    # the plateau into the pit's dead ground. MG_Lip looks down on the woods track and the foot of ramp C.
    ("Mortar_Gate", BX + "RusMortarPit/Rus_BXP_120MortarPit", 10200.0, 8200.0, -135.0, "TrenchPort_Left"),
    # 13 m clear of the AA strength slot at (8600, 20300): at (8600, 19800) the pit stood 5 m from it
    ("MG_Lip", BX + "RusDShKPit/Rus_BXP_DShKPit", 8600.0, 19000.0, 125.0, "TrenchPort_Rear"),
]
PIT_KEEP_FLAT_CM = 1000.0

# id, start pit (or None), waypoints between the ends, end pit (or None). The ends are put on the pits' sockets.
TRENCHES = [
    # fire bays (critique r2 #3, military r1 #4): straight 10 m legs with 15-35 degree corners, laid with linear
    # spline points, so no gun can sweep a whole section and the trace no longer reads as a hose
    # The first and last waypoint lie 6 m out along the pit socket's own direction: a trench that leaves a port
    # more than ~20 degrees off its axis knots itself into 90-degree corners (seen 2026-12-07, round 3).
    ("Gate", "AT_Gate", None, "MG_Chute"),          # waypoints: zigzag() below
    ("Incline", "MG_Incline", None, "AT_Woods"),
]


def zigzag(a, b, legs, swing):
    """Waypoints from a to b in `legs` straight legs that swing `swing` cm left and right of the axis: bays at
    about 60 degrees to each other (critique r3 #2: the gentler trace still read as a hose)."""
    ax, ay = a
    bx, by = b
    dx, dy = bx - ax, by - ay
    n = (dx * dx + dy * dy) ** 0.5
    nx, ny = -dy / n, dx / n
    pts = [a]
    for k in range(1, legs):
        t = k / legs
        side = swing if k % 2 else -swing
        pts.append((ax + dx * t + nx * side, ay + dy * t + ny * side))
    pts.append(b)
    return pts


# the first and last point of each lie 6 m out along the pit sockets' own directions
# OWNER 2026-12-07 (after round 3): "the trenches are good" - the round 3 trace stays. The sharper zigzag() the
# round 3 critic asked for is NOT used; do not re-trace the trenches.
_WAYS = {
    "Gate": [(7176.0, 5234.0), (6950.0, 5850.0), (6400.0, 6500.0), (6250.0, 7250.0), (5650.0, 7850.0),
             (5500.0, 8700.0), (5000.0, 9300.0), (4576.0, 9624.0)],
    "Incline": [(3378.0, 16570.0), (3850.0, 17050.0), (3800.0, 17750.0), (4050.0, 18200.0), (3850.0, 18650.0)],
}
TRENCHES = [(tid, start, _WAYS[tid], end) for tid, start, _, end in TRENCHES]
# short saps: id, start pit, waypoints, end point on the side of another trench (it gets a Tee there).
# None now: a sap from the mortar pit into the first metres of the Gate trench folded into a knot (2026-12-07),
# so the mortar pit stands alone in the dead ground behind ramp A.
SAPS = []
TRENCH_KEEP_FLAT_CM = 650.0

# garrison posts (AEnemyStrongpoint): id, x, y, yaw, squad subtype names (one is picked), from difficulty
POSTS = [
    ("Gate_Rifles_W", 6650.0, 6200.0, -150.0, ("SQUAD_RUS_MOSIN",), "NEW_TO_RTS"),
    ("Gate_PTRS", 5950.0, 7550.0, -160.0, ("SQUAD_RUS_OKHOTNIK",), "NEW_TO_RTS"),
    ("Gate_Rifles_E", 5250.0, 9000.0, 180.0, ("SQUAD_RUS_MOSIN", "SQUAD_RUS_DYAKONOV"), "NORMAL"),
    ("Incline_Rifles", 3820.0, 17400.0, 180.0, ("SQUAD_RUS_MOSIN",), "NEW_TO_RTS"),
    ("Incline_PTRS", 3950.0, 18420.0, 150.0, ("SQUAD_RUS_OKHOTNIK",), "NORMAL"),
]
STRONGPOINT_AT = (5600.0, 9000.0)

# things already in the map whose ground must not move: (x, y, radius cm)
KEEP_FLAT = [
    (8600.0, -3900.0, 1100.0),      # strength slot Bunker_Road
    (2600.0, 11600.0, 1300.0),      # strength slot Mines_Chute
    (-8300.0, -17800.0, 1200.0), (13400.0, -12600.0, 1200.0), (4200.0, -14500.0, 900.0),   # stations, lookout
    (-9500.0, 21500.0, 900.0), (22000.0, -18500.0, 900.0), (-19000.0, 21500.0, 900.0),     # buried armour spots
    (-14000.0, 11000.0, 1800.0), (19500.0, -11500.0, 1200.0), (-11500.0, 6500.0, 700.0),   # POIs
]
RESOURCE_KEEP_FLAT_CM = 650.0

# shell craters in the field of fire (x, y, radius cm, depth cm); the generator skips any that touch a road, a
# ramp, a resource or the line itself
CRATER_SEED = 1945
CRATER_ZONES = [
    # centre x, y, spread radius, count
    (3200.0, 6500.0, 2600.0, 9),
    (700.0, 10200.0, 1500.0, 3),        # off the harvester lanes between the chute ore nodes
    (5200.0, 1500.0, 1500.0, 4),
    (1600.0, 17500.0, 2200.0, 7),
    (300.0, 13300.0, 1500.0, 3),        # the approach to ramp B (critique r4: the east half had no shell holes)
    (6000.0, -4200.0, 1500.0, 3),
]

# wire closures from the trench ends to the cliff toe (military critique r1 #6): nobody walks in at the ramp B
# throat and comes out behind a trench. (x0, y0, x1, y1)
# OWNER 2026-12-07: "the stuff behind them looks weird" - no wire rows and no supply dumps between the trenches
# and the cliff; that strip stays clear.
WIRE_CLOSURES = []
CRATER_TRENCH_CLEAR_CM = 2500.0         # no shell hole within grenade throw of the trench (critique r1 #10)
WIRE_BELTS_CM = (2400.0, 3300.0)         # two belts in front of each trench, beyond grenade throw
