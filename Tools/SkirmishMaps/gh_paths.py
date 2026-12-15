"""SK_Greenhouse round 3: the path network (owner 2026-12-11: "implement believable paths").

A greenhouse is laid out round its paths: a paved main aisle a vehicle fits on, footpaths from every door and stair
to that aisle, a ring walk inside the dome wall, a loop round the specimen. The design's roads stay where they are
(units drive there and every keep-out already clears them) and get a paved middle; the footpaths below are new.
All of it is drawing only: decals and kerb stones, no collision, no nav.

    network(gen) -> [ {id, room, kind, width, line (shapely, cm)} ]      kind: aisle | foot | rail
    check(gen, net) -> problems (a path through blocked ground, a loose end)

Coordinates below are metres, x north, y east (the design's frame / 100). Corners are rounded afterwards.
"""
import math
import os

import numpy as np
from scipy import ndimage
from shapely.geometry import LineString, Point, Polygon
from shapely.ops import unary_union

AISLE_W = 1000.0        # paved middle of a design road (the roads are 13 to 17 m of clear ground)
LINK_W = 800.0          # a new vehicle-width link through one of the dome's wide gates
FOOT_W = 360.0
# a stair's landing between a lane and the stair head is the flight's own width (2.2 m since the flights were narrowed):
# at 3.6 m it read as "a small red brick square ... turned at an angle to the ramp" leading only onto the planks
# (three blind readers, 2026-12-12)
FOOT_WIDTH = {}
RAIL_W = 240.0          # sleepers of the shipping hall's trolley track
RING_INSET = 570.0      # the dome's ring walk: this far inside the ribs (clears both shutter baffles' ends)
FILLET = {"aisle": 900.0, "foot": 320.0, "rail": 900.0}
RING_LEG_FILLET = 420.0

# id: (room, kind, [points])   a point may be the name of a computed spot (see spots())
FOOT = {
    # ---- specimen dome: links through the four gates that had no path, the loop round the specimen, its spokes
    "dome_nursery_link": ("dome", "aisle", [(125.3, -55.1), (133.6, -58.6), (143.5, -62.8), (147.6, -57.0), (147.6, -40.3), (166.0, -35.3)]),   # (meets the approach at 55 degrees; 2026-12-12: a 1.6 m verge along the ramp wall and a turn 2 m clear of its end, so the wall stands in a kerbed island between the two lanes, not in the junction's paving: the eighth pass's hand pad and the ninth's flush run both left its end on the paving)
    "dome_ravine_link": ("dome", "aisle", [(72.5, 114.1), (77.8, 121.4), (86.0, 132.5), (102.0, 160.0), (124.0, 200.0), (129.0, 210.0)]),
    # the east service gate's lane: the way a lorry drives, round the bay's wall, through the bay's outer door, down
    # the service ramp into the loading pit and up the bay ramp to the hall floor, where the trolley track begins
    "bay_service_lane": ("shipping_hall", "aisle", [(89.2, 397.7), (127.0, 300.0), (134.0, 282.0), (139.5, 262.0), (136.0, 252.0),
                                                    (128.0, 251.0), (100.0, 251.0), (62.5, 251.0)]),
    "dome_orchid_link": ("dome", "aisle", [(-135.4, -98.0), (-141.9, -104.2), (-150.5, -112.5), (-157.2, -119.2)]),
    "dome_boiler_link": ("dome", "aisle", [(-142.8, 90.6), (-149.7, 96.4), (-160.0, 104.5), (-192.0, 76.0), (-214.9, 42.0)]),
    "specimen_loop": ("dome", "foot", "loop"),
    "specimen_north": ("dome", "foot", [(-7.5, 0.0), (26.0, 0.0)]),
    "specimen_east": ("dome", "foot", [(-30.0, 26.5), (-36.0, 42.0), (-43.5, 56.5)]),
    # round 3b: one walk from the loop past the pool's tip to the south lane. The design's 12 m "pool_crossing" used
    # to be paved as an aisle of its own between two footpaths: a reader saw "an orphan grey slab that connects to no lane"
    "specimen_south": ("dome", "foot", [(-52.3, 4.0), (-64.0, 17.0), (-77.0, 24.0), (-94.0, 26.0), (-112.0, 34.0),
                                        (-140.0, 26.0), (-164.0, 12.0), (-183.5, 4.0)]),
    "terrace_walk": ("dome", "foot", [(-49.5, 72.5), (-46.5, 95.0), (-50.0, 115.0), (-57.0, 126.0)]),
    "gantry_walk": ("dome", "foot", [(37.5, -62.0), (77.0, -62.0), (99.0, -62.0), (125.0, -64.0)]),   # r3 eighteenth: straight on to the dome ring like its twin aisle_stair_walk (y +62; the end at (125, -64): at (126, -62) it came within reach of the nursery link lane and hooked onto it), the fallen gantry branching east off it; ending on the gantry's head it read as "dead-ends against the end of a wall arm ... the mirrored path runs through to the arc", two of three readers, 2026-12-12 (sixteenth: square into the gantry's end, seventeenth: bent onto its line)
    "aisle_stair_walk": ("dome", "foot", [(33.0, 60.0), (70.0, 60.0), (99.0, 60.0), (126.0, 62.0)]),
    "dome_ring": ("dome", "foot", "ring"),
    # ---- potting hall (west start): the hall's own aisles, flush with its work floor
    "potting_south_aisle": ("potting_hall", "aisle", [(12.0, -198.0), (-30.0, -190.0), (-58.0, -185.5), (-74.0, -179.5)]),   # (runs on into the gallery)
    "potting_west_walk": ("potting_hall", "foot", [(-65.0, -257.0), (-20.0, -262.0), (40.0, -262.0), (78.0, -272.0), (104.0, -285.0)]),   # r3 nineteenth: the end at (98, -282) stopped 7.3 m short of the nursery approach lane (beyond join_ends' reach); two of three blind readers called it a path ending in open floor
    "potting_terrace_walk": ("potting_hall", "foot", [(-79.4, -257.0), (-98.0, -238.0), (-102.5, -209.0)]),   # r3 twenty-seventh: from the shortened stair's top (-78.9)
    "potting_arch_walk": ("potting_hall", "foot", [(88.0, -166.5), (40.0, -170.0), (2.0, -171.0)]),
    # ---- shipping hall (east start)
    "shipping_south_aisle": ("shipping_hall", "aisle", [(13.0, 201.0), (-50.0, 208.0), (-97.0, 212.0)]),
    "shipping_bay_walk": ("shipping_hall", "foot", [(96.0, 210.5), (95.5, 196.0), (83.0, 139.0), (88.1, 136.1)]),   # r3 thirteenth: crosses the lane where the ravine landing walk meets it (two readers: "one path, its halves 25 m apart along the lane")
    "shipping_rail": ("shipping_hall", "rail", [(60.0, 250.0), (20.0, 250.0), (-40.0, 262.0), (-110.0, 262.0)]),
    "shipping_rail_siding": ("shipping_hall", "rail", [(10.0, 251.0), (-20.0, 270.0), (-60.0, 277.0)]),
    # ---- nursery gallery: a cross walk over the plateau, a walk round its north foot
    "nursery_cross_walk": ("nursery_gallery", "foot", [(193.0, -142.0), (166.0, -146.0), (140.0, -152.0), (111.5, -158.0)]),
    "nursery_north_walk": ("nursery_gallery", "foot", [(150.0, -230.0), (196.0, -226.0), (226.0, -180.0), (226.5, -142.0),
                                                        (222.0, -108.0), (204.0, -60.0), (182.0, -36.0), (170.0, -34.0)]),
    # ---- fern ravine: the channel walk in the trench, the stairs' landings
    "trench_walk": ("fern_ravine", "foot", "trench"),
    "trench_side_walk": ("fern_ravine", "foot", "trench_side"),
    "ravine_south_landing": ("fern_ravine", "foot", [(110.5, 102.5), (101.0, 118.0), (91.0, 139.5)]),
    # (ravine_north_landing taken out 2026-12-12: 3 m of brick between the lane and the stair head read as "a lone red
    # brick square ... leading only onto a wooden beam", two of three blind readers, also at the stair's own width)
    # ---- propagation lab: over the raised rooms from stair to stair, and on to the ravine
    "lab_walk": ("propagation_lab", "foot", [(173.0, 2.0), (173.0, 25.0), (173.0, 47.0), (173.0, 55.0), (178.6, 61.4), (188.2, 77.2), (190.8, 81.4)]),   # r3 seventeenth: down the east stair on its line, straight on to the trench-side stair's foot
    # ---- orchid court: the rim walk and the two stairs into the bowl
    "orchid_rim_walk": ("orchid_court", "foot", [(-161.8, -210.0), (-154.05, -217.0), (-158.2, -225.5), (-158.0, -232.0), (-176.0, -254.0), (-205.0, -259.5), (-231.0, -259.5)]),   # r3 fifteenth: turns down the orchid west stair at x -231 (was -241)
    "orchid_west_stair": ("orchid_court", "foot", [(-231.0, -259.5), (-231.0, -214.0)]),   # r3 fifteenth: the stair moved 10 m east to x -231 and now runs down the bowl from the rim to the lane, where the lane is straight (at x -241 the walk met its curve 31 degrees off square); fourteenth: straight on from the stair foot into the lane, 8 m (it turned 1 m inside the foot and crossed the stair's side wall: "the path ends on top of a plank wall cap, the stair beside it", two readers); round 3b: onto the lane's straight leg north of its corner (the stair's own line meets the lane on the corner's curve)
    "orchid_south_stair": ("orchid_court", "foot", [(-285.0, -133.5), (-254.5, -144.8), (-243.0, -150.0)]),
    # ---- boiler wing: the stairs' landings and the walk over the platform
    "boiler_east_walk": ("boiler_wing", "foot", [(-229.0, 282.5), (-178.0, 283.0), (-155.0, 244.0), (-145.0, 213.5)]),
    "boiler_east_stair": ("boiler_wing", "foot", [(-229.0, 282.5), (-229.0, 249.0), (-227.5, 210.0)]),
    "boiler_south_walk": ("boiler_wing", "foot", [(-213.0, 36.0), (-225.0, 37.5), (-229.2, 68.0), (-240.0, 82.0), (-266.0, 108.0), (-275.5, 124.0)]),   # (r3 thirteenth: the corner 1.5 m further from the room wall's end - its rail leaned over the walk on screen) round 3b: off the gallery before the ramp, through the gap between the room's wall and the ramp's (it reached the lane through the ramp's side wall)
    "boiler_south_stair": ("boiler_wing", "foot", [(-275.5, 124.0), (-260.5, 164.0), (-244.0, 184.0), (-230.0, 190.0)]),
}
ROAD_ROOM = {"service_lane": "grounds", "shared_expansion_lane": "dome", "maintenance_aisle": "dome",
             "southern_gallery": "orchid_court", "orchid_court_lane": "orchid_court", "boiler_floor_lane": "boiler_wing",
             "pool_crossing": "dome", "nursery_approach": "nursery_gallery", "ravine_upper_lane": "fern_ravine"}
OUTSIDE = ("service_lane",)             # the grounds' road: gravel, drawn by the paint as before
AS_FOOT = ("pool_crossing",)            # a design lane that a footpath runs over (see specimen_south)


def fillet(pts, radius, step=140.0):
    """Polyline with every corner rounded by an arc of `radius` (less where a leg is short)."""
    pts = [tuple(p) for p in pts]
    if len(pts) < 3 or radius <= 0.0:
        return pts
    out = [pts[0]]
    for a, b, c in zip(pts, pts[1:], pts[2:]):
        ux, uy = a[0] - b[0], a[1] - b[1]
        vx, vy = c[0] - b[0], c[1] - b[1]
        lu, lv = math.hypot(ux, uy), math.hypot(vx, vy)
        if lu < 1.0 or lv < 1.0:
            continue
        ux, uy, vx, vy = ux / lu, uy / lu, vx / lv, vy / lv
        cosang = max(-1.0, min(1.0, ux * vx + uy * vy))
        turn = math.pi - math.acos(cosang)
        if turn < math.radians(4.0):
            out.append(b)
            continue
        d = min(radius * math.tan(turn / 2.0), lu * 0.45, lv * 0.45)
        r = d / math.tan(turn / 2.0)
        p0, p1 = (b[0] + ux * d, b[1] + uy * d), (b[0] + vx * d, b[1] + vy * d)
        bx, by = ux + vx, uy + vy
        bl = math.hypot(bx, by) or 1.0
        h = r / math.cos(turn / 2.0)
        cx, cy = b[0] + bx / bl * h, b[1] + by / bl * h
        a0, a1 = math.atan2(p0[1] - cy, p0[0] - cx), math.atan2(p1[1] - cy, p1[0] - cx)
        da = (a1 - a0 + math.pi) % (2.0 * math.pi) - math.pi
        n = max(2, int(abs(da) * r / step) + 1)
        out += [(cx + r * math.cos(a0 + da * i / n), cy + r * math.sin(a0 + da * i / n)) for i in range(n + 1)]
    out.append(pts[-1])
    return out


def ridge(poly, a, b, cell=50.0):
    """Middle line of a long room from a to b: the cheapest way over a raster that charges for nearness to the edge."""
    import heapq
    x0, y0, x1, y1 = poly.bounds
    nx, ny = int((x1 - x0) / cell) + 3, int((y1 - y0) / cell) + 3
    from PIL import Image, ImageDraw
    img = Image.new("L", (ny, nx), 0)
    ImageDraw.Draw(img).polygon([((y - y0) / cell + 1, (x - x0) / cell + 1) for x, y in poly.exterior.coords], fill=1)
    inside = np.asarray(img) > 0
    clear = ndimage.distance_transform_edt(inside)
    cost = np.where(inside, 1.0 + 60.0 / (clear + 0.3) ** 2, np.inf)

    def cell_of(p):
        i, j = int((p[0] - x0) / cell + 1), int((p[1] - y0) / cell + 1)
        if not inside[i, j]:                     # a stair foot can lie on the rim: the nearest cell inside
            ii, jj = np.nonzero(inside)
            k = np.argmin((ii - i) ** 2 + (jj - j) ** 2)
            i, j = int(ii[k]), int(jj[k])
        return i, j

    s, t = cell_of(a), cell_of(b)
    dist = {s: 0.0}
    prev = {}
    heap = [(0.0, s)]
    while heap:
        d, u = heapq.heappop(heap)
        if u == t:
            break
        if d > dist.get(u, 1e18):
            continue
        for di, dj in ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (1, -1), (-1, 1), (-1, -1)):
            v = (u[0] + di, u[1] + dj)
            if not (0 <= v[0] < nx and 0 <= v[1] < ny) or not inside[v]:
                continue
            nd = d + cost[v] * math.hypot(di, dj)
            if nd < dist.get(v, 1e18):
                dist[v] = nd
                prev[v] = u
                heapq.heappush(heap, (nd, v))
    cells = [t]
    while cells[-1] != s:
        cells.append(prev[cells[-1]])
    pts = [(x0 + (i - 0.5) * cell, y0 + (j - 0.5) * cell) for i, j in reversed(cells)]
    line = LineString([tuple(a)] + pts[2:-2] + [tuple(b)]).simplify(180.0)
    return list(line.coords)


def specials(gen):
    import gen_greenhouse as GG
    dome = Polygon([GG.cm(c) for c in GG.DOME.exterior.coords])
    # the ring walk keeps RING_INSET inside the ribs and walks round a bed or deck that reaches the wall
    open_ = unary_union([drawn.buffer(140.0) for _built, drawn, _oid, _inf in gen.openings()])
    inner_dome = dome.buffer(-300.0)
    band = dome.buffer(-RING_INSET).exterior.buffer(FOOT_W / 2.0 + 60.0)
    hits = []
    for poly in gen.statics:                              # a bed or a deck in the way: round the whole of it
        q = poly.difference(open_).intersection(inner_dome)
        if not q.is_empty and q.intersects(band):
            hits.append(q)
    free = dome.buffer(-(RING_INSET - FOOT_W / 2.0))
    if hits:
        free = free.difference(unary_union(hits).buffer(170.0))
    free = max(free.geoms, key=lambda q: q.area) if free.geom_type == "MultiPolygon" else free
    inner = free.buffer(-FOOT_W / 2.0 - 160.0)
    inner = max(inner.geoms, key=lambda q: q.area) if inner.geom_type == "MultiPolygon" else inner
    ring = list(inner.buffer(160.0).exterior.simplify(25.0).coords)
    root = Polygon(gen.regions["root_mass"]["polygon"])
    loop = list(root.buffer(480.0).exterior.simplify(20.0).coords)
    ramps = {r["id"]: r for r in gen.ramps()}
    trench = gen.deck["trench_level"][0]
    foot = {k: (ramps[k]["a"] if ramps[k]["z0"] < ramps[k]["z1"] else ramps[k]["b"])
            for k in ("trench_s_stair", "trench_n_stair", "trench_side")}
    bay = Polygon([GG.cm(c) for c in GG.TRENCH_BAY])     # the floor bay at the north stair's foot: the walk keeps to the old trench
    walk = ridge(trench.difference(bay).buffer(-60.0), foot["trench_s_stair"], foot["trench_n_stair"])
    mid = LineString(walk)
    side = Point(foot["trench_side"])
    near = mid.interpolate(mid.project(side))
    return {"ring": ring, "loop": loop, "trench": walk, "trench_side": [foot["trench_side"], (near.x, near.y)]}


# Where the paving leaves the design's road line (metres; the points between the two named ones are replaced).
# Behind each hall gate stands a 6 m steel baffle wall, 48 m long, with no opening: the design's road line runs
# through its corner, units drive round its north end (8.5 m gap west, 7.6 m east; a heavy tank needs 4.2 m). The
# paving followed the line: "Lane runs straight through a dark standing wall" (ninth reader, MAJOR, both gates).
ROAD_DRAWN = {"maintenance_aisle": [(((-10.0, -150.0), (24.0, -96.0)), [(3.0, -142.0), (20.5, -141.3), (28.0, -129.0)]),
                                    (((18.0, 99.0), (-5.0, 150.0)), [(29.0, 129.0), (20.0, 142.7), (8.0, 140.8)])],
              # the orchid hall door (16 m, centre (-143, -179)): the road line passes 11 m east of its centre, over the
              # wall's last 7 m ("wall ends stand in the lane mouths", eighth reader)
              # ... and the orchid court's ramp ((-164, -126) down to (-225, -126), 7 m): the road line crossed it 13 m
              # below its head, over two retaining walls 1.5 m high there. Round the ramp's head, as a tank drives.
              # (first stretch: the potting terrace stair's head (-79, -186) lay 1.6 m from the road line, the stair's
              # walls under the paving; the lane passes 6 m north of the head)
              "southern_gallery": [((None, (-127.0, -172.0)), [(-74.0, -179.5), (-88.0, -175.5)]),       # begins 6 m north of the terrace stair's head
                                   # (its first 12 m, a side step from the design's first point, read as "angular dog-leg")
                                   (((-127.0, -172.0), (-172.0, -162.0)), [(-134.0, -179.0), (-152.0, -179.0)]),
                                   (((-172.0, -162.0), (-183.0, -85.0)), [(-166.0, -143.0), (-158.0, -134.5), (-158.0, -116.0), (-165.0, -105.0)])],
              # the court's own lane comes up that ramp and ends on the gallery at the ramp's head (its last leg lay on
              # the gallery's old line, and its 9 m corner cut the ramp wall's end: "wall ends stand in the lane mouths")
              "orchid_court_lane": [((None, (-160.0, -199.0)), [(-152.0, -179.0)]),                  # branches off inside the hall door
                                    # (the design's first point lies 26 m further on the gallery: the lane doubled
                                    # back from there, 32 degrees beside the gallery, "gravel needle" between them)
                                    (((-160.0, -199.0), (-240.0, -213.0)), [(-158.5, -213.0)]),      # square into the west ramp's head
                                    (((-225.0, -126.0), None), [(-158.0, -126.0)])],
              "boiler_floor_lane": [(((-229.0, 130.0), (-147.0, 208.0)), [(-232.0, 186.0), (-233.5, 208.0)])],   # the same at the boiler ramp's head
              # the campus wall's corner at (130, -236) and its spur to (121, -276): the road line cuts through both;
              # units pass south-east of the spur and round the corner
              "nursery_approach": [(((108.0, -290.0), (154.0, -226.0)), [(114.2, -274.5), (122.5, -237.0), (129.0, -228.5), (140.0, -234.0), (154.0, -237.5)])],   # (and square into the ramp's mouth: its 9 m corner cut the west wall's foot)
              # the wall corners at (125, 240) and (211, 44): the road line runs over both corners
              # (its first leg (115, 284) -> (131, 222) crossed the loading bay's ramp, both of the ramp's side walls
              # and the bay's wall, which has no gate: nothing drives there. The lane now begins on the dome link and
              # turns into the ravine; the service gate's own lane is bay_service_lane.)
              # the ravine's north-east stair ((243, 88) down to (215, 105), 6 m): the road line crossed it 8 m below its
              # head. Round the head.
              "ravine_upper_lane": [((None, (169.0, 189.0)), [(124.0, 200.0), (133.0, 218.0)]),
                                    (((239.0, 115.0), (226.0, 66.0)), [(248.0, 108.0), (255.6, 94.4), (243.2, 73.9)]),     # (past the stair's head square to its axis)
                                    (((226.0, 66.0), (190.0, 0.0)), [(204.0, 48.0)])]}


# Where the dome's ring walk joins and leaves the lane it shares the gate corridors with: points on the lane (metres).
RING_LEGS = {"maintenance_aisle": [(-1.0, -144.5), (26.4, -122.0), (2.9, 144.4), (24.7, 121.3)]}


# Three lanes ended on the grounds' gravel road, 6 to 19 m short of the map's edge: "ends square in open floor",
# "stops with a square end ... in open sand" (twelfth and thirteenth readers; the gravel does not read as a road).
# Each runs on in its own direction across the 100 m of ground that lies round the playable square, to 10 m short of
# the landscape's edge (at 6 m past the playable edge the end still showed in a picture).
RUN_OFF = {"nursery_approach": (65.3, -396.7), "shared_expansion_lane": (398.0, 0.0)}      # (the bay service lane: FOOT)


def drawn_points(pid, points):
    """A design road's points with the stretches of ROAD_DRAWN put in."""
    pts = [tuple(q) for q in points]
    for (a, b), via in ROAD_DRAWN.get(pid, ()):
        near = lambda q: min(range(len(pts)), key=lambda i: math.hypot(pts[i][0] - q[0] * 100.0, pts[i][1] - q[1] * 100.0))
        if a is None:                                                 # from the road's first point
            j = near(b)
            if math.hypot(pts[j][0] - b[0] * 100.0, pts[j][1] - b[1] * 100.0) > 50.0:
                raise ValueError("ROAD_DRAWN: %s has no point %s any more" % (pid, b))
            pts = [(x * 100.0, y * 100.0) for x, y in via] + pts[j:]
            continue
        if b is None:                                                 # to the road's last point
            i = near(a)
            if math.hypot(pts[i][0] - a[0] * 100.0, pts[i][1] - a[1] * 100.0) > 50.0:
                raise ValueError("ROAD_DRAWN: %s has no point %s any more" % (pid, a))
            pts = pts[:i + 1] + [(x * 100.0, y * 100.0) for x, y in via]
            continue
        i, j = near(a), near(b)
        if math.hypot(pts[i][0] - a[0] * 100.0, pts[i][1] - a[1] * 100.0) > 50.0 or math.hypot(pts[j][0] - b[0] * 100.0, pts[j][1] - b[1] * 100.0) > 50.0 or j <= i:
            raise ValueError("ROAD_DRAWN: %s has no points %s .. %s any more" % (pid, a, b))
        pts = pts[:i + 1] + [(x * 100.0, y * 100.0) for x, y in via] + pts[j:]
    return pts


def network(gen):
    sp = specials(gen)
    net = []
    for p in gen.spec["paths"]:
        if p["kind"] not in ("road", "lane") or p["id"] in OUTSIDE or p["id"] in AS_FOOT:
            continue
        w = min(AISLE_W, float(p["width"]) - 300.0)
        points = drawn_points(p["id"], p["points"])
        if p["id"] in RUN_OFF:                                        # on across the grounds and off the map's edge
            points = [(RUN_OFF[p["id"]][0] * 100.0, RUN_OFF[p["id"]][1] * 100.0)] + points
        line = LineString(fillet(points, FILLET["aisle"]))
        net.append({"id": p["id"], "room": ROAD_ROOM.get(p["id"], ""), "kind": "aisle", "width": w, "road": True, "line": line,
                    "raw": [tuple(q) for q in points[1:-1]]})
    for pid, (room, kind, pts) in FOOT.items():
        if isinstance(pts, str):
            raw, closed = sp[pts], pts in ("ring", "loop")
        else:
            raw, closed = [(x * 100.0, y * 100.0) for x, y in pts], False
        width = FOOT_WIDTH.get(pid, {"aisle": LINK_W, "foot": FOOT_W, "rail": RAIL_W}[kind])
        pts2 = raw if closed or pts == "trench" else fillet(raw, FILLET[kind])
        if pts == "trench":
            pts2 = fillet(raw, 500.0)
        net.append({"id": pid, "room": room, "kind": kind, "width": width, "road": False, "closed": closed,
                    "line": LineString(pts2)})
    yard_legs(net, [gen.at("hq_potting"), gen.at("hq_shipping")])
    join_ends(net, gen)
    net[:] = [p for p in net if p["line"].length >= p["width"]]   # a stub shorter than it is wide is no path
    necks(gen, net)
    ease_necks(net)
    tapers(net)
    moved = mitre_ends(net)
    tuck_ends(net, moved)
    return net


def tuck_ends(net, skip=()):
    """A lane that ends inside another lane (a junction) runs 0.35 x its width past its end like every strip. Where
    the other lane lies at an angle, a corner of that flat end stood out of the junction's far side: a box of 0.6 m in
    the kerb line at the boiler house's junction. Such an end is drawn back, 20 cm at a time, until both corners of
    its strip's end lie inside the other lanes."""
    from shapely.ops import substring
    aisles = [p for p in net if p["kind"] == "aisle" and not p.get("closed")]
    for p in aisles:
        others = unary_union([q["line"].buffer(q["width"] / 2.0 + 3.0, cap_style=2) for q in aisles if q is not p])
        for at in (0, -1):
            if (id(p), at) in skip:
                continue
            w = p["width"]
            more = max(70.0, 0.35 * w) / 2.0
            cut = 0.0
            while cut <= more + 60.0:
                line = p["line"]
                if line.length < 2.0 * w:
                    break
                c = list(line.coords)
                a, b = (c[0], c[1]) if at == 0 else (c[-1], c[-2])
                if not others.contains(Point(a)):
                    break                                             # (not a junction: the end lies on open ground)
                ln = math.hypot(a[0] - b[0], a[1] - b[1]) or 1.0
                ux, uy = (a[0] - b[0]) / ln, (a[1] - b[1]) / ln
                ex, ey = a[0] + ux * more, a[1] + uy * more
                corners = [Point(ex - uy * w / 2.0, ey + ux * w / 2.0), Point(ex + uy * w / 2.0, ey - ux * w / 2.0)]
                if all(others.contains(q) for q in corners):
                    break
                p["line"] = substring(line, 20.0, line.length) if at == 0 else substring(line, 0.0, line.length - 20.0)
                cut += 20.0
                if at == 0 and p.get("necks"):
                    p["necks"] = [(max(0.0, s0 - 20.0), s1 - 20.0, nw) for s0, s1, nw in p["necks"] if s1 - 20.0 > 1.0]


MITRE_NOTES = []        # (path, path, x, y, degrees of turn, cm each end was moved)


def mitre_ends(net):
    """Two paths of one kind that end on the same point at an angle (a walk and its stair, a lane running on into the
    next): each strip ran a fixed 0.35 x its width past the point, so a 51 degree corner kept a notch on its outside
    ("footpath starts ... with a square-cut end; one corner pokes at the curve, small wedge left", twelfth reader), a
    90 degree one an L with its corner missing, and a 9 degree joint of two lanes a tooth of 27 cm. Each end is moved
    so that the strip ends half a width x tan(half the turn) past the point: the two outer edges then meet in the
    corner's point and the inner ones lie inside the other path. Last step of network(): the ends no longer coincide."""
    from shapely.ops import substring
    del MITRE_NOTES[:]
    ends = []
    for p in net:
        if p.get("closed") or p["kind"] not in ("aisle", "foot"):
            continue
        c = list(p["line"].coords)
        ends += [(p, 0, c[0], c[1]), (p, -1, c[-1], c[-2])]
    moves = []
    for i, (p, at, e, n) in enumerate(ends):
        for q, at2, f, o in ends[i + 1:]:
            if q is p or q["kind"] != p["kind"] or math.hypot(e[0] - f[0], e[1] - f[1]) > 5.0:
                continue
            between = abs((math.atan2(n[1] - e[1], n[0] - e[0]) - math.atan2(o[1] - f[1], o[0] - f[0]) + math.pi) % (2.0 * math.pi) - math.pi)
            turn = math.pi - between
            if turn > math.radians(100.0) or turn < math.radians(2.0):
                continue                                              # (the two lanes of a start yard: 120 degrees)
            wj = min(p["width"], q["width"])
            for r, at_r in ((p, at), (q, at2)):
                have = sorted(r.get("necks") or [])
                wend = r["width"]
                if have and at_r == 0 and have[0][0] < 1.0:
                    wend = have[0][2]
                if have and at_r == -1 and have[-1][1] > r["line"].length - 1.0:
                    wend = have[-1][2]
                moves.append((r, at_r, wj / 2.0 * math.tan(turn / 2.0) - max(70.0, 0.35 * wend) / 2.0))
            MITRE_NOTES.append((p["id"], q["id"], e[0], e[1], math.degrees(turn), moves[-1][2]))
    for r, at_r, d in moves:
        line = r["line"]
        c = list(line.coords)
        if d < 0.0:
            if line.length < -d + 200.0:
                continue
            line = substring(line, -d, line.length) if at_r == 0 else substring(line, 0.0, line.length + d)
        else:
            a, b = (c[0], c[1]) if at_r == 0 else (c[-1], c[-2])
            ln = math.hypot(a[0] - b[0], a[1] - b[1]) or 1.0
            ext = (a[0] + (a[0] - b[0]) / ln * d, a[1] + (a[1] - b[1]) / ln * d)
            line = LineString([ext] + c) if at_r == 0 else LineString(c + [ext])
        if at_r == 0 and r.get("necks"):                              # the stations count from the line's first point
            r["necks"] = [(max(0.0, s0 + d), s1 + d, w) for s0, s1, w in r["necks"] if s1 + d > 1.0]
        elif r.get("necks"):
            r["necks"] = [(s0, min(s1, line.length), w) for s0, s1, w in r["necks"] if s0 < line.length - 1.0]
        r["line"] = line
    return set((id(r), at_r) for r, at_r, _d in moves)


def yard_faces(near):
    """Two aisle ends at a start, each (end, unit vector away from it): the yard's centre (where the axes cross) and the
    bearings of the two hexagon faces the lanes leave through (60 degrees apart, the error shared between the lanes)."""
    (e0, u0), (e1, u1) = near
    den = u0[0] * u1[1] - u0[1] * u1[0]
    cx, cy = (e0[0] + e1[0]) / 2.0, (e0[1] + e1[1]) / 2.0
    if abs(den) > 0.05:
        t = ((e1[0] - e0[0]) * u1[1] - (e1[1] - e0[1]) * u1[0]) / den
        x, y = e0[0] + u0[0] * t, e0[1] + u0[1] * t
        if math.hypot(x - cx, y - cy) < 1200.0:
            cx, cy = x, y
    a0, a1 = math.atan2(u0[1], u0[0]), math.atan2(u1[1], u1[0])
    gap = (a1 - a0 + math.pi) % (2.0 * math.pi) - math.pi
    step = math.radians(60.0) * (1.0 if gap >= 0.0 else -1.0)
    base = a0 + (gap - step) / 2.0
    snap = math.radians(30.0)                    # a face square to the map's axes: one yard stood 6 degrees off the other
    base = round(base / snap) * snap             # ("tilted ... tilt looks accidental", thirteenth reader)
    return (cx, cy), base, base + step


def yard_legs(net, starts, reach=3000.0, keep=5000.0, lead=2600.0):
    """Where two aisles end together at a start, the last 16 m of each is laid on the normal of its face of the
    hexagonal yard (aprons()), through the face's middle: the lanes are 53 and 75 degrees apart, a hexagon's faces 60,
    so each lane swings 4 to 7 degrees over its last 40 m instead of meeting its face askew."""
    from shapely.ops import substring
    for sx, sy in starts:
        near = []
        for p in net:
            if p["kind"] != "aisle" or p.get("closed"):
                continue
            c = list(p["line"].coords)
            for at_end in (False, True):
                e = c[-1] if at_end else c[0]
                if math.hypot(e[0] - sx, e[1] - sy) < reach:
                    q = p["line"].interpolate(p["line"].length - 2000.0 if at_end else 2000.0)
                    ln = math.hypot(q.x - e[0], q.y - e[1]) or 1.0
                    near.append((p, at_end, e, ((q.x - e[0]) / ln, (q.y - e[1]) / ln)))
        if len(near) != 2:
            continue
        (cx, cy), f0, f1 = yard_faces([(n[2], n[3]) for n in near])
        for (p, at_end, _e, _u), face in zip(near, (f0, f1)):
            c = list(p["line"].coords)
            if not at_end:
                c.reverse()
            kept = [q for q in c if math.hypot(q[0] - cx, q[1] - cy) > keep] or [c[0]]
            fx, fy = math.cos(face), math.sin(face)
            c = kept[:-1] + list(fillet([kept[-1], (cx + fx * lead, cy + fy * lead), (cx, cy)], 3000.0))   # (a kink left a notch in the kerb)
            if not at_end:
                c.reverse()
            p["line"] = LineString(c)


def plain_walls(gen):
    """The walls and set pieces as they stand, openings taken out."""
    open_ = unary_union([drawn.buffer(140.0) for _built, drawn, _oid, _inf in gen.openings()])
    return unary_union([LineString([(a, b), (c, d)]).buffer(hy) for a, b, c, d, hy in gen.runs] + list(gen.statics)).difference(open_)


def necks(gen, net):
    """A redrawn road passes gaps narrower than its 10 m of paving (8.5 and 7.6 m between the dome's wall and the
    baffle wall's end behind each hall gate). There the paving is drawn wall to wall: p["necks"] = [(from, to, width)]
    in stations, the width 15 cm into each wall's foot, so no paving shows beyond a wall and no kerb stands in the gap."""
    from shapely.ops import substring
    solid = plain_walls(gen)
    for p in net:
        if p["id"] not in ROAD_DRAWN:
            continue
        line, w = p["line"], p["width"]
        cut = line.buffer(w / 2.0, cap_style=2).intersection(solid)
        spans = []
        for q in getattr(cut, "geoms", [cut]):
            if q.is_empty or q.area < 300.0:
                continue
            sts = [line.project(Point(c)) for c in q.exterior.coords]
            spans.append([min(sts), max(sts)])
        spans.sort()
        merged = []
        for sp in spans:
            if merged and sp[0] - merged[-1][1] < 900.0:
                merged[-1][1] = max(merged[-1][1], sp[1])
            else:
                merged.append(sp)
        out = []
        for s0, s1 in merged:
            free = substring(line, s0, s1).distance(solid)
            nw = 2.0 * free + 30.0
            if nw > w - 50.0:                                         # the edge lies in the wall's own thickness
                continue
            more = max(70.0, 0.35 * w) / 2.0 + 50.0                   # the wide strips end that far before the wall
            out.append((max(0.0, s0 - more), min(line.length, s1 + more), max(nw, 560.0)))
        if out:
            p["necks"] = out


def ease_necks(net, step=12.5, run=75.0):
    """A gap's neck met the lane's full width in one step, 0.5 to 1.4 m a side, some metres before the wall ("kerb
    tooth", "shoulder", "square jog in lane's east kerb, lane narrows", tenth and twelfth readers). The lane now narrows
    toward the gap in steps of 12.5 cm a side, 75 cm long each, either side of the neck."""
    for p in net:
        have = sorted(p.get("necks") or [])
        if not have:
            continue
        w, total = p["width"], p["line"].length
        out = list(have)
        for i, (s0, s1, nw) in enumerate(have):
            if nw > w - 30.0:
                continue
            n = int(math.ceil((w - nw) / 2.0 / step))
            before = (have[i - 1][1] + s0) / 2.0 if i else 0.0       # (two gaps close together share the ground between)
            after = (s1 + have[i + 1][0]) / 2.0 if i + 1 < len(have) else total
            for k in range(n):
                wk = nw + (w - nw) * (k + 0.5) / n
                a0, a1 = s0 - (k + 1) * run, s0 - k * run
                if a0 >= before + 1.0 and s0 > 1.0:
                    out.append((a0, a1, wk))
                b0, b1 = s1 + k * run, s1 + (k + 1) * run
                if b1 <= after - 1.0 and s1 < total - 1.0:
                    out.append((b0, b1, wk))
        p["necks"] = sorted(out)


# Paving laid by hand where two lanes leave a pocket of ground that wedge_fills() does not take: (end a, end b, width) m.
# The nursery link meets the approach just past the end of the ramp's side wall: a bay of ground 4.5 m wide and 10 m
# deep stayed between the two lanes and the wall's end ("a curved thorn of soil", thirteenth reader, before the link
# was turned; a blunt bay after).
HAND_FILLS = []        # 2026-12-12: the pad paved over the ramp wall's last 5 m (fifteenth reader: "hedge end stands on the lane"); the link now runs along the wall's face instead        # (from the wall's end to where the lanes meet; its long sides lie in the two lanes)


TAPER_NOTES = []        # (lane, the lane it runs on, x, y, from width, to width)


def tapers(net, reach=1200.0, steps=8):
    """Where a lane's end runs on along a lane of another width (the 10 m ravine lane begins on the 8 m dome link), the
    two kerb lines stepped a metre each side ("kerb steps on both sides ... as if two pieces of different width were
    butted", eleventh reader). The lane's last 12 m change width in eight steps of 1.5 m instead (12 cm a side, less
    than the kerb line's 14 cm tolerance): p["necks"], like a gap."""
    del TAPER_NOTES[:]
    aisles = [p for p in net if p["kind"] == "aisle" and not p.get("closed")]
    for p in aisles:
        line = p["line"]
        if line.length < 2.0 * reach + 400.0:
            continue
        for at in (0, 1):
            e = Point(line.coords[0 if at == 0 else -1])
            inner = line.interpolate(300.0 if at == 0 else line.length - 300.0)
            u = (inner.x - e.x, inner.y - e.y)
            for q in aisles:
                if q is p or q["width"] > p["width"] - 50.0 or q["line"].distance(e) > 150.0:
                    continue                                          # (the wider lane narrows; where both changed, each took
                                                                      # the other's width at the joint: a step of 0.9 m a side)
                sq = q["line"].project(e)
                a_, b_ = q["line"].interpolate(max(0.0, sq - 200.0)), q["line"].interpolate(min(q["line"].length, sq + 200.0))
                v = (b_.x - a_.x, b_.y - a_.y)
                cosv = abs(u[0] * v[0] + u[1] * v[1]) / ((math.hypot(*u) or 1.0) * (math.hypot(*v) or 1.0))
                if cosv < math.cos(math.radians(30.0)):
                    continue                                          # (a side lane joining at an angle: a junction)
                spans = [(k * reach / steps, (k + 1) * reach / steps, q["width"] + (p["width"] - q["width"]) * (k + 0.5) / steps)
                         for k in range(steps)]
                if at == 1:
                    spans = [(line.length - s1, line.length - s0, w) for s0, s1, w in spans]
                have = p.get("necks") or []
                if any(s0 < h1 and h0 < s1 for s0, s1, _w in spans for h0, h1, _hw in have):
                    continue                                          # (a gap between walls there already)
                p["necks"] = sorted(list(have) + spans)
                TAPER_NOTES.append((p["id"], q["id"], e.x, e.y, q["width"], p["width"]))
                break


def wedge_fills(gen, net, pads, gap=500.0, least=20000.0):
    """Where two lanes run together at a flat angle a needle of bare ground stays between them ("gravel needle",
    "needle tip", eleventh reader, three junctions). Fills it with paving as far as the gap is narrower than `gap`:
    more pads [(a, b, width)], each the smallest rectangle round one such needle (its far end lies on the lanes)."""
    shapes = []
    for p in net:
        if p["kind"] == "aisle":
            shapes += [ln.buffer(w / 2.0, cap_style=2) for ln, w in pieces(p)]
    for a, b, width in pads:
        shapes.append(LineString([a, b]).buffer(width / 2.0, cap_style=2))
    paved = unary_union(shapes)
    closed = paved.buffer(gap / 2.0, join_style=1).buffer(-gap / 2.0, join_style=1)
    solid = unary_union([plain_walls(gen), side_walls(gen)]).buffer(60.0)
    foot = unary_union([p["line"].buffer(p["width"] / 2.0) for p in net if p["kind"] in ("foot", "rail")])
    out = []
    extra = closed.difference(paved)
    yards = unary_union([LineString([a, b]).buffer(width / 2.0 + 80.0, cap_style=2) for a, b, width in pads]) if pads else Point(0, 0).buffer(0.0)
    for part in getattr(extra, "geoms", [extra]):
        if part.is_empty or part.area < least or part.intersects(solid) or part.intersects(yards):
            continue                                                  # (a yard's corner beside its lane is no needle)
        rect = part.minimum_rotated_rectangle
        if rect.geom_type != "Polygon" or rect.intersects(solid):
            continue
        if rect.difference(paved.buffer(20.0)).area > part.area * 1.6 + 5000.0:
            continue                                                  # (not a needle: the rectangle would pave open ground)
        if rect.intersection(foot).area > 0.2 * rect.area:
            continue                                                  # (a footpath lies in the gap)
        c = list(rect.exterior.coords)[:4]
        d01, d12 = math.hypot(c[1][0] - c[0][0], c[1][1] - c[0][1]), math.hypot(c[2][0] - c[1][0], c[2][1] - c[1][1])
        if d01 >= d12:
            m0, m1, width, ln = ((c[0][0] + c[3][0]) / 2.0, (c[0][1] + c[3][1]) / 2.0), ((c[1][0] + c[2][0]) / 2.0, (c[1][1] + c[2][1]) / 2.0), d12, d01
        else:
            m0, m1, width, ln = ((c[0][0] + c[1][0]) / 2.0, (c[0][1] + c[1][1]) / 2.0), ((c[2][0] + c[3][0]) / 2.0, (c[2][1] + c[3][1]) / 2.0), d01, d12
        width = max(width, 120.0)
        ux, uy = (m1[0] - m0[0]) / ln, (m1[1] - m0[1]) / ln
        ok = paved.buffer(8.0)

        def strip(t0, t1):
            return LineString([(m0[0] + ux * t0, m0[1] + uy * t0), (m0[0] + ux * t1, m0[1] + uy * t1)]).buffer(width / 2.0, cap_style=2)

        # the rectangle's wide end stands past the lanes' edges with its corners: cut back from each end until
        # nothing of it lies on bare ground beyond the needle (the needle then ends blunt, 3 m or more wide)
        t0, t1 = 0.0, ln
        while t1 - t0 > 150.0:
            over = strip(t0, t1).difference(ok).difference(part.buffer(8.0))
            if over.area < float(os.environ.get('GH_WEDGE_OVER', '1500')):
                break
            if strip(t0, t0 + 60.0).difference(ok).difference(part.buffer(8.0)).area >= strip(t1 - 60.0, t1).difference(ok).difference(part.buffer(8.0)).area:
                t0 += 40.0
            else:
                t1 -= 40.0
        if t1 - t0 <= 150.0:
            continue
        grow = max(70.0, 0.35 * width) / 2.0                          # (build_paths lays the strip that much longer)
        if t1 - t0 > 2.0 * grow + 40.0:
            t0, t1 = t0 + grow, t1 - grow
        else:
            continue
        out.append(((m0[0] + ux * t0, m0[1] + uy * t0), (m0[0] + ux * t1, m0[1] + uy * t1), width))
    for a, b, width in HAND_FILLS:
        out.append(((a[0] * 100.0, a[1] * 100.0), (b[0] * 100.0, b[1] * 100.0), width * 100.0))
    return out


def pieces(p):
    """A path as [(line, width)]: one piece, or the path cut at its necks."""
    from shapely.ops import substring
    line = p["line"]
    if not p.get("necks"):
        return [(line, p["width"])]
    out, at = [], 0.0
    for s0, s1, nw in sorted(p["necks"]):
        if s0 - at > 50.0:
            out.append((substring(line, at, s0), p["width"]))
        else:
            s0 = at                                                   # (a rest of 50 cm or less stayed unpaved: a crack across the lane)
        out.append((substring(line, s0, s1), nw))
        at = s1
    if line.length - at > 50.0:
        out.append((substring(line, at, line.length), p["width"]))
    return out


def side_walls(gen):
    """The retaining walls along the ramps' sides (they lie inside an opening's drawn outline, so "blocked ground
    minus the openings" does not hold them): a footpath may not run through one. A reader saw two paths "cut by a wall
    strip, no opening" where a walk reached a lane that lies on a walled ramp."""
    out = []
    for r in gen.ramps():
        (ax, ay), (ux, uy), half = r["a"], r["u"], r["w"] / 2.0
        for side in (1.0, -1.0):
            edge = LineString([(ax - uy * side * half, ay + ux * side * half),
                               (ax + ux * r["ln"] - uy * side * half, ay + uy * r["ln"] + ux * side * half)])
            for a, b, c, d, hy in gen.runs:
                if edge.distance(Point(a, b)) < 30.0 and edge.distance(Point(c, d)) < 30.0:
                    out.append(LineString([(a, b), (c, d)]).buffer(hy + 15.0, cap_style=2))
    walls = unary_union(out) if out else Polygon()
    # not the last metre and a half at a ramp's two mouths: a walk that leaves a stair and turns passes the wall's end
    mouths = unary_union([Point(q).buffer(r["w"] / 2.0 + 260.0) for r in gen.ramps() for q in (r["a"], r["b"])])
    return walls.difference(mouths)


ON_AXIS_WIDE = ("potting_terrace_walk",)   # the seventh reader: "arrives about 55 degrees off the ramp axis at the ramp's foot corner"


def axes(gen):
    """(id, end a, end b, infantry-only) of every gate and ramp: the line a path through it has to follow."""
    out = []
    for f in gen.spec["features"]:
        if f["kind"] == "gate":
            t = math.radians(f["bearing"])
            ux, uy, h = math.cos(t), math.sin(t), f["length"] / 2.0
            x, y = f["at"]
            out.append((f["id"], (x - ux * h, y - uy * h), (x + ux * h, y + uy * h), f["width"] <= 400.0))
        elif f["kind"] == "ramp":
            (ax, ay), (bx, by) = f["ends"]
            out.append((f["id"], (ax, ay), (bx, by), f["width"] <= 400.0))
    return out


def join_ends(net, gen=None):
    """Joints with the aisles, after two readers who saw only pictures (2026-12-11):
    - an aisle that stops just short of a cross aisle (a round cap a few metres before it) runs on to its centre line;
    - a footpath that reaches an aisle turns square onto it 3 m before the edge (an oblique strip cut by the aisle's
      edge showed as a red point beside it) and ends on the centre line, under the aisle's slabs;
    - two footpaths that reach one aisle from opposite sides within 7 m of each other meet it at the same spot."""
    from shapely.ops import substring
    aisles = [p for p in net if p["kind"] == "aisle"]
    for p in aisles:
        pts = list(p["line"].coords)
        for at_end in (False, True):
            e, q = (pts[-1], pts[-2]) if at_end else (pts[0], pts[1])
            ln = math.hypot(e[0] - q[0], e[1] - q[1]) or 1.0
            ux, uy = (e[0] - q[0]) / ln, (e[1] - q[1]) / ln
            best = None
            for a in aisles:
                if a is p or a["line"].distance(Point(e)) <= 30.0:
                    continue
                hit = LineString([e, (e[0] + ux * 1800.0, e[1] + uy * 1800.0)]).intersection(a["line"])
                if hit.is_empty:
                    continue
                cand = min(getattr(hit, "geoms", [hit]), key=lambda g: g.distance(Point(e)))
                if cand.geom_type == "Point" and cand.distance(Point(e)) > 5.0 and (best is None or cand.distance(Point(e)) < best[0]):
                    best = (cand.distance(Point(e)), (cand.x, cand.y), a["id"])
            if best:
                if at_end:
                    pts.append(best[1])
                else:
                    pts.insert(0, best[1])
                p.setdefault("joined", []).append((best[2], round(best[0])))
        p["line"] = LineString(pts)
    # ---- footpaths (round 3b, after the fourth reader: twelve joints with slanted or pointed ends) ----------------
    # A footpath's end is an anchor: on an aisle it is the aisle's own normal through a station on a straight stretch
    # (never on a bend: the kerb curves there and cuts the strip at a slant), on a stair it is the stair's axis from
    # its end. The anchor leg is OUT long outside the kerb / the stair, so that after the fillet a full path width
    # still runs straight where the eye judges it. Two footpaths from opposite sides share one station.
    OUT = 700.0
    verts = {id(a["line"]): [a["line"].project(Point(q)) for q in a.get("raw", [])] for a in aisles}
    solid = walls_ = None
    if gen is not None:
        open_ = unary_union([drawn.buffer(140.0) for _built, drawn, _oid, _inf in gen.openings()])
        solid = unary_union([LineString([(a, b), (c, d)]).buffer(hy + 25.0) for a, b, c, d, hy in gen.runs] + list(gen.statics)).difference(open_)
        walls_ = side_walls(gen)
        solid = unary_union([solid, walls_])

    def unit(aline, st):
        f0, f1 = aline.interpolate(max(0.0, st - 50.0)), aline.interpolate(min(aline.length, st + 50.0))
        tl = math.hypot(f1.x - f0.x, f1.y - f0.y) or 1.0
        return (f1.x - f0.x) / tl, (f1.y - f0.y) / tl

    def bend(aline, st, span=FOOT_W / 2.0 + 260.0):
        if not span < st < aline.length - span:
            return 0.0
        t0, n0, t1 = aline.interpolate(st - span), aline.interpolate(st), aline.interpolate(st + span)
        return abs((math.degrees(math.atan2(t1.y - n0.y, t1.x - n0.x) - math.atan2(n0.y - t0.y, n0.x - t0.x)) + 180.0) % 360.0 - 180.0)

    def turn_sign(aline, st, span=FOOT_W / 2.0 + 260.0):
        if not span < st < aline.length - span:
            return 0.0
        t0, n0, t1 = aline.interpolate(st - span), aline.interpolate(st), aline.interpolate(st + span)
        return (n0.x - t0.x) * (t1.y - n0.y) - (n0.y - t0.y) * (t1.x - n0.x)

    def straight(aline, st, side=0, free=None):
        """The station a footpath may use: where it is if the aisle is straight there; the apex of a bend within
        4.5 m (the kerb is the same on both sides of the path there: a slight bend from either side, a corner up to
        APEX_OUT from its outside); else the nearest straight stretch. `free(station)` says no where a ramp's side
        wall stands between the walk and the lane."""
        ok = free or (lambda _st: True)
        if bend(aline, st) <= 3.0 and ok(st):
            return st
        for v in sorted(verts.get(id(aline), []), key=lambda v: abs(v - st)):
            outside = side != 0 and turn_sign(aline, v) * side < 0.0
            if abs(v - st) <= (900.0 if outside else 450.0) and bend(aline, v) <= (APEX_OUT if outside else APEX_MAX) and ok(v):
                return v
        for off in sorted(np_range(2600.0, 100.0), key=abs):
            if 0.0 <= st + off <= aline.length and bend(aline, st + off) <= 3.0 and ok(st + off):
                return st + off
        return st

    joins, end_on = [], {}
    for p in net:
        if p["kind"] != "foot" or p.get("closed"):
            continue
        for at_end in (False, True):
            line = p["line"] if at_end else LineString(list(p["line"].coords)[::-1])
            e = Point(line.coords[-1])
            near = [(a["line"].distance(e), i) for i, a in enumerate(aisles) if a["line"].distance(e) <= a["width"] / 2.0 + 250.0]
            if not near:
                continue
            a = aisles[min(near)[1]]
            lim, d = a["width"] / 2.0 + 300.0, line.length
            while d >= max(100.0, line.length - 1500.0) and a["line"].distance(line.interpolate(d)) < lim:
                d -= 20.0
            if d < max(100.0, line.length - 1500.0):
                continue                                              # runs along the aisle: leave it
            t = line.interpolate(d)
            st = a["line"].project(t)
            if st < 60.0 or st > a["line"].length - 60.0:
                # beyond the aisle's end: the footpath carries the aisle's own axis on (the spoke from the specimen's
                # loop continues the north lane across the cross lane)
                ac = list(a["line"].coords)
                e0, e1 = (ac[0], ac[1]) if st < 60.0 else (ac[-1], ac[-2])
                el = math.hypot(e0[0] - e1[0], e0[1] - e1[1]) or 1.0
                ox, oy = (e0[0] - e1[0]) / el, (e0[1] - e1[1]) / el
                end_on[(p["id"], at_end)] = (e0, (e0[0] + ox * (AISLE_W / 2.0 + OUT), e0[1] + oy * (AISLE_W / 2.0 + OUT)))
                p.setdefault("joined", []).append((a["id"], "carries its axis on"))
                continue
            tx, ty = unit(a["line"], st)
            f0 = a["line"].interpolate(st)
            side = tx * (t.y - f0.y) - ty * (t.x - f0.x)
            sd = 1 if side > 0 else -1

            def free(s_, a=a, sd=sd):
                if solid is None:
                    return True
                n = a["line"].interpolate(s_)
                ux_, uy_ = unit(a["line"], s_)
                leg = LineString([(n.x, n.y), (n.x - uy_ * sd * (a["width"] / 2.0 + 300.0), n.y + ux_ * sd * (a["width"] / 2.0 + 300.0))])
                return not leg.intersects(walls_)
            joins.append({"p": p, "at_end": at_end, "a": a, "station": straight(a["line"], st, sd, free), "side": sd})
    for i, j in enumerate(joins):
        for k in joins[i + 1:]:
            if j["a"] is k["a"] and j["side"] != k["side"] and abs(j["station"] - k["station"]) < 700.0:
                j["station"] = k["station"] = straight(j["a"]["line"], (j["station"] + k["station"]) / 2.0)
    anchors = dict(end_on)                                            # (path id, at_end) -> (inner point, turn point)
    for j in joins:
        a = j["a"]
        n = a["line"].interpolate(j["station"])
        tx, ty = unit(a["line"], j["station"])
        nx, ny = -ty * j["side"], tx * j["side"]
        lim = a["width"] / 2.0 + OUT
        anchors[(j["p"]["id"], j["at_end"])] = ((n.x, n.y), (n.x + nx * lim, n.y + ny * lim))
        j["p"].setdefault("stations", []).append((a["id"], j["station"], j["side"], (n.x, n.y), (nx, ny)))
        j["p"].setdefault("joined", []).append((a["id"], "station %.0f" % j["station"]))
    soft = set()                                                      # stair legs: given up where they cannot be had
    if gen is not None:                                               # stairs and gates: the last leg on their axis
        ways_ = [w for w in axes(gen) if w[3]]
        for p in net:
            if p["kind"] != "foot" or p.get("closed"):
                continue
            # the 5 m stairs only for the walks named in ON_AXIS_WIDE: the cover keeps off the paths, so every walk
            # that moves re-rolls the cover around it (all 13 walks at once took 29 cover pieces off the map)
            ways = axes(gen) if p["id"] in ON_AXIS_WIDE else ways_
            for at_end in (False, True):
                if (p["id"], at_end) in anchors:
                    continue
                ln_ = p["line"] if at_end else LineString(list(p["line"].coords)[::-1])
                e = ln_.coords[-1]
                back = ln_.interpolate(max(0.0, ln_.length - 1200.0))
                best = None
                for wid, wa, wb, _inf in ways:
                    seg = LineString([wa, wb])
                    dm = seg.distance(Point(e))
                    if dm <= 600.0 and (best is None or dm < best[0]):
                        best = (dm, wa, wb, wid)
                if best and LineString([best[1], best[2]]).distance(back) < 80.0 and LineString([best[1], best[2]]).distance(ln_.interpolate(max(0.0, ln_.length - 400.0))) < 80.0:
                    best = None                                        # it comes along the stair itself: on its axis already
                if best:
                    _dm, wa, wb, wid = best
                    soft.add((p["id"], at_end))
                    # the end the path comes from is the near one; the path runs on to the far one
                    near, far = (wa, wb) if math.hypot(wa[0] - back.x, wa[1] - back.y) < math.hypot(wb[0] - back.x, wb[1] - back.y) else (wb, wa)
                    ln = math.hypot(near[0] - far[0], near[1] - far[1]) or 1.0
                    ox, oy = (near[0] - far[0]) / ln, (near[1] - far[1]) / ln
                    inner = far if math.hypot(e[0] - far[0], e[1] - far[1]) < math.hypot(e[0] - near[0], e[1] - near[1]) else near
                    anchors[(p["id"], at_end)] = (inner, (near[0] + ox * OUT, near[1] + oy * OUT))
                    p.setdefault("joined", []).append((wid, "on its axis"))
    def shorter(anchor, f):
        inner, turn = anchor
        ln = math.hypot(turn[0] - inner[0], turn[1] - inner[1]) or 1.0
        keep = max(ln - OUT * (1.0 - f), 200.0)
        return inner, (inner[0] + (turn[0] - inner[0]) * keep / ln, inner[1] + (turn[1] - inner[1]) * keep / ln)

    for p in net:
        b0, b1 = anchors.get((p["id"], False)), anchors.get((p["id"], True))
        if not b0 and not b1:
            continue
        line = p["line"]
        best = None
        # a shorter straight leg where the full one meets a wall; and where the straight-on approach to a stair cannot
        # be had (it would cut the stair's own side wall, or squeeze the leg onto the lane at the other end), the walk
        # keeps its drawn end there: a landing beside the stair's head
        plain = (None if (p["id"], False) in soft else b0, None if (p["id"], True) in soft else b1)
        tries = [(b0, b1, 1.0)] + ([plain + (1.0,)] if plain != (b0, b1) and (plain[0] or plain[1]) else [])
        tries += [(b0, b1, f) for f in (0.75, 0.55, 0.4)]
        for c0, c1, f in tries:
            a0, a1 = (shorter(c0, f) if c0 else None), (shorter(c1, f) if c1 else None)

            def cut(anchor, rev):
                """How far along the line (from this end) the old path is given up for the anchor leg: where it is
                past the turn point as seen from the anchor, and a fillet's length from it."""
                ln_ = LineString(list(line.coords)[::-1]) if rev else line
                inner, turn = anchor
                ul = math.hypot(turn[0] - inner[0], turn[1] - inner[1]) or 1.0
                ux, uy = (turn[0] - inner[0]) / ul, (turn[1] - inner[1]) / ul
                most = ln_.length * (0.5 if (a0 and a1) else 1.0) - 60.0
                d = 0.0
                while d < min(most, 4200.0):
                    q = ln_.interpolate(d)
                    if (q.x - turn[0]) * ux + (q.y - turn[1]) * uy >= 200.0 and math.hypot(q.x - turn[0], q.y - turn[1]) >= 420.0:
                        break
                    d += 20.0
                return d

            d0 = cut(a0, False) if a0 else 0.0
            d1 = line.length - (cut(a1, True) if a1 else 0.0)
            mid = list(substring(line, d0, d1).coords) if d1 - d0 > 40.0 else []
            head = [a0[0], a0[1]] if a0 else []
            tail = [a1[1], a1[0]] if a1 else []
            if len(mid) >= 4:
                left = fillet(head + mid[:2], FILLET["foot"]) if head else mid[:2]
                right = fillet(mid[-2:] + tail, FILLET["foot"]) if tail else mid[-2:]
                pts = left + mid[2:-2] + right
            else:
                pts = fillet(head + mid + tail, FILLET["foot"])
            clean = [pts[0]]
            for q in pts[1:]:
                if math.hypot(q[0] - clean[-1][0], q[1] - clean[-1][1]) > 1.0:
                    clean.append(q)
            if len(clean) < 2:
                continue
            new = LineString(clean)
            bad = new.buffer(p["width"] / 2.0).intersection(solid).area if solid is not None else 0.0
            if walls_ is not None and new.intersection(walls_).length > 20.0:
                bad += 1.0e6                                           # through a stair's side wall
            if best is None or bad < best[0] - 1.0:
                best = (bad, new)
            if bad <= 2500.0:
                break
        if best:
            p["line"] = best[1]
    # a footpath that runs on across an aisle crosses it square: a straight path 12 degrees off square came out the
    # far edge 2 m along, and a reader of the pictures took the two halves for two paths that miss each other. The
    # dome's ring walk too (its crossings at the two hall gates were seen as a sidestep), on a station where the
    # square piece keeps off blocked ground.
    for p in net:
        if p["kind"] != "foot":
            continue
        done_at = []                                                  # crossings dealt with: (aisle id, point)
        if p.get("closed"):
            # a ring's seam lay on the lane at the east gate, where a crossing counts as "an end" and was left as it
            # was: start the ring where it is furthest from every aisle
            ring = list(p["line"].coords)[:-1]
            far = max(range(len(ring)), key=lambda i: min(a["line"].distance(Point(ring[i])) for a in aisles))
            ring = ring[far:] + ring[:far]
            p["line"] = LineString(ring + [ring[0]])
            # where the ring walk shares its ground with a lane for more than two lane widths (the corridor behind
            # each hall gate, between the dome's wall and the baffle), it joins the lane square, runs with it and
            # leaves it square: sliding in under the slabs at 45 degrees it read as a path cut off at a slant
            for a in aisles:
                for _again in range(3):
                    line = p["line"]
                    inside = line.intersection(a["line"].buffer(a["width"] / 2.0 - 30.0))
                    parts = [q for q in getattr(inside, "geoms", [inside]) if q.geom_type == "LineString" and q.length > 2.0 * a["width"]]
                    parts = [q for q in parts if not any(k[0] == a["id"] and q.distance(Point(k[1])) < 600.0 for k in done_at)]
                    if not parts:
                        break
                    part = max(parts, key=lambda q: q.length)
                    d0, d1 = sorted((line.project(Point(part.coords[0])), line.project(Point(part.coords[-1]))))
                    if d0 < 2600.0 or d1 > line.length - 2600.0:
                        done_at.append((a["id"], part.coords[0]))
                        continue

                    def leg(d, before):
                        """The square leg at the lane's edge nearest the walk's point at d: (station, kerb point, centre
                        point, outer point), or None."""
                        here = line.interpolate(d)
                        st0 = a["line"].project(here)
                        o = line.interpolate(d - 900.0 if before else d + 900.0)
                        # the stations named in RING_LEGS first (the corridor is too tight to search: the nearest
                        # straight station put a leg through the gate), then the nearest straight one; a full
                        # 7 m leg before a short one
                        named = [a["line"].project(Point(x * 100.0, y * 100.0)) for x, y in RING_LEGS.get(a["id"], ())
                                 if math.hypot(x * 100.0 - here.x, y * 100.0 - here.y) < 3500.0]
                        named.sort(key=lambda v: abs(v - st0))
                        for fs in ((1.0, 0.75), (0.55, 0.4)):
                            for st in named[:1] + [st0 + off for off in sorted(np_range(2500.0, 100.0), key=abs)]:
                                if not 300.0 < st < a["line"].length - 300.0 or bend(a["line"], st, FOOT_W / 2.0 + 200.0) > 3.0:
                                    continue
                                g = a["line"].interpolate(st)
                                tx, ty = unit(a["line"], st)
                                sd = 1.0 if (o.x - g.x) * -ty + (o.y - g.y) * tx > 0 else -1.0
                                nx, ny = -ty * sd, tx * sd
                                for f in fs:
                                    lim = a["width"] / 2.0 + OUT * f
                                    out_ = (g.x + nx * lim, g.y + ny * lim)
                                    body_ = LineString([(g.x + nx * a["width"] / 2.0, g.y + ny * a["width"] / 2.0), out_]).buffer(p["width"] / 2.0)
                                    if solid is None or body_.intersection(solid).area <= 2500.0:
                                        return st, (g.x, g.y), out_, lim, sd, (nx, ny)
                        return None

                    l0, l1 = leg(d0, True), leg(d1, False)
                    if os.environ.get("GH_RING_DEBUG"):
                        print("RING", a["id"], "part", [tuple(round(v / 100.0, 1) for v in part.coords[0]), tuple(round(v / 100.0, 1) for v in part.coords[-1])], round(part.length / 100.0, 1),
                              "legs", [(round(l[0]), tuple(round(v / 100.0, 1) for v in l[1]), tuple(round(v / 100.0, 1) for v in l[2])) if l else None for l in (l0, l1)])
                    if not l0 or not l1 or abs(l1[0] - l0[0]) < 2.0 * a["width"]:
                        done_at.append((a["id"], part.coords[0]))
                        p.setdefault("waived", []).append((a["id"], round(a["line"].project(Point(part.coords[0])))))
                        continue
                    # give the old walk up a fillet's length before the outer point of each leg, as seen along the walk
                    # the walk leaves its old line well before the leg (25 m, or less where that meets a wall) and swings
                    # over to the leg's outer point: given up only 4 m before, it hugged the wall and came in on a hook
                    lo, hi = sorted((l0[0], l1[0]))
                    along = list(substring(a["line"], lo, hi).coords)
                    if l0[0] > l1[0]:
                        along = along[::-1]
                    lane_body = a["line"].buffer(a["width"] / 2.0)
                    new = None
                    for lead in (2500.0, 1800.0, 1200.0, 800.0, 420.0):
                        c0 = min(line.project(Point(l0[2])), d0) - lead
                        c1 = max(line.project(Point(l1[2])), d1) + lead
                        head, tail = list(substring(line, 0.0, max(c0, 60.0)).coords), list(substring(line, min(c1, line.length - 60.0), line.length).coords)
                        if len(head) < 2 or len(tail) < 2:
                            continue
                        # (a 4.2 m turn onto the leg (7 m and 5 m left it 12 and 7 degrees off square at the kerb): at 3.2 m the 65 degree turn under a dome rib read as "the brick path
                        # jogs sideways by about its own width", two of three readers, sixteenth pass 2026-12-12)
                        m_in = fillet([head[-2], head[-1], l0[2], l0[1]], RING_LEG_FILLET)
                        m_out = fillet([l1[1], l1[2], tail[0], tail[1]], RING_LEG_FILLET)
                        pts = head[:-2] + m_in + along[1:-1] + m_out + tail[2:]
                        clean = [pts[0]]
                        for q in pts[1:]:
                            if math.hypot(q[0] - clean[-1][0], q[1] - clean[-1][1]) > 1.0:
                                clean.append(q)
                        clean[-1] = clean[0]
                        cand = LineString(clean)
                        swing = LineString(m_in).union(LineString(m_out)).buffer(p["width"] / 2.0).difference(lane_body)
                        if solid is None or swing.intersection(solid).area <= 2500.0:
                            new = cand
                            break
                    if new is None:
                        done_at.append((a["id"], part.coords[0]))
                        p.setdefault("waived", []).append((a["id"], round(l0[0])))
                        continue
                    p["line"] = new
                    for l in (l0, l1):
                        p.setdefault("stations", []).append((a["id"], l[0], l[4], l[1], l[5]))
                        p.setdefault("with_lane", []).append((a["id"], l[0]))
                        done_at.append((a["id"], l[1]))
                    done_at.append((a["id"], part.coords[0]))
                    done_at.append((a["id"], part.coords[-1]))
                    p.setdefault("joined", []).append((a["id"], "runs with the lane from station %.0f to %.0f" % (l0[0], l1[0])))
        for _round in range(12):
            line, todo = p["line"], None
            for a in aisles:
                hit = line.intersection(a["line"])
                for g in getattr(hit, "geoms", [hit]):
                    if g.is_empty or g.geom_type != "Point":
                        continue
                    if any(k[0] == a["id"] and math.hypot(g.x - k[1][0], g.y - k[1][1]) < 150.0 for k in done_at):
                        continue
                    if any(w[0] == a["id"] for w in p.get("with_lane", ())):
                        sts = sorted(w[1] for w in p["with_lane"] if w[0] == a["id"])
                        if sts[0] - 60.0 <= a["line"].project(g) <= sts[-1] + 60.0:
                            continue                                  # on the stretch it shares with the lane
                    d, lim = line.project(g), a["width"] / 2.0 + OUT
                    reach = lim + 420.0
                    if d < reach + 60.0 or d > line.length - reach - 60.0:
                        continue                                      # an end on the aisle: anchored above
                    st = a["line"].project(g)
                    tx, ty = unit(a["line"], st)
                    q0, q1 = line.interpolate(d - 40.0), line.interpolate(d + 40.0)
                    along = abs((q1.x - q0.x) * tx + (q1.y - q0.y) * ty) / 80.0
                    skew = math.degrees(math.asin(min(1.0, along)))
                    for dd in (-(a["width"] / 2.0 + p["width"] / 2.0), a["width"] / 2.0 + p["width"] / 2.0):
                        # the same over the whole crossing: a walk that is square on the centre line and turns under
                        # the slabs comes out of the far kerb at a slant
                        r0, r1 = line.interpolate(d + dd - 40.0), line.interpolate(d + dd + 40.0)
                        skew = max(skew, math.degrees(math.asin(min(1.0, abs((r1.x - r0.x) * tx + (r1.y - r0.y) * ty) / 80.0))))
                    if skew > 3.0 or bend(a["line"], st) > 3.0:
                        if todo is None:
                            todo = (a, d, st, skew, g)
                    else:
                        s0 = 1 if (q0.x - g.x) * -ty + (q0.y - g.y) * tx > 0 else -1
                        p.setdefault("stations", []).extend([(a["id"], st, s0, (g.x, g.y), (-ty * s0, tx * s0)),
                                                             (a["id"], st, -s0, (g.x, g.y), (ty * s0, -tx * s0))])
                        done_at.append((a["id"], (g.x, g.y)))
            if todo is None:
                break
            a, d, st0, skew, g0 = todo
            lim = a["width"] / 2.0 + OUT
            reach = lim + 420.0
            done = False
            for off in (sorted(np_range(1200.0, 150.0), key=abs) if skew <= SQUARE_MAX else []):
                st = straight(a["line"], st0 + off) if off == 0.0 else st0 + off
                if not 0.0 < st < a["line"].length or bend(a["line"], st) > 3.0:
                    continue
                g = a["line"].interpolate(st)
                tx, ty = unit(a["line"], st)
                nx, ny = -ty, tx
                head, tail = list(substring(line, 0.0, d - reach).coords), list(substring(line, d + reach, line.length).coords)
                if len(head) < 2 or len(tail) < 2:
                    break
                s0 = 1 if (head[-1][0] - g.x) * nx + (head[-1][1] - g.y) * ny > 0 else -1
                p1, p2 = (g.x + nx * s0 * lim, g.y + ny * s0 * lim), (g.x - nx * s0 * lim, g.y - ny * s0 * lim)
                mid = fillet([head[-2], head[-1], p1, p2, tail[0], tail[1]], FILLET["foot"])
                if solid is not None and LineString(mid).buffer(p["width"] / 2.0).intersection(solid).area > 2500.0:
                    continue
                pts = head[:-2] + mid + tail[2:]
                if p.get("closed"):
                    pts[-1] = pts[0]
                p["line"] = LineString(pts)
                p.setdefault("stations", []).extend([(a["id"], st, s0, (g.x, g.y), (nx * s0, ny * s0)),
                                                     (a["id"], st, -s0, (g.x, g.y), (-nx * s0, -ny * s0))])
                p.setdefault("joined", []).append((a["id"], "square crossing"))
                done_at.append((a["id"], (g.x, g.y)))
                done = True
                break
            if not done:
                # too far off square for a jog (a ring walk that meets the lane at 30 to 45 degrees would need a hook of
                # 10 m): the walk runs straight on across the lane instead, the two halves in one line
                r2 = min(2600.0, (a["width"] / 2.0) / max(0.5, math.cos(math.radians(skew))) + p["width"] + 300.0)
                if r2 + 80.0 < d < line.length - r2 - 80.0:
                    head, tail = list(substring(line, 0.0, d - r2).coords), list(substring(line, d + r2, line.length).coords)
                    if len(head) >= 2 and len(tail) >= 2:
                        mid = fillet([head[-2], head[-1], tail[0], tail[1]], FILLET["foot"])
                        if solid is None or LineString(mid).buffer(p["width"] / 2.0).intersection(solid).area <= 2500.0:
                            pts = head[:-2] + mid + tail[2:]
                            if p.get("closed"):
                                pts[-1] = pts[0]
                            p["line"] = LineString(pts)
                            p.setdefault("joined", []).append((a["id"], "straight across, %.0f degrees off square" % skew))
                            done = True
                hit = p["line"].intersection(a["line"])
                near = [q for q in getattr(hit, "geoms", [hit]) if not q.is_empty and q.geom_type == "Point"]
                g1 = min(near, key=lambda q: q.distance(g0)) if near else g0
                done_at.append((a["id"], (g1.x, g1.y)))
                if not done:
                    p.setdefault("waived", []).append((a["id"], round(st0)))
    # the dome's gate lanes end at the ring walk's outer edge, and the walk runs on unbroken in front of them: a lane
    # that crossed the walk and stopped a metre later read as "a blunt stub", four gates done four different ways
    rings = [p for p in net if p["kind"] == "foot" and p.get("closed")]
    for a in net:
        if a["kind"] != "aisle" or a.get("road"):
            continue
        for ring in rings:
            for at_end in (False, True):
                line = a["line"] if at_end else LineString(list(a["line"].coords)[::-1])
                e = Point(line.coords[-1])
                if ring["line"].distance(e) > 900.0:
                    continue
                pts = list(line.coords)
                ul = math.hypot(pts[-1][0] - pts[-2][0], pts[-1][1] - pts[-2][1]) or 1.0
                ux, uy = (pts[-1][0] - pts[-2][0]) / ul, (pts[-1][1] - pts[-2][1]) / ul
                longer = LineString(pts + [(pts[-1][0] + ux * 1500.0, pts[-1][1] + uy * 1500.0)])
                hit = longer.intersection(ring["line"])
                near = [q for q in getattr(hit, "geoms", [hit]) if not q.is_empty and q.geom_type == "Point"]
                if not near:
                    continue
                dc = min(longer.project(q) for q in near)
                stop = dc - (ring["width"] / 2.0 + 0.175 * a["width"] - 25.0)   # the strip's flat end: 25 cm under the walk's edge
                if stop < 300.0:
                    continue
                new = list(substring(longer, 0.0, stop).coords)
                a["line"] = LineString(new if at_end else new[::-1])
                a.setdefault("joined", []).append((ring["id"], "ends at its outer edge"))


SQUARE_MAX = 25.0                       # degrees: a crossing further off square than this runs straight across instead
APEX_MAX = 25.0                         # degrees: a footpath may meet an aisle on the apex of a bend up to this
APEX_OUT = 80.0                         # ... and on the outside of a corner up to this (head-on to the rounded kerb)


def np_range(most, step):
    out, v = [0.0], step
    while v <= most:
        out += [v, -v]
        v += step
    return out


def placed_net():
    """The network the cover and the room pieces were placed against (gh_paths_placed.json), or None."""
    import json
    import os
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "gh_paths_placed.json")
    if not os.path.exists(path):
        return None
    with open(path) as f:
        data = json.load(f)
    return [{"id": q["id"], "room": q.get("room", ""), "kind": q["kind"], "width": float(q["width"]),
             "line": LineString([tuple(c) for c in q["points"]]), "closed": q["points"][0] == q["points"][-1]} for q in data["paths"]]


def surface(net, kinds=("aisle", "foot"), pad=0.0):
    return unary_union([p["line"].buffer(p["width"] / 2.0 + pad, cap_style=2 if p["kind"] == "rail" else 1)
                        for p in net if p["kind"] in kinds])


ROUND_YARDS = True      # (2026-12-12) a round start yard; False = the hexagon with its shoulders
APRON_NOTES = []        # (start x, y, lane id, degrees off its face's normal, cm beside the face's middle): see aprons()


def aprons(net, starts, reach=3000.0, apothem=1500.0):         # (a side of 17.3 m; with 10 m sides the lanes filled two faces
                                                               # and the rest read as "overshoots ... leads nowhere", tenth reader)
    """A paved hexagonal yard where two aisles end together at a start (the HQ stands on it). The two lanes leave the
    spot some 50 degrees apart: their flat strip ends crossed there in a ragged spur (seventh reader), a pad turned to
    their bisector read as an arrowhead (eighth), a square one as "a deliberately drawn box ... the lanes meet it
    off-centre and at odd angles" (ninth). A hexagon has a face every 60 degrees: centred where the two lanes' axes
    cross and turned so that each lane leaves through the middle of a face, square to it. Returns [(end a, end b,
    width)]: three strips per yard, each as long as the hexagon is wide and one side wide. APRON_NOTES holds how far
    each lane is off its face (build_paths makes more than 10 degrees or 1 m an issue)."""
    del APRON_NOTES[:]
    out = []
    ends = []
    for p in net:
        if p["kind"] != "aisle" or p.get("closed"):
            continue
        c = list(p["line"].coords)
        for e, nb in ((c[0], c[1]), (c[-1], c[-2])):
            ln = math.hypot(nb[0] - e[0], nb[1] - e[1]) or 1.0
            ends.append((e, ((nb[0] - e[0]) / ln, (nb[1] - e[1]) / ln), p["width"], p["id"]))
    for sx, sy in starts:
        near = [q for q in ends if math.hypot(q[0][0] - sx, q[0][1] - sy) < reach]
        if len(near) != 2:
            continue
        (cx, cy), base, face1 = yard_faces([(q[0], q[1]) for q in near])
        step = face1 - base
        side = 2.0 * apothem / math.sqrt(3.0)
        h = apothem - max(70.0, 0.35 * side) / 2.0                     # the strip grows by that much, see build_paths
        # round, not hexagonal (2026-12-12: the hexagon's free corners read as "a sharp pointed tip ... aimed at
        # nothing", two of three blind readers at each yard): twelve strips 15 degrees apart make a 24-sided yard
        # (165 degree corners); the lanes still enter on the old faces' axes, square to the rim
        seg = 2.0 * apothem * math.tan(math.radians(7.5)) + 40.0
        for k in range(12):
            ang = base + k * math.radians(15.0)
            ux, uy = math.cos(ang), math.sin(ang)
            out.append(((cx - ux * h, cy - uy * h), (cx + ux * h, cy + uy * h), seg))
        if ROUND_YARDS:
            for (e, u, _w, pid), face in ((near[0], base), (near[1], base + step)):
                APRON_NOTES.append((sx, sy, pid, abs(math.degrees((math.atan2(u[1], u[0]) - face + math.pi) % (2.0 * math.pi) - math.pi)), 0.0))
            continue
        # A lane is 10 m wide, a face 17.3: 3.6 m of face stood either side of each mouth ("notch", "soil tooth ... look
        # like overlap, not design", "small square teeth ... slightly fussy", twelfth and thirteenth readers). The two
        # neighbouring faces run on, each along its own line, until they meet the lane's kerbs (6.3 m out): no shoulder,
        # and every edge of the yard lies on one of the hexagon's six lines.
        for (_e, _u, w, _pid), face in ((near[0], base), (near[1], base + step)):
            fx, fy = math.cos(face), math.sin(face)
            sh = (side - w) / 2.0
            if sh < 60.0:
                continue
            for sgn in (1.0, -1.0):
                tx, ty = -fy * sgn, fx * sgn                          # along the face, toward this corner
                c0 = (cx + fx * apothem + tx * side / 2.0, cy + fy * apothem + ty * side / 2.0)          # the corner
                k0 = (cx + fx * (apothem + sh * math.sqrt(3.0)) + tx * w / 2.0, cy + fy * (apothem + sh * math.sqrt(3.0)) + ty * w / 2.0)   # on the kerb
                ln = math.hypot(k0[0] - c0[0], k0[1] - c0[1])
                dx, dy = (k0[0] - c0[0]) / ln, (k0[1] - c0[1]) / ln
                wide = sh * math.sqrt(3.0) / 2.0 + 60.0               # the shoulder's far corner lies that far inside the line
                nx, ny = (-dy, dx) if (-dy * -tx + dx * -ty) > 0.0 else (dy, -dx)                       # toward the lane
                grow = max(70.0, 0.35 * wide) / 2.0
                out.append(((c0[0] + dx * grow + nx * wide / 2.0, c0[1] + dy * grow + ny * wide / 2.0),
                            (k0[0] - dx * grow + nx * wide / 2.0, k0[1] - dy * grow + ny * wide / 2.0), wide))
        for (e, u, _w, pid), face in ((near[0], base), (near[1], base + step)):
            off = abs(math.degrees((math.atan2(u[1], u[0]) - face + math.pi) % (2.0 * math.pi) - math.pi))
            fx, fy = math.cos(face), math.sin(face)
            # where the lane's axis crosses the face, beside the face's middle
            den2 = u[0] * fx + u[1] * fy
            tt = (apothem - ((e[0] - cx) * fx + (e[1] - cy) * fy)) / (den2 or 1.0)
            hx, hy = e[0] + u[0] * tt - cx, e[1] + u[1] * tt - cy
            APRON_NOTES.append((sx, sy, pid, off, abs(-hx * fy + hy * fx)))
    return out


def eased_body(p, step=25.0):
    """The outline of a lane whose width changes along it (a gap's neck, a taper): one shape whose two edges lie half
    the local width either side of the line, the width running evenly from the middle of one piece to the middle of
    the next. As a row of pieces with flat ends the 12.5 cm steps turned into teeth of 25 to 40 cm on the inside of a
    bend (the east gate). The paving strips keep their steps: 12.5 cm, less than a kerb stone is wide."""
    whole = p["line"]
    total = whole.length
    mids, at = [], 0.0
    for line, width in pieces(p):
        mids.append((at + line.length / 2.0, width))
        at += line.length
    first, last = mids[0][1], mids[-1][1]
    m0, m1 = max(70.0, 0.35 * first) / 2.0, max(70.0, 0.35 * last) / 2.0

    def wide(st):
        if st <= mids[0][0]:
            return first
        for (sa, wa), (sb, wb) in zip(mids[:-1], mids[1:]):
            if st <= sb:
                return wa + (wb - wa) * (st - sa) / ((sb - sa) or 1.0)
        return last

    def frame(st):
        st = min(max(st, 0.0), total)
        a, b = whole.interpolate(max(0.0, st - 40.0)), whole.interpolate(min(total, st + 40.0))
        ln = math.hypot(b.x - a.x, b.y - a.y) or 1.0
        q = whole.interpolate(st)
        return q.x, q.y, (b.x - a.x) / ln, (b.y - a.y) / ln

    left, right = [], []
    n = max(2, int(math.ceil(total / step)))
    sts = [-m0] + [total * k / n for k in range(n + 1)] + [total + m1]
    for st in sts:
        x, y, ux, uy = frame(st)
        if st < 0.0:
            x, y = x + ux * st, y + uy * st                           # the strip runs on straight past the line's end
        elif st > total:
            x, y = x + ux * (st - total), y + uy * (st - total)
        h = wide(st) / 2.0
        left.append((x - uy * h, y + ux * h))
        right.append((x + uy * h, y - ux * h))
    return Polygon(left + right[::-1]).buffer(0.0)


def kerb_surface(net, pads=()):
    """The paved shape as the decal strips draw it, for the kerb line: a strip ends flat, max(70, 0.35 x width) / 2
    past its line's end. The kerbs used to follow surface()'s round caps: at a lane's end they outlined a half circle
    that no paving filled ("a round outlined cap not filled with paving")."""
    from shapely.ops import substring
    shapes = []
    for p in net:
        if p["kind"] not in ("aisle", "foot"):
            continue
        whole = p["line"]
        total = whole.length
        at = 0.0
        if p.get("necks") and not p.get("closed"):
            shapes.append(eased_body(p))
            continue
        for line, width in pieces(p):
            s0, s1 = at, at + line.length
            at = s1
            # two pieces of one lane overlap 60 cm along the lane's own line: run on straight, a piece stood out of a
            # bend as a nib 0.5 to 0.9 m long ("kerb tooth"); only the path's own two ends run on straight
            pts = list((line if p.get("closed") else substring(whole, max(0.0, s0 - 60.0), min(total, s1 + 60.0))).coords)
            if not p.get("closed"):
                more = max(70.0, 0.35 * width) / 2.0
                for end, own in ((0, s0 < 1.0), (-1, s1 > total - 1.0)):
                    if not own:
                        continue
                    a, b = (pts[0], pts[1]) if end == 0 else (pts[-1], pts[-2])
                    ln = math.hypot(a[0] - b[0], a[1] - b[1]) or 1.0
                    far = more
                    e = (a[0] + (a[0] - b[0]) / ln * far, a[1] + (a[1] - b[1]) / ln * far)
                    pts = [e] + pts if end == 0 else pts + [e]
            shapes.append(LineString(pts).buffer(width / 2.0, cap_style=2))
    for a, b, width in pads:
        ln = math.hypot(b[0] - a[0], b[1] - a[1]) or 1.0
        more = max(70.0, 0.35 * width) / 2.0
        ux, uy = (b[0] - a[0]) / ln * more, (b[1] - a[1]) / ln * more
        shapes.append(LineString([(a[0] - ux, a[1] - uy), (b[0] + ux, b[1] + uy)]).buffer(width / 2.0, cap_style=2))
    out = unary_union(shapes)
    # The flat ends of short pieces in a tight bend, and a lane's end standing out of a junction, leave teeth and
    # cracks of 0.2 to 0.9 m in the outline ("kerb tooth"). The kerb line passes them: nothing narrower than 1.3 m
    # stands out of the outline and no crack under 0.6 m cuts into it (corners stay sharp: mitred).
    out = out.buffer(-65.0, join_style=2).buffer(65.0, join_style=2)
    return out.buffer(30.0, join_style=2).buffer(-30.0, join_style=2)     # (cracks only: a kerb round bare ground is worse)


def check(gen, net):
    """Problems of the network against the ground as built: (path id, what). Run after the walls, ramp sides and set
    pieces are built and before the cover (a path may not depend on where a cover piece landed)."""
    open_ = unary_union([drawn.buffer(140.0) for _built, drawn, _oid, _inf in gen.openings()])
    solid = unary_union([LineString([(a, b), (c, d)]).buffer(hy + 25.0) for a, b, c, d, hy in gen.runs] + list(gen.statics))
    solid = solid.difference(open_)
    out = []
    lines = {p["id"]: p["line"] for p in net}
    outside = [LineString(q["points"]) for q in gen.spec["paths"] if q["id"] in OUTSIDE]
    sides = side_walls(gen)
    for p in net:
        body = p["line"].buffer(p["width"] / 2.0)
        if p["kind"] == "foot":
            cut = p["line"].intersection(sides)                        # its centre line: a walk ON a stair runs between them
            if cut.length > 20.0:
                c = cut.centroid
                out.append((p["id"], "runs through a ramp's side wall near (%.0f, %.0f) m" % (c.x / 100.0, c.y / 100.0)))
        if p["kind"] == "aisle":
            cut = p["line"].intersection(solid)                        # its centre line through a standing wall
            if cut.length > 60.0:
                c = cut.centroid
            cut2 = p["line"].intersection(sides)
            if cut2.length > 20.0:
                c2 = cut2.centroid
                out.append((p["id"], "the lane runs through a ramp's side wall near (%.0f, %.0f) m" % (c2.x / 100.0, c2.y / 100.0)))
            if cut.length > 60.0:
                out.append((p["id"], "the lane's centre line runs %.1f m through a wall near (%.0f, %.0f) m" % (cut.length / 100.0, c.x / 100.0, c.y / 100.0)))
        if not p.get("road"):
            hit = body.intersection(solid)
            if hit.area > 2500.0:
                c = hit.centroid
                out.append((p["id"], "%.1f m2 on blocked ground near (%.0f, %.0f) m" % (hit.area / 1e4, c.x / 100.0, c.y / 100.0)))
        if p.get("closed") or p["kind"] == "rail":
            continue
        for end in (p["line"].coords[0], p["line"].coords[-1]):
            pt = Point(end)
            others = [ln for k, ln in lines.items() if k != p["id"]] + outside
            if min(pt.distance(ln) for ln in others) > 700.0 and not open_.contains(pt):
                if not p.get("road") and max(abs(end[0]), abs(end[1])) < float(gen.spec["bounds"]["half_size"]):   # (not: off the map's edge)
                    out.append((p["id"], "loose end at (%.0f, %.0f) m" % (end[0] / 100.0, end[1] / 100.0)))
    out += crossings(net)[1]
    out += [(pid, what + " at (%.0f, %.0f) m" % (xy[0] / 100.0, xy[1] / 100.0)) for pid, what, xy in eye_gate(gen, net)]
    return out


def crossings(net):
    """Footpaths that meet one aisle from opposite sides: (pairs, faults). Measured where a reader of the pictures
    measured, at the aisle's two edges: the stagger of the two paths along the aisle may not pass 30 cm, and each
    path must cross its edge square (within 3 degrees)."""
    aisles = {p["id"]: p for p in net if p["kind"] == "aisle"}
    ends = []
    for p in net:
        for aid, st, side, n, nrm in p.get("stations", []):
            a = aisles[aid]
            edge = a["line"].parallel_offset(a["width"] / 2.0, "left" if side > 0 else "right")
            hit = p["line"].intersection(edge)
            cand = [g for g in getattr(hit, "geoms", [hit]) if not g.is_empty and g.geom_type == "Point"]
            if not cand:
                continue
            g = min(cand, key=lambda q: q.distance(Point(n)))
            d = p["line"].project(g)
            q0, q1 = p["line"].interpolate(max(0.0, d - 40.0)), p["line"].interpolate(min(p["line"].length, d + 40.0))
            ln = math.hypot(q1.x - q0.x, q1.y - q0.y) or 1.0
            skew = math.degrees(math.asin(min(1.0, abs(((q1.x - q0.x) * -nrm[1] + (q1.y - q0.y) * nrm[0]) / ln))))
            ends.append((p["id"], aid, st, side, a["line"].project(g), skew, (g.x, g.y)))
    pairs, faults = [], []
    for pid, aid, st, side, at, skew, xy in ends:
        if skew > 3.0:
            faults.append((pid, "meets %s %.0f degrees off square at (%.0f, %.0f) m" % (aid, skew, xy[0] / 100.0, xy[1] / 100.0)))
    for i, e in enumerate(ends):
        for f in ends[i + 1:]:
            if e[1] == f[1] and e[3] != f[3] and abs(e[2] - f[2]) < 700.0:
                pairs.append((e[0], f[0], e[1], abs(e[4] - f[4])))
                if abs(e[4] - f[4]) > 30.0:
                    faults.append((e[0], "crosses %s %.0f cm beside %s" % (e[1], abs(e[4] - f[4]), f[0])))
    return pairs, faults


# A walk that meets a lane with a wall 4 m behind the joint: it stands square to the kerb for its first 1.2 m and then
# turns along the wall, where the gate asks every other walk for 3.6 m. Named here, written into Rounds.md before the
# read: the orchid rim walk reaches the court lane on the outside of the lane's corner at the west ramp's head, between
# the ramp's wall and the court's wall (the only ground there).
WALL_BEHIND = {("orchid_rim_walk", "orchid_court_lane")}


def eye_gate(gen, net, want=FOOT_W):
    """What a reader of the pictures sees at a joint, measured (the fourth reader listed twelve joints that
    `crossings` had passed: it sampled 40 cm at the kerb, the eye judges the strip over its own width).
    - a footpath that ends on an aisle: over one path width outside the aisle's kerb it runs square to the kerb
      (6 degrees), and the aisle is straight there or the path stands on the apex of a slight bend;
    - a footpath that crosses an aisle: square on both sides, the halves in line; or, where it is too far off square
      for that, straight across with both halves on one line (30 cm, 3 degrees);
    - a footpath end at a stair or gate: the last path width runs along its axis, on its centre line.
    Returns [(path id, what, (x, y))]."""
    out = []
    aisles = [p for p in net if p["kind"] == "aisle"]
    feet = [p for p in net if p["kind"] == "foot"]

    def bend_at(a, st, span):
        if not span < st < a["line"].length - span:
            return 0.0
        t0, n0, t1 = a["line"].interpolate(st - span), a["line"].interpolate(st), a["line"].interpolate(st + span)
        return abs((math.degrees(math.atan2(t1.y - n0.y, t1.x - n0.x) - math.atan2(n0.y - t0.y, n0.x - t0.x)) + 180.0) % 360.0 - 180.0)

    for p in feet:
        line = p["line"]
        seen = []
        for a in aisles:
            body = a["line"].buffer(a["width"] / 2.0)
            apex = [a["line"].project(Point(q)) for q in a.get("raw", [])]
            hit = line.intersection(body.exterior)
            for g in getattr(hit, "geoms", [hit]):
                if g.is_empty or g.geom_type != "Point":
                    continue
                if any(o is not a and o["line"].distance(g) < o["width"] / 2.0 - 20.0 for o in aisles):
                    continue                                          # under another aisle's slabs: not seen
                d = line.project(g)
                sgn = None
                for s_ in (1.0, -1.0):                                # which way is outside the aisle
                    q = line.interpolate(min(max(d + s_ * 60.0, 0.0), line.length))
                    if not body.contains(q) and abs(line.project(q) - d) > 30.0:
                        sgn = s_
                        break
                if sgn is None:
                    continue
                reach = min(want, (line.length - d) if sgn > 0 else d)
                if reach < 120.0:
                    continue
                st = a["line"].project(g)
                n0 = a["line"].interpolate(st)
                nl = math.hypot(g.x - n0.x, g.y - n0.y) or 1.0
                nx, ny = (g.x - n0.x) / nl, (g.y - n0.y) / nl           # the kerb's outward normal here
                worst = 0.0
                short = (p["id"], a["id"]) in WALL_BEHIND
                if short and (p["id"], a["id"]) not in [tuple(w) for w in p.setdefault("short_joints", [])]:
                    p["short_joints"].append((p["id"], a["id"]))
                for k in range(1 if short else 3):
                    q0, q1 = line.interpolate(d + sgn * reach * k / 3.0), line.interpolate(d + sgn * reach * (k + 1) / 3.0)
                    ln = math.hypot(q1.x - q0.x, q1.y - q0.y) or 1.0
                    worst = max(worst, math.degrees(math.acos(max(-1.0, min(1.0, ((q1.x - q0.x) * nx + (q1.y - q0.y) * ny) / ln)))))
                far = line.interpolate(d + sgn * reach)
                fl = math.hypot(far.x - g.x, far.y - g.y) or 1.0
                b = bend_at(a, st, want / 2.0 + 200.0)
                on_apex = any(abs(v - st) <= 60.0 for v in apex) and b <= APEX_MAX
                if not on_apex and b <= APEX_OUT:                      # head-on to the outside of a corner
                    for v in apex:
                        span = want / 2.0 + 260.0
                        if abs(v - st) <= 120.0 and span < v < a["line"].length - span:
                            t0, m0, t1 = a["line"].interpolate(v - span), a["line"].interpolate(v), a["line"].interpolate(v + span)
                            turn = (m0.x - t0.x) * (t1.y - m0.y) - (m0.y - t0.y) * (t1.x - m0.x)
                            tx_, ty_ = t1.x - t0.x, t1.y - t0.y
                            if turn * (tx_ * (g.y - m0.y) - ty_ * (g.x - m0.x)) < 0.0:
                                on_apex = True
                carried = False
                for o in aisles:                                       # opposite an aisle that ends here, on its axis
                    oc = list(o["line"].coords)
                    for e0, e1 in ((oc[0], oc[1]), (oc[-1], oc[-2])):
                        if o is a or math.hypot(e0[0] - g.x, e0[1] - g.y) > a["width"] + 200.0:
                            continue
                        el = math.hypot(e0[0] - e1[0], e0[1] - e1[1]) or 1.0
                        ox, oy = (e0[0] - e1[0]) / el, (e0[1] - e1[1]) / el
                        if abs((far.x - g.x) * -oy + (far.y - g.y) * ox) / fl < 0.052 and abs((g.x - e0[0]) * -oy + (g.y - e0[1]) * ox) <= 30.0:
                            carried = True
                if carried:
                    continue
                seen.append({"aisle": a["id"], "st": st, "d": d, "xy": (g.x, g.y), "worst": worst, "bend": b, "apex": on_apex,
                             "dir": ((far.x - g.x) / fl, (far.y - g.y) / fl)})
        inline = set()
        for i, e in enumerate(seen):                                   # the two halves of one footpath across one aisle
            for j, f in enumerate(seen):
                if j <= i or e["aisle"] != f["aisle"] or abs(e["d"] - f["d"]) > 2600.0:
                    continue
                if all(any(w[0] == q["aisle"] and abs(w[1] - q["st"]) < 60.0 for w in p.get("with_lane", ())) for q in (e, f)):
                    continue                                          # where the walk joins a lane and where it leaves it again
                dot = -(e["dir"][0] * f["dir"][0] + e["dir"][1] * f["dir"][1])
                turn = math.degrees(math.acos(max(-1.0, min(1.0, dot))))
                side = abs((f["xy"][0] - e["xy"][0]) * -e["dir"][1] + (f["xy"][1] - e["xy"][1]) * e["dir"][0])
                if turn <= 3.0 and side <= 30.0 and max(e["worst"], f["worst"]) <= 50.0:
                    inline.update((i, j))                             # straight across on one line
                elif abs(e["st"] - f["st"]) > 30.0:
                    out.append((p["id"], "halves %.0f cm apart across %s" % (abs(e["st"] - f["st"]), e["aisle"]), e["xy"]))
        for i, e in enumerate(seen):
            if i in inline:
                continue
            if e["worst"] > 6.0:
                out.append((p["id"], "meets %s %.0f degrees off square" % (e["aisle"], e["worst"]), e["xy"]))
            if e["bend"] > 6.0 and not e["apex"]:
                out.append((p["id"], "meets %s on a %.0f degree bend" % (e["aisle"], e["bend"]), e["xy"]))
        if p.get("closed"):
            continue
        for at_end in (False, True):                                   # an end at a stair or gate
            ln_ = line if at_end else LineString(list(line.coords)[::-1])
            e = Point(ln_.coords[-1])
            if any(a["line"].distance(e) <= a["width"] / 2.0 + 30.0 for a in aisles):
                continue                                              # ends under an aisle: judged at its kerb above
            for wid, wa, wb, inf in axes(gen):
                seg = LineString([wa, wb])
                if not inf or seg.distance(e) > 600.0:
                    continue
                ax, ay = wb[0] - wa[0], wb[1] - wa[1]
                al = math.hypot(ax, ay) or 1.0
                through = seg.distance(ln_.interpolate(max(0.0, ln_.length - seg.length))) < 60.0   # runs over it, or ends at its mouth
                q0 = ln_.interpolate(max(0.0, ln_.length - want - (seg.length if through else 0.0)))
                q1 = ln_.interpolate(max(0.0, ln_.length - seg.length)) if through else e
                ln = math.hypot(q1.x - q0.x, q1.y - q0.y) or 1.0
                skew = math.degrees(math.asin(min(1.0, abs(((q1.x - q0.x) * -ay + (q1.y - q0.y) * ax) / (ln * al)))))
                off = abs((e.x - wa[0]) * -ay + (e.y - wa[1]) * ax) / al
                if skew >= 80.0 and not through and min(math.hypot(e.x - wa[0], e.y - wa[1]), math.hypot(e.x - wb[0], e.y - wb[1])) < 250.0:
                    if wid not in p.setdefault("landings", []):
                        p["landings"].append(wid)                      # a landing square beside the stair's head
                    continue
                if skew > 6.0:
                    out.append((p["id"], "reaches %s %.0f degrees off its axis" % (wid, skew), (e.x, e.y)))
                elif off > 40.0:
                    out.append((p["id"], "reaches %s %.0f cm beside its centre line" % (wid, off), (e.x, e.y)))
                break
    return out
