"""Ger_Berlin Soviet air patrol field (AIRPAD_Pad_1..4) made to read as an organised base, 2026-12-01 owner goal:
"clear some of the HISM instances around the soviet landing plates and give them more space ... make sure it looks like
an organized base not random plates in between the rubble".

Runs inside the throwaway Berlin editor (berlin_editor_server.py). Send with berlin_cmd.py: the file text, then
`run_step('<name>')` (see run_airfield.py). Steps:
  record   write every instance / actor / decal the clear would touch to Saved/BerlinAirfield/removed_<tag>.json
  clear    remove them: rubble + prop HISM instances, loose decals, furniture/detail props, cover heaps and their NAVFIX
           blockers inside the field shape. Ruins and the FOOT_ skirts under standing ruins stay.
  align    turn every pad square to the row heading only
  berms    rubble pushed to the field's edge: low windrows of the rubble HISMs just outside the cleared shape
  dress    AF_* dressing (no gameplay): flood lights with red obstruction lamps, green pad-corner lamps, a fuel and
           barrel dump in rows, the Soviet flag, tyre-track decals along the lanes
  undress  delete every AF_* actor (and the berm instances recorded by berms)
  save     RebuildNavigation, wait for it, save the map package only

  layout   all pads onto one row (PAD_ALONG / PAD_ACROSS), every pad turned to the row, ground levelled under each, slabs reseated,
           AirPatrol_South landing points rebuilt from the pads
The field shape: one strip along the pad row (see ROW_* / STRIP_* below).
"""
import json
import math
import os
import random

import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/BerlinAirfield/'
PAD_HALF = 1050.0
APRON_MARGIN = 650.0
LANE_HALF = 450.0
BERM_OFFSET = (180.0, 320.0)     # cm outside the cleared edge
BERM_SPACING = 230.0
# Round 5 (critic r4: old skid streaks left on the apron): no decal folder is kept inside the field any more.
DECAL_KEEP = ()
# Round 3 (critic r2: a puddle and dark smudges right beside the pads): loose decals go this far past the strip too.
DECAL_MARGIN = 1000.0
RUBBLE_EDGE_MARGIN = 150.0
ACTOR_EDGE_MARGIN = 350.0
ACTOR_CLEAR_PREFIXES = ('BP_BerlinFurn_', 'BP_BerlinCover_', 'BP_BerlinCoverHeap_', 'BP_Civilian_Dest_CrushablePole',
                        'BP_Cover_OldCar_', 'BP_Env_Destroyed')
ACTOR_CLEAR_LABELS = ('DET_', 'FURN_', 'FOOT_HeapCover', 'BER_Cover_', 'RUBDECAL_')
RUBBLE_MESHES = ('DBK_Concrete_Rubble_Small_A', 'DBK_Concrete_Rubble_Small_B', 'DBK_Concrete_Rubble_Small_C',
                 'DBK_Concrete_Rubble_Small_D', 'DBK_Brick_Rubble_C', 'DBK_Brick_Rubble_D')
FIELD_DIR = '/Game/RTS_Survival/Blueprints/Environment/IntroMission/LandingField/'
FLOOD_MESH = '/Game/MilitaryAirport/Meshes/Props/SM_FloodLight_2'
LAMP_SHAPE = '/Engine/BasicShapes/Cylinder'
SPHERE_SHAPE = '/Engine/BasicShapes/Sphere'
ENV = '/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/'
DECALS = '/Game/RTS_Survival/Materials/Decals/'


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def actors_sub():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def all_actors():
    return unreal.GameplayStatics.get_all_actors_of_class(world(), unreal.Actor)


def pads():
    found = {}
    for a in all_actors():
        label = a.get_actor_label()
        if label.startswith('AIRPAD_Pad_'):
            found[int(label.rsplit('_', 1)[1])] = a
    return found


def ground(x, y, ignore=()):
    """Landscape height; a multi trace stops at the first blocking actor, so blockers above it are skipped."""
    skip = list(ignore)
    for _ in range(8):
        hits = unreal.SystemLibrary.line_trace_multi(world(), unreal.Vector(x, y, 20000), unreal.Vector(x, y, -20000),
                                                     unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, skip,
                                                     unreal.DrawDebugTrace.NONE, True)
        if not hits:
            return None
        for hit in hits:
            t = hit.to_tuple()
            if t[9] and 'Landscape' in t[9].get_class().get_name():
                return t[4].z
        skip.extend(h.to_tuple()[9] for h in hits if h.to_tuple()[9])
    return None


# ---- field shape --------------------------------------------------------------------------------------------------
# Pads 4, 3 and 2 already stood on one line (fit 2026-12-01: origin ROW_ORIGIN, heading ROW_YAW, 32-34 m apart); pad 1
# stood 35 m off it to the south-west. Layout: pad 1 moves onto the line's extension past pad 2 (along PAD1_ALONG,
# PAD1_ACROSS off the line to keep clear of the small E7 half-house ruin 0425), every pad square turns to the row, and
# the cleared ground is one strip along the row (STRIP_*), not four separate squares.
ROW_ORIGIN = (-18482.3, 16132.7)
ROW_YAW = 115.3327
# Round 2 (QA pictures r1: a half-house ruin stood on pad 4's corner, the E1 tower touched pad 3): every pad sits on
# one offset line, 34 m apart, placed so the ruins beside the row stay clear of the slabs.
PAD_ALONG = {4: -3600.0, 3: -200.0, 2: 3200.0, 1: 6600.0}
PAD_ACROSS = -420.0
STRIP_ALONG = (-3600.0 - 1500.0, 6600.0 + 1500.0)
STRIP_ACROSS = (-1850.0, 1450.0)     # what paint, fence and kits were built on (2026-12-01)
PAD_YAW = ROW_YAW - 90.0


def row_point(along, across):
    r = math.radians(ROW_YAW)
    return (ROW_ORIGIN[0] + along * math.cos(r) - across * math.sin(r),
            ROW_ORIGIN[1] + along * math.sin(r) + across * math.cos(r))


# Round 5 (critic r4: "reads as an airfield, not yet a base"): a supply yard past pad 1, on the ground a cover heap held
# (heap L_105 goes; the E2 courtyard ruin stays 2 m clear of its north-east edge).
DUMP_ALONG = (8000.0, 9700.0)
DUMP_ACROSS = (-1850.0, -250.0)


def make_rect(name, along_range, across_range):
    along = (along_range[0] + along_range[1]) / 2
    across = (across_range[0] + across_range[1]) / 2
    cx, cy = row_point(along, across)
    return (name, cx, cy, (along_range[1] - along_range[0]) / 2, (across_range[1] - across_range[0]) / 2, ROW_YAW)


def field_shape():
    """Rectangles (name, cx, cy, half_along, half_across, yaw_deg): the strip along the pad row and the supply yard."""
    return [make_rect('strip', STRIP_ALONG, STRIP_ACROSS), make_rect('dump', DUMP_ALONG, DUMP_ACROSS)]


def rect_local(rect, x, y):
    _, cx, cy, ha, hc, yaw = rect
    r = math.radians(yaw)
    dx, dy = x - cx, y - cy
    return dx * math.cos(r) + dy * math.sin(r), -dx * math.sin(r) + dy * math.cos(r)


def rect_distance(rect, x, y):
    """Signed distance to the rectangle (negative inside)."""
    u, v = rect_local(rect, x, y)
    qu, qv = abs(u) - rect[3], abs(v) - rect[4]
    outside = math.hypot(max(qu, 0.0), max(qv, 0.0))
    return outside + min(max(qu, qv), 0.0)


def field_distance(x, y):
    return min(rect_distance(r, x, y) for r in field_shape_cache())


_SHAPE = {}


def field_shape_cache():
    if 'rects' not in _SHAPE:
        _SHAPE['rects'] = field_shape()
    return _SHAPE['rects']


def ruin_boxes():
    boxes = []
    for a in all_actors():
        if a.get_class().get_name().startswith('BP_BerlinRuin_'):
            origin, extent = a.get_actor_bounds(False)
            boxes.append((origin.x - extent.x, origin.y - extent.y, origin.x + extent.x, origin.y + extent.y,
                          a.get_actor_label()))
    return boxes


def under_ruin(x, y, boxes):
    return any(b[0] <= x <= b[2] and b[1] <= y <= b[3] for b in boxes)


# ---- what the clear touches ---------------------------------------------------------------------------------------
def collect():
    boxes = ruin_boxes()
    removed_labels = set()
    instances, actor_list, decal_list = [], [], []
    # The berm points are seeded (berm_points), so the berm pieces placed by step_berms are found again by location.
    berms = [(x, y) for x, y, _ in berm_points()]
    for a in all_actors():
        label = a.get_actor_label()
        cls = a.get_class().get_name()
        if label.startswith(('AIRPAD_', 'AirPatrol_', 'AF_')):
            continue
        for comp in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            mesh = comp.static_mesh
            if mesh is None or comp.get_instance_count() == 0:
                continue
            name = mesh.get_name()
            is_rubble = name.startswith(('DBK_Concrete_Rubble', 'DBK_Brick_Rubble', 'DBK_Concrete_Prop',
                                         'SM_BerlinFurn_Debris', 'DBK_WoodFrame_Plank', 'SM_Ger_LooseSandBag'))
            is_foot = label.startswith('FOOT_')
            if not (is_rubble or is_foot):
                continue
            bb = mesh.get_bounding_box()
            for i in range(comp.get_instance_count()):
                t = comp.get_instance_transform(i, True)
                p = t.translation
                s = t.scale3d
                radius = 0.5 * max(abs(bb.max.x - bb.min.x) * abs(s.x), abs(bb.max.y - bb.min.y) * abs(s.y))
                # Round 4: loose rubble also goes from a thin band round the strip (less than BERM_OFFSET[0], so the
                # berm instances stay).
                reach = radius * 0.6 if is_foot else radius * 0.9 + RUBBLE_EDGE_MARGIN
                if field_distance(p.x, p.y) > reach:
                    continue
                if is_foot and under_ruin(p.x, p.y, boxes):
                    continue
                if not is_foot and any(abs(p.x - bx) < 30.0 and abs(p.y - by) < 30.0 for bx, by in berms):
                    continue                     # one of our own berm pieces
                instances.append({'owner': label, 'comp': comp.get_name(), 'mesh': name, 'i': i,
                                  'loc': [p.x, p.y, p.z], 'scale': [s.x, s.y, s.z],
                                  'rot': [t.rotation.rotator().roll, t.rotation.rotator().pitch,
                                          t.rotation.rotator().yaw]})
        loc = a.get_actor_location()
        if cls == 'DecalActor':
            folder = str(a.get_folder_path())
            if any(k in folder for k in DECAL_KEEP):
                continue
            if field_distance(loc.x, loc.y) < DECAL_MARGIN:
                decal_list.append({'label': label, 'folder': folder, 'loc': [loc.x, loc.y, loc.z]})
            continue
        if cls.startswith(ACTOR_CLEAR_PREFIXES) or label.startswith(ACTOR_CLEAR_LABELS):
            origin, extent = a.get_actor_bounds(False)
            if extent.x > 3000 or extent.y > 3000:
                # Poles with wires report huge bounds: judge them by their location.
                reach = 0.0
            else:
                reach = 0.6 * min(extent.x, extent.y)
            # Round 4 (critic r3: the fence ran through two cover heaps on the strip edge): heaps and props within
            # ACTOR_EDGE_MARGIN of the strip go too.
            if field_distance(loc.x, loc.y) < reach + ACTOR_EDGE_MARGIN:
                actor_list.append({'label': label, 'class': cls, 'loc': [loc.x, loc.y, loc.z]})
                removed_labels.add(label)
    for a in all_actors():
        label = a.get_actor_label()
        if label.startswith('NAVFIX_') and label[len('NAVFIX_'):] in removed_labels:
            actor_list.append({'label': label, 'class': a.get_class().get_name(), 'loc': [0, 0, 0]})
    return instances, actor_list, decal_list


def step_record(tag='r1'):
    _SHAPE.clear()
    instances, actor_list, decal_list = collect()
    data = {'shape': field_shape_cache(), 'instances': instances, 'actors': actor_list, 'decals': decal_list}
    os.makedirs(OUT, exist_ok=True)
    with open(OUT + 'removed_%s.json' % tag, 'w') as handle:
        json.dump(data, handle, indent=1)
    by_mesh = {}
    for i in instances:
        by_mesh[i['mesh']] = by_mesh.get(i['mesh'], 0) + 1
    print('record %s: instances %d %s; actors %d; decals %d' % (tag, len(instances), by_mesh, len(actor_list),
                                                               len(decal_list)))
    print('actors', [a['label'] for a in actor_list])


def step_clear(tag='r1'):
    with open(OUT + 'removed_%s.json' % tag) as handle:
        data = json.load(handle)
    by_label = {a.get_actor_label(): a for a in all_actors()}
    groups = {}
    for inst in data['instances']:
        groups.setdefault((inst['owner'], inst['comp']), []).append(inst['i'])
    removed = 0
    for (owner, comp_name), indices in groups.items():
        actor = by_label.get(owner)
        if actor is None:
            continue
        comp = next((c for c in actor.get_components_by_class(unreal.InstancedStaticMeshComponent)
                     if c.get_name() == comp_name), None)
        if comp is None:
            continue
        actor.modify()
        comp.modify()
        # Descending: each removal shifts the indices above it.
        for index in sorted(set(indices), reverse=True):
            if comp.remove_instance(index):
                removed += 1
    gone = 0
    for entry in data['actors'] + data['decals']:
        actor = by_label.get(entry['label'])
        if actor is not None and actors_sub().destroy_actor(actor):
            gone += 1
    print('clear %s: removed instances %d / %d, actors+decals %d / %d' % (
        tag, removed, len(data['instances']), gone, len(data['actors']) + len(data['decals'])))


# ---- layout -------------------------------------------------------------------------------------------------------
FLAT_PAD = 250.0       # levelled margin round each pad (as berlin_alarm_map.flatten)
FLAT_BLEND = 600.0
FLAT_OUT = OUT + 'flatten/'


def landscape_actor():
    return [a for a in all_actors() if a.get_class().get_name() == 'Landscape'][0]


def pad_samples(x, y, yaw):
    r = math.radians(yaw)
    out = []
    for du in range(-1100, 1101, 220):
        for dv in range(-1100, 1101, 220):
            z = ground(x + du * math.cos(r) - dv * math.sin(r), y + du * math.sin(r) + dv * math.cos(r))
            if z is not None:
                out.append(z)
    return out


def flatten(label, x, y, yaw):
    """Levels the landscape under a pad square (yawed) to its median height, cosine blend round it (raw region
    export/import; the old heights are kept next to the new file)."""
    import struct
    land = landscape_actor()
    info = [int(v) for v in unreal.RTSShortsLandscapeLibrary.get_landscape_grid_info(land).split()]
    gx0, gy0, gx1, gy1 = info[:4]
    ltf = land.get_actor_transform()
    inv = ltf.inverse()
    scale = ltf.scale3d
    zs = sorted(pad_samples(x, y, yaw))
    target_z = zs[len(zs) // 2]
    cos_yaw, sin_yaw = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    reach = (PAD_HALF + FLAT_PAD) * 1.42 + FLAT_BLEND
    lo = inv.transform_location(unreal.Vector(x - reach, y - reach, 0))
    hi = inv.transform_location(unreal.Vector(x + reach, y + reach, 0))
    i0 = max(gx0, int(math.floor(min(lo.x, hi.x)) - 1))
    i1 = min(gx1, int(math.ceil(max(lo.x, hi.x)) + 1))
    j0 = max(gy0, int(math.floor(min(lo.y, hi.y)) - 1))
    j1 = min(gy1, int(math.ceil(max(lo.y, hi.y)) + 1))
    os.makedirs(FLAT_OUT, exist_ok=True)
    hfile = FLAT_OUT + '%s_height.r16' % label
    if not unreal.RTSShortsLandscapeLibrary.export_landscape_region(land, i0, j0, i1, j1, hfile, [], []):
        print('flatten', label, 'export failed')
        return
    nx, ny = i1 - i0 + 1, j1 - j0 + 1
    heights = list(struct.unpack('<%dH' % (nx * ny), open(hfile, 'rb').read()))
    open(hfile.replace('.r16', '_before.r16'), 'wb').write(struct.pack('<%dH' % (nx * ny), *heights))
    target_h = int(round((target_z - ltf.translation.z) * 128.0 / scale.z + 32768))
    inner = PAD_HALF + FLAT_PAD
    changed = 0
    for j in range(ny):
        for i in range(nx):
            wp = ltf.transform_location(unreal.Vector(i0 + i, j0 + j, 0))
            dxw, dyw = wp.x - x, wp.y - y
            u = dxw * cos_yaw + dyw * sin_yaw
            v = -dxw * sin_yaw + dyw * cos_yaw
            dist = math.hypot(max(abs(u) - inner, 0.0), max(abs(v) - inner, 0.0))
            if dist >= FLAT_BLEND:
                continue
            t = 1.0 if dist <= 0 else 0.5 * (1 + math.cos(math.pi * dist / FLAT_BLEND))
            idx = j * nx + i
            new = int(round(heights[idx] + (target_h - heights[idx]) * t))
            if new != heights[idx]:
                heights[idx] = new
                changed += 1
    open(hfile, 'wb').write(struct.pack('<%dH' % (nx * ny), *heights))
    ok = unreal.RTSShortsLandscapeLibrary.import_landscape_region(land, i0, j0, i1, j1, hfile, [], [])
    after = pad_samples(x, y, yaw)
    print('flatten %s: z %.0f (was %.0f..%.0f) %d vertices, import %s, now %.0f..%.0f' % (
        label, target_z, zs[0], zs[-1], changed, ok, min(after), max(after)))


# The Berlin landscape draws a few cm above its collision (2026-12-01: a slab 2 cm over the traced ground was hidden
# under the drawn ground; 8 cm shows it). Pads have no collision, so landed units still stand on the ground.
PAD_TOP_CLEARANCE = 8.0


def seat_pads(p):
    for k, pad in sorted(p.items()):
        loc = pad.get_actor_location()
        bb = pad.static_mesh_component.static_mesh.get_bounding_box()
        zs = pad_samples(loc.x, loc.y, PAD_YAW)
        pad.set_actor_location(unreal.Vector(loc.x, loc.y, max(zs) + PAD_TOP_CLEARANCE - bb.max.z), False, False)
        # Generated decals (puddles, cracks) never draw on the pads again.
        pad.static_mesh_component.set_editor_property('receives_decals', False)
        print('pad %d at (%.0f, %.0f) yaw %.1f top %.0f ground %.0f..%.0f' % (
            k, loc.x, loc.y, PAD_YAW, max(zs) + PAD_TOP_CLEARANCE, min(zs), max(zs)))


def step_seat():
    seat_pads(pads())


def step_layout():
    p = pads()
    for k, pad in p.items():
        x, y = row_point(PAD_ALONG[k], PAD_ACROSS)
        pad.set_actor_location(unreal.Vector(x, y, pad.get_actor_location().z), False, False)
    for k, pad in sorted(p.items()):
        pad.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=0.0, yaw=PAD_YAW), False)
        loc = pad.get_actor_location()
        flatten('AIRPAD_Pad_%d' % k, loc.x, loc.y, PAD_YAW)
    seat_pads(p)
    # Landing points follow the pads (index = pad number - 1); point 2 was 13.5 m off its pad before this.
    base = [a for a in all_actors() if a.get_actor_label() == 'AirPatrol_South'][0]
    origin = base.get_actor_location()
    points = []
    for k in sorted(p):
        loc = p[k].get_actor_location()
        points.append(unreal.Vector(loc.x, loc.y, ground(loc.x, loc.y) or loc.z) - origin)
    base.set_editor_property('landing_points', points)
    print('landing points', [(round(v.x), round(v.y)) for v in points])


def step_align():
    for k, pad in sorted(pads().items()):
        rot = pad.get_actor_rotation()
        pad.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=0.0, yaw=PAD_YAW), False)
        print('pad %d yaw %.1f -> %.1f' % (k, rot.yaw, PAD_YAW))


# ---- berms --------------------------------------------------------------------------------------------------------
def rubble_components():
    comps = {}
    for a in all_actors():
        if not a.get_actor_label().startswith('BER_ISM_'):
            continue
        for comp in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            mesh = comp.static_mesh
            if mesh is not None and mesh.get_name() in RUBBLE_MESHES:
                comps[mesh.get_name()] = (a, comp)
    return comps


def berm_points():
    """Points along the outline of the field shape, BERM_OFFSET outside it, skipping lane mouths and ruins."""
    rnd = random.Random(1201)
    boxes = ruin_boxes()
    points = []
    for rect in field_shape_cache():
        name, cx, cy, ha, hc, yaw = rect
        r = math.radians(yaw)
        edges = [((-ha, -hc), (ha, -hc)), ((ha, -hc), (ha, hc)), ((ha, hc), (-ha, hc)), ((-ha, hc), (-ha, -hc))]
        for (u0, v0), (u1, v1) in edges:
            length = math.hypot(u1 - u0, v1 - v0)
            n = max(1, int(length / BERM_SPACING))
            nu, nv = (v1 - v0) / length, -(u1 - u0) / length    # outward normal of a counter-clockwise outline
            for k in range(n):
                t = (k + rnd.uniform(0.2, 0.8)) / n
                off = rnd.uniform(*BERM_OFFSET)
                u = u0 + (u1 - u0) * t + nu * off
                v = v0 + (v1 - v0) * t + nv * off
                x = cx + u * math.cos(r) - v * math.sin(r)
                y = cy + u * math.sin(r) + v * math.cos(r)
                # Outside every other part of the field (no berm across a lane mouth or between apron and lane).
                if field_distance(x, y) < BERM_OFFSET[0] * 0.8 or under_ruin(x, y, boxes):
                    continue
                points.append((x, y, rnd))
    return points


def step_berms():
    comps = rubble_components()
    names = sorted(comps)
    added = []
    for x, y, rnd in berm_points():
        z = ground(x, y)
        if z is None:
            continue
        name = names[rnd.randrange(len(names))]
        actor, comp = comps[name]
        scale = rnd.uniform(0.75, 1.25)
        tf = unreal.Transform(unreal.Vector(x, y, z - 8.0),
                              unreal.Rotator(roll=rnd.uniform(-6, 6), pitch=rnd.uniform(-6, 6), yaw=rnd.uniform(0, 360)),
                              unreal.Vector(scale, scale, scale * rnd.uniform(0.7, 1.0)))
        actor.modify()
        comp.modify()
        comp.add_instance(tf, True)
        # Locations, not indices: later clears shift instance indices.
        added.append({'owner': actor.get_actor_label(), 'comp': comp.get_name(), 'mesh': name, 'loc': [x, y]})
    with open(OUT + 'berms.json', 'w') as handle:
        json.dump(added, handle, indent=1)
    print('berms: %d rubble instances on the field edge' % len(added))


BERM_BAND = (-100.0, BERM_OFFSET[1] + 250.0)


def step_unberm():
    """Removes every rubble-HISM instance in the berm band round the strip (the berms, and loose rubble there)."""
    removed = 0
    for actor, comp in rubble_components().values():
        doomed = []
        for i in range(comp.get_instance_count()):
            p = comp.get_instance_transform(i, True).translation
            if BERM_BAND[0] <= field_distance(p.x, p.y) <= BERM_BAND[1]:
                doomed.append(i)
        if doomed:
            actor.modify()
            comp.modify()
        for index in reversed(doomed):
            removed += 1 if comp.remove_instance(index) else 0
    print('unberm: removed %d rubble instances in the berm band' % removed)


# ---- dressing -----------------------------------------------------------------------------------------------------
def spawn_mesh(path, label, loc, yaw, scale=(1.0, 1.0, 1.0), materials=None, collision=False):
    mesh = unreal.load_asset(path)
    actor = actors_sub().spawn_actor_from_object(mesh, unreal.Vector(*loc), unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw))
    actor.set_actor_label(label)
    actor.set_folder_path('Mission/AirPatrolBase/Dressing')
    actor.set_actor_scale3d(unreal.Vector(*scale))
    comp = actor.static_mesh_component
    if not collision:
        comp.set_collision_profile_name('NoCollision')
    comp.set_editor_property('can_ever_affect_navigation', collision)
    for slot, mat in enumerate(materials or []):
        comp.set_material(slot, unreal.load_asset(mat))
    return actor


def spawn_bp(path, label, loc, yaw):
    cls = unreal.load_class(None, path + '.' + path.rsplit('/', 1)[1] + '_C')
    actor = actors_sub().spawn_actor_from_class(cls, unreal.Vector(*loc), unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw))
    actor.set_actor_label(label)
    actor.set_folder_path('Mission/AirPatrolBase/Dressing')
    return actor


def spawn_decal(material, label, x, y, size, yaw):
    z = ground(x, y) or 0.0
    actor = actors_sub().spawn_actor_from_class(unreal.DecalActor, unreal.Vector(x, y, z),
                                                unreal.Rotator(roll=yaw - 90.0, pitch=-90.0, yaw=0.0))
    actor.set_actor_label(label)
    actor.set_folder_path('Mission/AirPatrolBase/Dressing')
    actor.decal.set_decal_material(unreal.load_asset(material))
    actor.decal.set_editor_property('decal_size', unreal.Vector(120.0, size[0], size[1]))
    return actor


def lamp(label, x, y, colour, blink=None, sphere=False, z=None, radius=12.0, height=10.0):
    gz = ground(x, y) if z is None else z
    shape = SPHERE_SHAPE if sphere else LAMP_SHAPE
    loc = (x, y, gz + (0.0 if sphere else height / 2.0))
    actor = spawn_mesh(shape, label, loc, 0.0, scale=(radius / 50.0, radius / 50.0, (radius if sphere else height) / 100.0),
                       materials=[FIELD_DIR + 'MI_LandingField_Lamp_' + colour])
    comp = actor.static_mesh_component
    comp.set_cast_shadow(False)
    if blink:
        for index, value in enumerate(blink):
            comp.set_custom_primitive_data_float(index, value)
    return actor


def pad_corners(loc, inset=60.0):
    s = PAD_HALF - inset
    r = math.radians(PAD_YAW)
    return [(loc.x + u * math.cos(r) - v * math.sin(r), loc.y + u * math.sin(r) + v * math.cos(r))
            for u, v in ((s, s), (s, -s), (-s, -s), (-s, s))]


def pad_along(pad):
    loc = pad.get_actor_location()
    r = math.radians(ROW_YAW)
    dx, dy = loc.x - ROW_ORIGIN[0], loc.y - ROW_ORIGIN[1]
    return dx * math.cos(r) + dy * math.sin(r), -dx * math.sin(r) + dy * math.cos(r)


def step_dress():
    step_undress(quiet=True)
    p = pads()
    rnd = random.Random(77)
    count = 0
    order = sorted(p, key=lambda k: pad_along(p[k])[0])          # 4, 3, 2, 1 along the row
    # Green lamps at each pad's corners; the blink sweeps down the row (phase per pad).
    for n, k in enumerate(order):
        pad = p[k]
        loc = pad.get_actor_location()
        top = loc.z + pad.static_mesh_component.static_mesh.get_bounding_box().max.z
        for c, (x, y) in enumerate(pad_corners(loc)):
            lamp('AF_Lamp_Pad%d_%d' % (k, c), x, y, 'Green', blink=(n * 0.25 + c * 0.04, 0.6, 1.2), z=top, height=8.0)
            count += 1
    # Round 3 (critic r2): masts, drums, flags and taxi lamps are per-pad kits now (airfield_round3.step_kits);
    # the blue barrel stacks and the copy-paste skid marks across the gaps are gone.
    print('dress: %d actors' % count)


def step_undress(quiet=False):
    gone = 0
    for a in all_actors():
        if a.get_actor_label().startswith('AF_'):
            actors_sub().destroy_actor(a)
            gone += 1
    if not quiet:
        print('undress: %d' % gone)


def step_save():
    unreal.SystemLibrary.execute_console_command(world(), 'RebuildNavigation')
    state = {'n': 0}

    def _wait():
        state['n'] += 1
        if state['n'] < 30:
            return False
        if unreal.NavigationSystemV1.is_navigation_being_built(world()):
            return False
        ok = unreal.EditorLoadingAndSavingUtils.save_packages(
            [unreal.find_package('/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin')], True)
        size = os.path.getsize('D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Maps/GerMissions/Ger_Berlin.umap')
        print('saved', ok, 'size', size)
        return True
    globals()['_defer'] = _wait


def run_step(name, *args):
    _SHAPE.clear()
    steps = {'layout': step_layout, 'seat': step_seat, 'record': step_record, 'clear': step_clear, 'align': step_align, 'berms': step_berms,
             'unberm': step_unberm, 'dress': step_dress, 'undress': step_undress, 'save': step_save}
    steps[name](*args)
"""Where do the air patrol's paths (every landing point -> every patrol point, every agent) cross the AF_Fence lines
and the AF_ props? Exec through berlin_editor_server after airfield_build.py's text (needs row_point/ROW_*)."""
import math
import unreal

W = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
FILTERS = {a: unreal.load_class(None, '/Game/RTS_Survival/Blueprints/Nav/Filters/RTS_NavFilter_%s.RTS_NavFilter_%s_C' % (n, n))
           for a, n in (('Character', 'Characters'), ('LightTank', 'LightTanks'), ('MediumTank', 'MediumTanks'),
                        ('HeavyTank', 'HeavyTanks'))}


def to_row(x, y):
    r = math.radians(ROW_YAW)
    dx, dy = x - ROW_ORIGIN[0], y - ROW_ORIGIN[1]
    return dx * math.cos(r) + dy * math.sin(r), -dx * math.sin(r) + dy * math.cos(r)


navs = {}
for nav in unreal.GameplayStatics.get_all_actors_of_class(W, unreal.RecastNavMesh):
    navs.setdefault(next((a for a in ('LightTank', 'MediumTank', 'HeavyTank') if a in nav.get_name()), 'Character'), nav)
acts = unreal.GameplayStatics.get_all_actors_of_class(W, unreal.Actor)
fence_spans = []
props = []
for a in acts:
    label = a.get_actor_label()
    if label.startswith('AF_Fence_'):
        o, e = a.get_actor_bounds(False)
        al, ac = to_row(o.x, o.y)
        fence_spans.append((ac, al - 250.0, al + 250.0, label))
    elif label.startswith(('AF_Kit_Pallet', 'AF_Kit_Mast', 'AF_Supply_', 'AF_Yard_', 'AF_EndFlag')):
        o, e = a.get_actor_bounds(False)
        if max(e.x, e.y) < 800:
            props.append((o.x, o.y, max(e.x, e.y) + 60.0, label))
base = [a for a in acts if a.get_actor_label() == 'AirPatrol_South'][0]
origin = base.get_actor_location()
patrol = [origin + p for p in base.get_editor_property('patrol_points')]
landing = [origin + p for p in base.get_editor_property('landing_points')]
crossings = {}
prop_hits = {}
for i, start in enumerate(landing):
    for agent in ('LightTank', 'MediumTank', 'HeavyTank', 'Character'):
        for j, goal in enumerate(patrol):
            g = unreal.NavigationSystemV1.project_point_to_navigation(W, goal, navs[agent], None,
                                                                      unreal.Vector(800, 800, 400)) or goal
            p = unreal.NavigationSystemV1.find_path_to_location_synchronously(W, start + unreal.Vector(0, 0, 30), g,
                                                                            navs[agent], FILTERS[agent])
            pts = list(p.get_editor_property('path_points')) if p else []
            for k in range(len(pts) - 1):
                a, b = pts[k], pts[k + 1]
                n = max(1, int((b - a).length() / 40.0))
                for s in range(n + 1):
                    q = a + (b - a) * (s / n)
                    al, ac = to_row(q.x, q.y)
                    for fac, a0, a1, label in fence_spans:
                        if abs(ac - fac) < 50.0 and a0 <= al <= a1:
                            crossings.setdefault(label, set()).add('%s L%d->P%d' % (agent[:5], i + 1, j))
                    for px, py, r, label in props:
                        if math.hypot(q.x - px, q.y - py) < r:
                            prop_hits.setdefault(label, set()).add('%s L%d->P%d' % (agent[:5], i + 1, j))
print('fence pieces crossed:', len(crossings))
for label in sorted(crossings):
    print('  ', label, sorted(crossings[label]))
print('props on paths:', len(prop_hits))
for label in sorted(prop_hits):
    print('  ', label, sorted(prop_hits[label])[:6])
