"""Builds the ridge town on Ger_IntroMission from Saved/IntroTown/town_plan.json (exec'd in a throwaway editor through
rear/rear_cmd.py after rear_lib). Re-runnable: every step clears and respawns its own TOWN_<Step>_* actors in the
outliner folder IntroTown/...; the three sanded ruins that were already on the map keep their labels and are moved.

    exec(open(LIB).read()); exec(open(TOWN_BUILD).read()); build_all()   # terrain + everything
Steps: step_terrain, step_houses, step_stug, step_paths, step_stones, step_decals, step_props, step_edges,
step_foliage (re-seats detail-foliage instances on the new ground, clears them from shells and lanes).
The map is never saved here (see town_save.py).
"""
import array
import json
import math
import random

TOWN = 'D:/UE5Projects/RTS_Survival/Saved/IntroTown/'
TERRAIN = TOWN + 'terrain/'           # rear_lib reads TERRAIN at call time
FOLDER = 'IntroTown/'
with open(TOWN + 'town_plan.json', 'r', encoding='utf-8') as _h:
    PLAN = json.load(_h)
RECT = tuple(PLAN['rect'])
ENV = '/Game/RTS_Survival/Blueprints/Environment/'
SANDED = ENV + 'Desert/SandedHouses/BP_SandedHouse_'
PATHS = ENV + 'Splines/GroundPath/'
STONES = ENV + 'GroundStones/Meshes/SM_GS_'
ROCKS = ENV + 'Desert/DesertRocks/Blueprints/BP_DesertRock_'
DECALS = '/Game/RTS_Survival/Materials/Decals/'
SCATTER = ['/Game/Crater_Decals/Decals/Dirt/MI_Decal_Dirt_Scatter_0%d' % i for i in (1, 2, 3)]
EROSION = [DECALS + 'DirtTracks/MI_Decal_Erosion_Channel_0%d' % i for i in (2, 3, 4, 5)]
TRACKS = [DECALS + 'DirtTracks/MI_Decal_Dirt_TracksSandy_0%d' % i for i in (1, 2, 3, 4)]
DEBRIS = [DECALS + 'Concrete/MI_RTS_Decal_Concrete_Debris_0%d_Sandy' % i for i in (1, 2, 3, 5)]
ARID = '/Game/Megascans/Decals/Arid_Debris_vbzebfrh/MI_Arid_Debris_vbzebfrh_2K'
RIM_STONES = ['/Game/RTS_Survival/Meshes/Desert/Rocks/SM_Rock_0%d' % i for i in (1, 2, 3, 6, 7)]
EXISTING = {'Wehe': 'SandedHouse_Wehe', 'Gerippe': 'SandedHouse_Gerippe', 'Mauergarten': 'SandedHouse_Mauergarten'}


def gz(x, y):
    return ground_z(x, y)


def _orig_z_table():
    sx, sy = RECT[2] - RECT[0] + 1, RECT[3] - RECT[1] + 1
    with open(TERRAIN + 'townR_orig_height.r16', 'rb') as handle:
        data = array.array('H', handle.read())
    return sx, sy, data


def orig_z(x, y, _t={}):
    if 'tab' not in _t:
        _t['tab'] = _orig_z_table()
    sx, sy, data = _t['tab']
    i = min(max(int(round((x - LANDSCAPE_ORIGIN[0]) / QUAD)) - RECT[0], 0), sx - 1)
    j = min(max(int(round((y - LANDSCAPE_ORIGIN[1]) / QUAD)) - RECT[1], 0), sy - 1)
    return (data[j * sx + i] - 32768.0) * 100.0 / 128.0 + 100.0


def catmull_pts(points, step=400.0):
    p = [points[0]] + list(points) + [points[-1]]
    out = []
    for k in range(1, len(p) - 2):
        p0, p1, p2, p3 = p[k - 1], p[k], p[k + 1], p[k + 2]
        n = max(2, int(math.hypot(p2[0] - p1[0], p2[1] - p1[1]) / step))
        for i in range(n):
            t = i / n
            out.append(tuple(0.5 * ((2 * p1[c]) + (-p0[c] + p2[c]) * t + (2 * p0[c] - 5 * p1[c] + 4 * p2[c] - p3[c]) * t * t +
                                    (-p0[c] + 3 * p1[c] - 3 * p2[c] + p3[c]) * t ** 3) for c in (0, 1)))
    out.append(tuple(points[-1]))
    return out


_DENSE_PATHS = []


def _dist_to_paths(x, y):
    if not _DENSE_PATHS:
        for pts in list(PLAN['lanes'].values()) + list(PLAN['streets'].values()):
            _DENSE_PATHS.extend(catmull_pts([tuple(p) for p in pts], 150.0))
    return min(math.hypot(px - x, py - y) for px, py in _DENSE_PATHS)


# ---- terrain -----------------------------------------------------------------------------------------------------------
def step_terrain():
    ok = import_region('townR', RECT)
    load_heights('townR', RECT)
    return ok


# ---- houses --------------------------------------------------------------------------------------------------------------
def step_houses():
    clear_prefix('TOWN_House_')
    used = set()
    for k, h in enumerate(PLAN['houses']):
        loc = unreal.Vector(h['x'], h['y'], gz(h['x'], h['y']))
        rot = unreal.Rotator(0.0, 0.0, h['yaw'])
        label = EXISTING.get(h['name'])
        actor = None
        if label and label not in used:
            found = [a for a in all_actors() if a.get_actor_label() == label]
            if found:
                actor = found[0]
                actor.set_actor_location_and_rotation(loc, rot, False, False)
                used.add(label)
        if actor is None:
            actor = spawn_bp(SANDED + h['name'], 'TOWN_House_%s_%d' % (h['name'], k), (loc.x, loc.y, loc.z), h['yaw'],
                             'Houses')
        actor.set_folder_path('SandedHouses')
        log('house %-12s at (%.0f, %.0f, %.0f) yaw %.0f -> %s' % (h['name'], loc.x, loc.y, loc.z, h['yaw'],
                                                                 actor.get_actor_label()))


def step_stug():
    clear_prefix('TOWN_StuG')
    s = PLAN['stug']
    # the BP brings its own drift mesh: seated at the ground, only slightly nose-down and listing (review rounds 1+2)
    spawn_bp(ENV + 'OreMountains/BuriedArmour/BP_BuriedArmour_StuGIII', 'TOWN_StuG',
             (s['x'], s['y'], gz(s['x'], s['y']) - 15.0), s['yaw'], 'StuG', pitch=-3.0, roll=2.0)


# ---- paths: two-track ramps, gravel streets, footpaths to the doors ------------------------------------------------------
def _path(cls_name, label, points, width=None, material=None, folder='Paths'):
    cls = unreal.load_class(None, PATHS + cls_name + '.' + cls_name + '_C')
    first = points[0]
    actor = actors_sub().spawn_actor_from_class(cls, unreal.Vector(first[0], first[1], gz(*first) + 150.0))
    actor.set_actor_label(label)
    actor.set_folder_path(FOLDER + folder)
    spline = actor.get_component_by_class(unreal.SplineComponent)
    spline.set_spline_points([unreal.Vector(x, y, gz(x, y) + 150.0) for x, y in points],
                             unreal.SplineCoordinateSpace.WORLD, True)
    spline.set_editor_property('spline_has_been_edited', True)
    if material:
        actor.set_editor_property('PathMaterial', unreal.load_asset(material))
    if width:
        actor.set_editor_property('PathWidth', width + 1.0)
        actor.set_editor_property('PathWidth', width)
    log('%s: %d points, %d tiles' % (label, len(points), len(actor.get_components_by_class(unreal.SplineMeshComponent))))
    return actor


def _thin(pts, spacing):
    out = [pts[0]]
    for p in pts[1:]:
        if math.hypot(p[0] - out[-1][0], p[1] - out[-1][1]) >= spacing:
            out.append(p)
    if out[-1] != pts[-1]:
        out.append(pts[-1])
    return out


def step_paths():
    clear_prefix('TOWN_Path_')
    lanes = PLAN['lanes']
    streets = PLAN['streets']
    runs = {'EastLane': lanes['RampEast'] + streets['StreetEast'][1:],
            'WestLane': lanes['RampWest'] + streets['StreetWest'][1:],
            'FarmLane': lanes['FarmLane']}
    for name, pts in runs.items():
        dense = catmull_pts([tuple(p) for p in pts], 200.0)
        _path('BP_GroundPathSpline_TwoTrack', 'TOWN_Path_' + name, _thin(dense, 600.0), 500.0,
              PATHS + 'MI_GroundPath_TwoTrack_Desert')
    # no door footpaths: the footpath spline reads as a bright yellow strip on this sand (review round 2)
    for k, h in enumerate([]):
        a = math.radians(h['yaw'])
        door = (h['x'] + math.cos(a) * 700.0, h['y'] + math.sin(a) * 700.0)
        near = min((p for s in streets for p in s), key=lambda p: math.hypot(p[0] - door[0], p[1] - door[1]))
        if math.hypot(near[0] - door[0], near[1] - door[1]) < 250.0:
            continue
        mid = ((door[0] + near[0]) / 2.0 + math.sin(a) * 60.0, (door[1] + near[1]) / 2.0 - math.cos(a) * 60.0)
        _path('BP_GroundPathSpline_Footpath', 'TOWN_Path_Door_%d' % k, [door, mid, near], 170.0)


# ---- stones and rocks ----------------------------------------------------------------------------------------------------
def step_stones():
    clear_prefix('TOWN_Stone_')
    clear_prefix('TOWN_Rock_')
    rng = random.Random(5)
    small = [STONES + n for n in ('Chunk_A', 'Chunk_B', 'Chunk_C', 'Chunk_D', 'Cluster_A', 'Cluster_B', 'Cluster_C')]
    field = [STONES + n for n in ('Field_A', 'Field_B', 'Field_C')]
    big = ['M1_Block', 'M3_Tilted', 'M4_Cracked', 'M5_Pair', 'M7_Long', 'L3_Tumbled', 'L5_Pile']
    n = {'stone': 0, 'rock': 0}
    def in_town(x, y, r):
        return any(abs(x - h['x']) < r and -23000.0 < y < -18300.0 for h in PLAN['houses'])

    for k, s in enumerate(PLAN['stones']):
        x, y = s['x'], s['y']
        if s['kind'] == 'crest' and in_town(x, y, 1900.0):
            continue
        if s['kind'] == 'crest':
            spawn_bp(ROCKS + rng.choice(big), 'TOWN_Rock_%03d' % k, (x, y, gz(x, y) - 70.0), s['yaw'], 'Rocks',
                     scale=s['scale'])
            n['rock'] += 1
            continue
        if s['kind'] == 'flank' and s['scale'] > 1.15 and rng.random() < 0.35 and not in_town(x, y, 1500.0):
            spawn_bp(ROCKS + rng.choice(big), 'TOWN_Rock_%03d' % k, (x, y, gz(x, y) - 40.0), s['yaw'], 'Rocks',
                     scale=rng.uniform(0.55, 0.85))
            n['rock'] += 1
            continue
        mesh = rng.choice(field) if (s['kind'] == 'flank' and rng.random() < 0.3) else rng.choice(small)
        spawn_mesh(mesh, 'TOWN_Stone_%03d' % k, (x, y, gz(x, y) - 6.0), s['yaw'], 'Stones', scale=s['scale'],
                   collision=False)
        n['stone'] += 1
    log('stones: %s' % n)


# ---- decals ----------------------------------------------------------------------------------------------------------------
def _slope_at(x, y, r=250.0):
    gx = (gz(x + r, y) - gz(x - r, y)) / (2 * r)
    gy = (gz(x, y + r) - gz(x, y - r)) / (2 * r)
    return math.degrees(math.atan(math.hypot(gx, gy)))


def _decal(label, mat, x, y, yaw, size_yz, depth=180.0, max_slope=14.0):
    if _slope_at(x, y, max(150.0, size_yz * 0.5)) > max_slope:
        return None
    d = actors_sub().spawn_actor_from_class(unreal.DecalActor, unreal.Vector(x, y, gz(x, y)),
                                            unreal.Rotator(0.0, -90.0, yaw))
    d.set_actor_label(label)
    d.set_folder_path(FOLDER + 'Decals')
    c = d.get_component_by_class(unreal.DecalComponent)
    c.set_decal_material(unreal.load_asset(mat))
    c.set_editor_property('decal_size', unreal.Vector(depth, size_yz, size_yz))
    return d


def step_decals():
    clear_prefix('TOWN_Decal_')
    clear_prefix('TOWN_CraterStone_')
    rng = random.Random(81)
    n = {'crater': 0, 'scatter': 0, 'stones': 0, 'erosion': 0, 'tracks': 0, 'debris': 0, 'arid': 0}
    for k, c in enumerate(PLAN['craters']):
        x, y, r = c['x'], c['y'], c['r']
        _decal('TOWN_Decal_Crater_%02d' % k, c['mat'], x, y, c['yaw'], r * 1.25, depth=260.0)
        n['crater'] += 1
        if c['scatter'] and False:   # the dirt scatter decals read blue-grey on this sand (review round 2)
            sx, sy = x + math.cos(c['scatter_a']) * r * 0.9, y + math.sin(c['scatter_a']) * r * 0.9
            _decal('TOWN_Decal_CraterScatter_%02d' % k, rng.choice(SCATTER), sx, sy, rng.uniform(0, 360), r * 1.1)
            n['scatter'] += 1
        for j in range(rng.randint(1, 3)):
            a = rng.uniform(0, 6.28)
            px, py = x + math.cos(a) * r * rng.uniform(1.05, 1.5), y + math.sin(a) * r * rng.uniform(1.05, 1.5)
            spawn_mesh(rng.choice(RIM_STONES), 'TOWN_CraterStone_%02d_%d' % (k, j), (px, py, gz(px, py) - 8.0),
                       rng.uniform(0, 360), 'Decals', scale=rng.uniform(0.25, 0.5), collision=False)
            n['stones'] += 1
    # rubble and dust at the house walls and along the streets
    for k, h in enumerate(PLAN['houses']):
        for j in range(3):
            a = rng.uniform(0, 6.28)
            x, y = h['x'] + math.cos(a) * rng.uniform(650, 900), h['y'] + math.sin(a) * rng.uniform(650, 900)
            if True:                 # no dirt scatter at the walls either (blue-grey clumps, review round 2)
                continue
            else:
                _decal('TOWN_Decal_Scatter_%d_%d' % (k, j), rng.choice(SCATTER), x, y, rng.uniform(0, 360),
                       rng.uniform(250, 380))
                n['scatter'] += 1
    s = PLAN['stug']
    for j in range(0):
        a = rng.uniform(0, 6.28)
        _decal('TOWN_Decal_StuG_%d' % j, rng.choice(SCATTER), s['x'] + math.cos(a) * 420,
               s['y'] + math.sin(a) * 420, rng.uniform(0, 360), rng.uniform(260, 360))
    log('decals: %s' % n)


# ---- props: a car wreck in the street, poles along the main street -----------------------------------------------------
def step_props():
    rng_pole = random.Random(9)
    clear_prefix('TOWN_Prop_')
    sq = PLAN['square']
    cx, cy = sq['x'] + 150.0, sq['y'] + 650.0
    car = spawn_bp(ENV + 'Props/OldCars/BP_OldCar', 'TOWN_Prop_SquareCar', (cx, cy, gz(cx, cy) - 12.0), 4.0, 'Props')
    for comp in car.get_components_by_class(unreal.PrimitiveComponent):
        for idx, v in ((8, 0.30), (9, 0.27), (10, 0.21), (11, 1.0)):   # dusty sand-brown paint, full wear
            comp.set_custom_primitive_data_float(idx, v)
    pole = ENV + 'DestructableEnvActor/Civilian/Poles/BP_Civilian_Dest_CrushablePole_Electric1'
    for name, count in (('StreetEast', 5), ('StreetWest', 2)):
        pts = catmull_pts([tuple(p) for p in PLAN['streets'][name]], 100.0)
        for k in range(count):
            x, y = pts[int((k + 0.5) / count * (len(pts) - 1))]
            y += 470.0          # one line on the north verge, clear of the tracks
            if any(math.hypot(x - h['x'], y - h['y']) < 800.0 for h in PLAN['houses']):
                continue        # in front of a north-row house: leave a gap in the line
            spawn_bp(pole, 'TOWN_Prop_Pole_%s_%d' % (name, k), (x, y, gz(x, y)), 90.0 + rng_pole.uniform(-6, 6),
                     'Props')
    # backyard fences behind the south-row houses, towards the map edge, with a gap at one corner
    fence = unreal.load_class(None, ENV + 'CrushableInstancedActor/FarmCrops/BP_DestSpline_FarmFence.'
                                         'BP_DestSpline_FarmFence_C')
    shapes = {0: [(-750, -450), (-750, -1150), (750, -1150), (750, -650)],      # full yard, gap at one corner
              2: [(-700, -1050), (600, -1250)],                                 # one leaning back run
              5: [(-800, -500), (-800, -1200), (200, -1300)],                   # L round the corner
              6: [(800, -400), (850, -1100)]}                                   # side run only
    for k, h in enumerate(PLAN['houses']):
        if h['y'] > -21000 or k not in shapes:
            continue
        x, y = h['x'], h['y']
        pts = [(x + dx, y + dy) for dx, dy in shapes[k]]
        a = actors_sub().spawn_actor_from_class(fence, unreal.Vector(pts[0][0], pts[0][1], gz(*pts[0])))
        a.set_actor_label('TOWN_Prop_Fence_%d' % k)
        a.set_folder_path(FOLDER + 'Props')
        sp = a.get_component_by_class(unreal.SplineComponent)
        sp.set_spline_points([unreal.Vector(px, py, gz(px, py)) for px, py in pts],
                             unreal.SplineCoordinateSpace.WORLD, True)
        for i in range(len(pts)):
            sp.set_spline_point_type(i, unreal.SplinePointType.LINEAR, True)
        sp.set_editor_property('spline_has_been_edited', True)
        # an in-place move reruns the construction script, which builds the fence along the new spline
        a.set_actor_location(a.get_actor_location(), False, False)
        log('fence %s: %d mesh components' % (a.get_actor_label(),
                                            len(a.get_components_by_class(unreal.StaticMeshComponent))))


# ---- edges -----------------------------------------------------------------------------------------------------------------
def step_edges():
    """The south edge blocker spans z 0..200; the ridge rises over it. Taller copies over both halves (the convoy
    corridor keeps the map's own blocker only). REAR_Edge_South already covers x 3900 eastwards."""
    clear_prefix('TOWN_Edge_')
    src = [a for a in all_actors() if a.get_actor_label() == 'TopBlocker'][0]
    walls = [('TOWN_Edge_West', -11050.0, -24387.0, 3750.0, 600.0, -200.0, 1500.0),
             ('TOWN_Edge_East', -200.0, -24387.0, 4100.0, 600.0, -200.0, 1500.0)]
    for label, x, y, hx, hy, z0, z1 in walls:
        a = actors_sub().duplicate_actor(src)
        a.set_actor_label(label)
        a.set_folder_path(FOLDER + 'Edges')
        a.set_actor_location(unreal.Vector(x, y, (z0 + z1) / 2.0), False, False)
        a.set_actor_scale3d(unreal.Vector(hx / 100.0, hy / 100.0, (z1 - z0) / 200.0))
        o, e = a.get_actor_bounds(False)
        log('%s bounds o (%.0f,%.0f,%.0f) e (%.0f,%.0f,%.0f)' % (label, o.x, o.y, o.z, e.x, e.y, e.z))


# ---- detail foliage --------------------------------------------------------------------------------------------------------
def step_foliage():
    """Instanced detail foliage was placed on the flat plain: lift every instance in the rectangle by the ground change
    at its spot; remove the ones inside a house shell or on a lane/street."""
    x0 = LANDSCAPE_ORIGIN[0] + RECT[0] * QUAD
    x1 = LANDSCAPE_ORIGIN[0] + RECT[2] * QUAD
    y0 = LANDSCAPE_ORIGIN[1] + RECT[1] * QUAD
    y1 = LANDSCAPE_ORIGIN[1] + RECT[3] * QUAD
    moved = removed = 0
    for actor in all_actors():
        label = actor.get_actor_label()
        if not label.startswith('FOL_Detail_'):
            continue
        for comp in actor.get_components_by_class(unreal.InstancedStaticMeshComponent):
            remove = []
            for i in range(comp.get_instance_count()):
                t = comp.get_instance_transform(i, True)
                p = t.translation
                if not (x0 <= p.x <= x1 and y0 <= p.y <= y1):
                    continue
                new_ground, old_ground = gz(p.x, p.y), orig_z(p.x, p.y)
                dz = new_ground - old_ground
                if abs(dz) < 3.0:
                    continue
                if any(math.hypot(p.x - h['x'], p.y - h['y']) < 720.0 for h in PLAN['houses']) or \
                        _dist_to_paths(p.x, p.y) < 300.0:
                    remove.append(i)
                    continue
                # re-runnable: an instance already lifted sits nearer the new ground than the old one
                if abs(p.z - new_ground) < abs(p.z - old_ground):
                    continue
                t.translation = unreal.Vector(p.x, p.y, p.z + dz)
                comp.update_instance_transform(i, t, True, False, True)
                moved += 1
            if remove:
                comp.remove_instances(remove)
                removed += len(remove)
    log('foliage: moved %d, removed %d' % (moved, removed))


def build_all():
    step_terrain()
    for step in (step_houses, step_stug, step_paths, step_stones, step_decals, step_props, step_edges, step_foliage):
        step()
