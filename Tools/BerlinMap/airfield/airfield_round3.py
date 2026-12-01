"""Round 3 of the Berlin air patrol field (critic r2): paved yard, fence lines with exits, per-pad kits, taxi lamps.
Exec'd after airfield_build.py in the same namespace (run_airfield.py r3 <step>); uses its helpers and constants."""
import math
import os
import random

import unreal

PAINT_LAYER = 'BerlinCobble'
PAINT_FEATHER = 350.0
FENCE_BP = ENV + 'Airport/BP_Airport_Dest_FenceWire'
FENCE_OUTSET = 60.0               # fence line this far outside the strip edge
# Round 5 (critic r4: fence ends ran into ruin plinths): more clearance, and the plinths (FOOT_ skirt instances) and
# cover heaps count as obstacles too.
FENCE_RUIN_CLEARANCE = 300.0
# Round 4 (critic r3: short fence stubs between ruins read as broken): only long runs get a fence; the rubble berms
# close the rest of the edge.
FENCE_MIN_RUN = 1500.0
GATE_HALF = 550.0                 # exits in each long side, between pads 3 and 2
BARREL = '/Game/MilitaryAirport/Meshes/Props/SM_Barrel_1_Gasoline'
PALLET = '/Game/MilitaryAirport/Meshes/Props/SM_Pallet_1'


def step_paint():
    """Paints the strip with the cobble layer (a paved yard), feathered with a little noise at its edge."""
    land = landscape_actor()
    tl = land.get_editor_property('target_layers')
    names = [str(k) for k in tl.keys()]
    infos = [tl[k].get_editor_property('layer_info_obj') for k in tl.keys()]
    target = names.index(PAINT_LAYER)
    info = [int(v) for v in unreal.RTSShortsLandscapeLibrary.get_landscape_grid_info(land).split()]
    gx0, gy0, gx1, gy1 = info[:4]
    ltf = land.get_actor_transform()
    inv = ltf.inverse()
    # Every rectangle of the field (strip and, from round 5, the supply yard).
    corners = []
    for rect in field_shape_cache():
        reach = math.hypot(rect[3], rect[4]) + PAINT_FEATHER + 200.0
        for sx in (-1, 1):
            for sy in (-1, 1):
                corners.append(inv.transform_location(unreal.Vector(rect[1] + sx * reach, rect[2] + sy * reach, 0)))
    i0 = max(gx0, int(math.floor(min(c.x for c in corners))))
    i1 = min(gx1, int(math.ceil(max(c.x for c in corners))))
    j0 = max(gy0, int(math.floor(min(c.y for c in corners))))
    j1 = min(gy1, int(math.ceil(max(c.y for c in corners))))
    os.makedirs(FLAT_OUT, exist_ok=True)
    files = [FLAT_OUT + 'paint_%s.r8' % n for n in names]
    hfile = FLAT_OUT + 'paint_height.r16'
    if not unreal.RTSShortsLandscapeLibrary.export_landscape_region(land, i0, j0, i1, j1, hfile, infos, files):
        print('paint export failed')
        return
    nx, ny = i1 - i0 + 1, j1 - j0 + 1
    layers = [bytearray(open(f, 'rb').read()) for f in files]
    for f, data in zip(files, layers):
        open(f.replace('.r8', '_before.r8'), 'wb').write(bytes(data))
    rnd = random.Random(31)
    phase = [rnd.uniform(0, 6.28) for _ in range(2)]
    changed = 0
    for j in range(ny):
        for i in range(nx):
            wp = ltf.transform_location(unreal.Vector(i0 + i, j0 + j, 0))
            d = field_distance(wp.x, wp.y)
            # Ragged edge: the feather wanders +-1.2 m.
            d += 120.0 * math.sin(wp.x / 410.0 + phase[0]) * math.cos(wp.y / 530.0 + phase[1])
            if d >= PAINT_FEATHER:
                continue
            t = 1.0 if d <= 0 else 1.0 - d / PAINT_FEATHER
            idx = j * nx + i
            weights = [layer[idx] for layer in layers]
            others = sum(w for k, w in enumerate(weights) if k != target)
            new_target = int(round(weights[target] + (255 - weights[target]) * t))
            remaining = 255 - new_target
            for k in range(len(layers)):
                if k != target:
                    layers[k][idx] = int(remaining * weights[k] / others) if others > 0 else 0
            # The weights sum to 255; the target layer takes the rounding.
            layers[target][idx] = 255 - sum(layers[k][idx] for k in range(len(layers)) if k != target)
            changed += 1
    for f, data in zip(files, layers):
        open(f, 'wb').write(bytes(data))
    ok = unreal.RTSShortsLandscapeLibrary.import_landscape_region(land, i0, j0, i1, j1, '', infos, files)
    print('paint %s: %d vertices, import %s' % (PAINT_LAYER, changed, ok))


def obstacle_plinths():
    """(x, y, radius) of the ruin skirts (FOOT_ instances) and cover heaps near the field."""
    out = []
    for a in all_actors():
        label = a.get_actor_label()
        if label.startswith('FOOT_HeapCover') or a.get_class().get_name().startswith('BP_BerlinCoverHeap_'):
            loc = a.get_actor_location()
            _, extent = a.get_actor_bounds(False)
            if field_distance(loc.x, loc.y) < 3000.0:
                out.append((loc.x, loc.y, 0.8 * max(extent.x, extent.y)))
            continue
        if not label.startswith('FOOT_'):
            continue
        for comp in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            mesh = comp.static_mesh
            if mesh is None:
                continue
            bb = mesh.get_bounding_box()
            for i in range(comp.get_instance_count()):
                t = comp.get_instance_transform(i, True)
                p = t.translation
                if field_distance(p.x, p.y) > 3000.0:
                    continue
                s = t.scale3d
                out.append((p.x, p.y, 0.4 * max(abs(bb.max.x - bb.min.x) * abs(s.x), abs(bb.max.y - bb.min.y) * abs(s.y))))
    return out


def fence_free_runs(across, boxes, plinths):
    """Along intervals of the fence line at this offset that are clear of ruins, minus the exits."""
    a0, a1 = STRIP_ALONG[0] + 600.0, STRIP_ALONG[1] - 400.0
    a3, a2 = PAD_ALONG[3], PAD_ALONG[2]
    gate = ((a3 + a2) / 2 - GATE_HALF, (a3 + a2) / 2 + GATE_HALF)
    step = 50.0
    runs, start = [], None
    a = a0
    while a <= a1:
        x, y = row_point(a, across)
        blocked = gate[0] <= a <= gate[1] or any(
            b[0] - FENCE_RUIN_CLEARANCE <= x <= b[2] + FENCE_RUIN_CLEARANCE and
            b[1] - FENCE_RUIN_CLEARANCE <= y <= b[3] + FENCE_RUIN_CLEARANCE for b in boxes) or any(
            math.hypot(x - cx, y - cy) < r + FENCE_RUIN_CLEARANCE for cx, cy, r in plinths)
        if not blocked and start is None:
            start = a
        if blocked and start is not None:
            runs.append((start, a - step))
            start = None
        a += step
    if start is not None:
        runs.append((start, a1))
    return [r for r in runs if r[1] - r[0] >= FENCE_MIN_RUN]


def fence_span():
    cls = unreal.load_class(None, FENCE_BP + '.' + FENCE_BP.rsplit('/', 1)[1] + '_C')
    probe = actors_sub().spawn_actor_from_class(cls, unreal.Vector(0, 0, -100000),
                                                unreal.Rotator(roll=0.0, pitch=0.0, yaw=0.0))
    try:
        c = [m for m in probe.get_components_by_class(unreal.StaticMeshComponent) if m.static_mesh][0]
        bb = c.static_mesh.get_bounding_box()
        rel = c.get_editor_property('relative_location')
        return cls, bb.min.x + rel.x, bb.max.x + rel.x
    finally:
        probe.destroy_actor()


def step_fence():
    for a in all_actors():
        if a.get_actor_label().startswith('AF_Fence_'):
            actors_sub().destroy_actor(a)
    cls, x0, x1 = fence_span()
    seg = x1 - x0
    boxes = ruin_boxes()
    plinths = obstacle_plinths()
    count = 0
    # Round 6: north-east side only. The patrol routes from every pad leave over the south-west edge (path check
    # airfield_fence_paths.py): a fence there would be torn down by the first patrol. The rubble berm is that edge.
    for side, across in (('NE', STRIP_ACROSS[1] + FENCE_OUTSET),):
        for r0, r1 in fence_free_runs(across, boxes, plinths):
            length = r1 - r0
            n = max(1, int(round(length / seg)))
            scale = length / (n * seg)
            for i in range(n):
                a = r0 + i * length / n - x0 * scale
                x, y = row_point(a, across)
                zs = [ground(*row_point(r0 + (i + f) * length / n, across)) for f in (0.05, 0.5, 0.95)]
                zs = [z for z in zs if z is not None]
                act = actors_sub().spawn_actor_from_class(cls, unreal.Vector(x, y, min(zs) - 3.0),
                                                          unreal.Rotator(roll=0.0, pitch=0.0, yaw=ROW_YAW))
                act.set_actor_scale3d(unreal.Vector(scale, 1.0, 1.0))
                act.set_actor_label('AF_Fence_%s_%02d' % (side, count))
                act.set_folder_path('Mission/AirPatrolBase/Fence')
                count += 1
    print('fence: %d pieces' % count)


def lamp_colour(preferred):
    path = FIELD_DIR + 'MI_LandingField_Lamp_' + preferred
    return preferred if unreal.EditorAssetLibrary.does_asset_exist(path) else 'Green'


def step_kits():
    """The same kit beside every pad on its south-west side: a flood mast at the pad's leading corner and a pallet of
    gasoline drums at its trailing corner; amber taxi lamps on the centre line between pads; flags at both row ends."""
    for a in all_actors():
        if a.get_actor_label().startswith(('AF_Kit_', 'AF_Taxi_', 'AF_EndFlag_', 'AF_Supply_')):
            actors_sub().destroy_actor(a)
    rnd = random.Random(5)
    count = 0
    # Round 6 (path check: the patrol routes leave over the south-west edge): the kits stand on the north-east side,
    # between the pads and the north-east fence.
    side = PAD_ACROSS + PAD_HALF + 450.0
    for k, along in sorted(PAD_ALONG.items()):
        x, y = row_point(along - PAD_HALF + 150.0, side)
        z = ground(x, y)
        cx, cy = row_point(along, PAD_ACROSS)
        mast = spawn_mesh(FLOOD_MESH, 'AF_Kit_Mast_%d' % k, (x, y, z), math.degrees(math.atan2(cy - y, cx - x)))
        mast.set_folder_path('Mission/AirPatrolBase/Kits')
        bb = mast.static_mesh_component.static_mesh.get_bounding_box()
        lamp('AF_Kit_Obstruction_%d' % k, x, y, 'Red', blink=(k * 0.3, 0.8, 0.8), sphere=True, z=z + bb.max.z + 20.0,
             radius=16.0)
        px, py = row_point(along + PAD_HALF - 450.0, side)
        pz = ground(px, py)
        spawn_mesh(PALLET, 'AF_Kit_Pallet_%d' % k, (px, py, pz), PAD_YAW).set_folder_path('Mission/AirPatrolBase/Kits')
        # 2 x 3 drums on the pallet (pallet spans local x 0..160, y -160..0).
        r = math.radians(PAD_YAW)
        for bi in range(2):
            for bj in range(3):
                lu, lv = 40.0 + bi * 70.0, -30.0 - bj * 55.0
                bx, by = px + lu * math.cos(r) - lv * math.sin(r), py + lu * math.sin(r) + lv * math.cos(r)
                spawn_mesh(BARREL, 'AF_Kit_Drum_%d_%d%d' % (k, bi, bj), (bx, by, pz + 12.0),
                           rnd.uniform(0, 360)).set_folder_path('Mission/AirPatrolBase/Kits')
        count += 9
    count += taxi_line()
    count += supply_blocks()
    # Flags at both row ends and at both exits (round 4).
    a3, a2 = PAD_ALONG[3], PAD_ALONG[2]
    gate = (a3 + a2) / 2
    # Round 6: the south-west exit flags stood on the patrol routes; only the north-east side keeps flags.
    flags = [(STRIP_ALONG[0] + 450.0, side), (STRIP_ALONG[1] - 450.0, side),
             (gate - GATE_HALF - 150.0, STRIP_ACROSS[1] - 200.0), (gate + GATE_HALF + 150.0, STRIP_ACROSS[1] - 200.0)]
    for e, (along, across) in enumerate(flags):
        x, y = row_point(along, across)
        spawn_bp(ENV + 'Dest_SovietFlag', 'AF_EndFlag_%d' % e, (x, y, ground(x, y)), ROW_YAW + 90.0)
        count += 1
    print('kits: %d actors' % count)


TAXI_SPACING = 400.0
LINE_MESH = '/Engine/BasicShapes/Cube'
LINE_DASH, LINE_GAP, LINE_WIDTH = 300.0, 200.0, 30.0


def taxi_line():
    """Between neighbouring pads: a dashed painted centre line and amber lamps at even spacing beside it (round 4:
    critic r3 read the small lamps as sparks)."""
    order = sorted(PAD_ALONG.values())
    colour = lamp_colour('Amber')
    count = 0
    for n in range(len(order) - 1):
        a0, a1 = order[n] + PAD_HALF + 200.0, order[n + 1] - PAD_HALF - 200.0
        steps = max(2, int(round((a1 - a0) / TAXI_SPACING)) + 1)
        for kk in range(steps):
            along = a0 + (a1 - a0) * kk / (steps - 1)
            for side, across in enumerate((PAD_ACROSS - 160.0, PAD_ACROSS + 160.0)):
                x, y = row_point(along, across)
                lamp('AF_Taxi_%d_%d_%d' % (n, kk, side), x, y, colour, blink=(n * 0.25 + kk * 0.08, 0.5, 1.0),
                     height=12.0, radius=20.0)
                count += 1
        along = a0
        k = 0
        while along + LINE_DASH <= a1 + 1.0:
            x, y = row_point(along + LINE_DASH / 2, PAD_ACROSS)
            z = ground(x, y)
            # Top 7 cm over the traced ground: the landscape draws a few cm above its collision.
            dash = spawn_mesh(LINE_MESH, 'AF_Taxi_Line_%d_%d' % (n, k), (x, y, z + 6.0), ROW_YAW,
                              scale=(LINE_DASH / 100.0, LINE_WIDTH / 100.0, 0.01))
            dash.static_mesh_component.set_cast_shadow(False)
            dash.set_folder_path('Mission/AirPatrolBase/Kits')
            along += LINE_DASH + LINE_GAP
            k += 1
            count += 1
    return count


CRATES = '/Game/MilitaryAirport/Meshes/Props/SM_Crate_Stack_04'
PALLET_STACK = '/Game/MilitaryAirport/Meshes/Props/SM_Pallet_3_Stack'


def drum_block(label, along, across, rnd):
    """3 x 3 gasoline drums on three pallets, square to the row."""
    count = 0
    r = math.radians(PAD_YAW)
    for row in range(3):
        px, py = row_point(along + row * 175.0, across)
        pz = ground(px, py)
        spawn_mesh(PALLET, '%s_Pallet%d' % (label, row), (px, py, pz), PAD_YAW).set_folder_path(
            'Mission/AirPatrolBase/Kits')
        for bj in range(3):
            lu, lv = 80.0, -30.0 - bj * 50.0
            bx, by = px + lu * math.cos(r) - lv * math.sin(r), py + lu * math.sin(r) + lv * math.cos(r)
            spawn_mesh(BARREL, '%s_Drum%d%d' % (label, row, bj), (bx, by, pz + 12.0),
                       rnd.uniform(0, 360)).set_folder_path('Mission/AirPatrolBase/Kits')
            count += 1
        count += 1
    return count


def supply_blocks():
    """In every gap between pads, a supply block against each fence: crates and a drum block on the south-west side,
    drums and a pallet stack on the north-east side (squared to the row, clear of the taxi line)."""
    rnd = random.Random(11)
    order = sorted(PAD_ALONG.values())
    count = 0
    for n in range(len(order) - 1):
        mid = (order[n] + order[n + 1]) / 2
        if abs(mid - (PAD_ALONG[3] + PAD_ALONG[2]) / 2) < 1.0:
            continue                             # the exits sit in this gap
        # Round 6: everything on the north-east side; the patrol routes leave over the south-west edge.
        ne = STRIP_ACROSS[1] - 300.0
        for c in range(2):
            x, y = row_point(mid - 560.0 + c * 200.0, ne - 330.0)
            spawn_mesh(CRATES, 'AF_Supply_%d_Crates%d' % (n, c), (x, y, ground(x, y)), PAD_YAW).set_folder_path(
                'Mission/AirPatrolBase/Kits')
            count += 1
        count += drum_block('AF_Supply_%d_NE' % n, mid - 260.0, ne, rnd)
        x, y = row_point(mid + 300.0, ne)
        spawn_mesh(PALLET_STACK, 'AF_Supply_%d_PalletStack' % n, (x, y, ground(x, y)), PAD_YAW).set_folder_path(
            'Mission/AirPatrolBase/Kits')
        count += 1
    return count


FUEL_TANK = '/Game/MilitaryAirport/Meshes/Props/SM_FuelTank'
CRATES_B = '/Game/MilitaryAirport/Meshes/Props/SM_Crate_Stack_05'


def step_yard():
    """Round 5: the supply yard past pad 1 (DUMP_*), laid out in rows squared to the row: crate stacks against the
    south-west berm, drum blocks, two fuel tanks, pallet stacks, a flood mast and a flag."""
    for a in all_actors():
        if a.get_actor_label().startswith('AF_Yard_'):
            actors_sub().destroy_actor(a)
    rnd = random.Random(23)
    count = 0
    folder = 'Mission/AirPatrolBase/Yard'

    def place(path, label, along, across, yaw=PAD_YAW):
        x, y = row_point(along, across)
        actor = spawn_mesh(path, label, (x, y, ground(x, y)), yaw)
        actor.set_folder_path(folder)
        return actor

    for k in range(5):
        place(CRATES if k % 2 == 0 else CRATES_B, 'AF_Yard_Crates_%d' % k, 8150.0 + k * 230.0, -1600.0)
        count += 1
    for b, along in enumerate((8150.0, 8850.0)):
        count += drum_block('AF_Yard_Drums_%d' % b, along, -1150.0, rnd)
    # The tank mesh runs 4.9 m back towards pad 1 from its origin (critic r5: they hugged the pad's edge).
    for t, along in enumerate((8750.0, 9400.0)):
        place(FUEL_TANK, 'AF_Yard_FuelTank_%d' % t, along, -650.0)
        count += 1
    for s, across in enumerate((-1600.0, -1100.0)):
        place(PALLET_STACK, 'AF_Yard_PalletStack_%d' % s, 9450.0, across)
        count += 1
    x, y = row_point(9550.0, -450.0)
    z = ground(x, y)
    mast = spawn_mesh(FLOOD_MESH, 'AF_Yard_Mast', (x, y, z), ROW_YAW + 180.0)
    mast.set_folder_path(folder)
    bb = mast.static_mesh_component.static_mesh.get_bounding_box()
    lamp('AF_Yard_Obstruction', x, y, 'Red', blink=(0.5, 0.8, 0.8), sphere=True, z=z + bb.max.z + 20.0, radius=16.0)
    fx, fy = row_point(8000.0, -400.0)
    spawn_bp(ENV + 'Dest_SovietFlag', 'AF_Yard_Flag', (fx, fy, ground(fx, fy)), ROW_YAW + 90.0)
    count += 3
    print('yard: %d actors' % count)


EDGE_LAMP_SPACING = 500.0
EDGE_INSET = 120.0
SPOT_CLEARANCE = 300.0


def spot_is_clear(along, across, boxes, plinths):
    x, y = row_point(along, across)
    if any(b[0] - SPOT_CLEARANCE <= x <= b[2] + SPOT_CLEARANCE and b[1] - SPOT_CLEARANCE <= y <= b[3] + SPOT_CLEARANCE
           for b in boxes):
        return False
    return not any(math.hypot(x - cx, y - cy) < r + SPOT_CLEARANCE for cx, cy, r in plinths)


def step_edges():
    """Round 7 (critic r6: one side of the strip just fades into rubble): white edge lamps every 5 m along both long
    edges of the apron, the full length of the row. No collision: the patrol routes cross the south-west edge."""
    for a in all_actors():
        if a.get_actor_label().startswith('AF_Edge_'):
            actors_sub().destroy_actor(a)
    boxes = ruin_boxes()
    plinths = obstacle_plinths()
    count = 0
    for side, across in (('SW', STRIP_ACROSS[0] + EDGE_INSET), ('NE', STRIP_ACROSS[1] - EDGE_INSET)):
        along = STRIP_ALONG[0] + 250.0
        k = 0
        while along <= STRIP_ALONG[1] - 250.0:
            x, y = row_point(along, across)
            # Not on a ruin skirt, and not under a slab.
            on_pad = any(abs(along - a) < PAD_HALF + 60.0 and abs(across - PAD_ACROSS) < PAD_HALF + 60.0
                         for a in PAD_ALONG.values())
            if not on_pad and spot_is_clear(along, across, boxes, []):
                lamp('AF_Edge_%s_%02d' % (side, k), x, y, 'White', blink=(k * 0.03, 0.25, 0.6), height=10.0, radius=16.0)
                count += 1
            along += EDGE_LAMP_SPACING
            k += 1
    print('edge lamps: %d' % count)


def tidy_group(label):
    """The pieces that move together: a pad's mast and its lamp, a pad's pallet and its drums, a gap's crates, drum
    block or pallet stack. None for anything else."""
    parts = label.split('_')
    if label.startswith(('AF_Kit_Mast_', 'AF_Kit_Obstruction_')):
        return 'mast_' + parts[3]
    if label.startswith(('AF_Kit_Pallet_', 'AF_Kit_Drum_')):
        return 'pallet_' + parts[3]
    if label.startswith('AF_Supply_') and len(parts) > 3:
        kind = 'crates' if parts[3].startswith('Crates') else 'stack' if parts[3] == 'PalletStack' else parts[3]
        return 'supply_%s_%s' % (parts[2], kind)
    return None


def step_tidy():
    """Round 7 (critic r6): kit and supply props too close to a ruin or plinth move to the mirrored spot along the
    pad / gap; the yard's pallet stacks are squared to the row."""
    boxes = ruin_boxes()
    plinths = obstacle_plinths()
    moved = []
    groups = {}
    for a in all_actors():
        label = a.get_actor_label()
        stem = tidy_group(label)
        if stem:
            groups.setdefault(stem, []).append(a)
    for stem, acts in groups.items():
        locs = [a.get_actor_location() for a in acts]
        cx = sum(l.x for l in locs) / len(locs)
        cy = sum(l.y for l in locs) / len(locs)
        r = math.radians(ROW_YAW)
        dx, dy = cx - ROW_ORIGIN[0], cy - ROW_ORIGIN[1]
        along, across = dx * math.cos(r) + dy * math.sin(r), -dx * math.sin(r) + dy * math.cos(r)
        if spot_is_clear(along, across, boxes, plinths):
            continue
        # Mirror along about the nearest pad centre or gap centre.
        centres = sorted(PAD_ALONG.values())
        anchors = centres + [(centres[i] + centres[i + 1]) / 2 for i in range(len(centres) - 1)]
        anchor = min(anchors, key=lambda c: abs(c - along))
        new_along = 2 * anchor - along
        if not spot_is_clear(new_along, across, boxes, plinths):
            moved.append('%s: no clear spot' % stem)
            continue
        shift = unreal.Vector((new_along - along) * math.cos(r), (new_along - along) * math.sin(r), 0.0)
        for a in acts:
            # The apron is levelled and painted: the height stays.
            a.set_actor_location(a.get_actor_location() + shift, False, False)
        moved.append('%s: along %.0f -> %.0f' % (stem, along, new_along))
    for a in all_actors():
        if a.get_actor_label().startswith('AF_Yard_PalletStack_'):
            a.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=0.0, yaw=PAD_YAW), False)
    print('tidy:', moved)


def solidify():
    """Round 6 (path check: the patrol routes run along the apron): crates, pallets, drums, fuel tanks and masts block
    and cut the navmesh, so units go round them instead of through them. Lamps and the painted line stay ghosts."""
    count = 0
    for a in unreal.GameplayStatics.get_all_actors_of_class(world(), unreal.StaticMeshActor):
        label = a.get_actor_label()
        if not label.startswith(('AF_Kit_', 'AF_Supply_', 'AF_Yard_')) or 'Obstruction' in label or 'Lamp' in label:
            continue
        comp = a.static_mesh_component
        comp.set_collision_profile_name('BlockAll')
        comp.set_editor_property('can_ever_affect_navigation', True)
        count += 1
    print('solid props: %d' % count)


def run_round3(name, *args):
    _SHAPE.clear()
    if name in ('kits', 'yard'):
        {'kits': step_kits, 'yard': step_yard}[name](*args)
        solidify()
        return
    _SHAPE.clear()
    {'paint': step_paint, 'fence': step_fence, 'kits': step_kits, 'yard': step_yard, 'edges': step_edges,
     'tidy': step_tidy}[name](*args)
