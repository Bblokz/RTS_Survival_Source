"""Automatic hatch specs for every crew-leavable wreck mesh, from its family (name rules) and measured body.

auto_spec(name, mesh_info) -> spec dict for make_plans (canonical frame). hatch_specs.SPECS entries override these.
Families encode the real vehicles' hatch layout; positions come from the measured body box, roof rays and side
rays, so they follow each mesh's geometry. Low-poly wrecks rarely model the lids: the basis text says so.
"""
import math
import re

import numpy as np

import autoframe as af
import geomlib as g

# Hulls whose front is not +X (checked on the overview sheets): mesh name -> frame_yaw.
HULL_FRAME_YAW = {'SM_OpelDestroyed__71487': -90.0}  # nomadic Opel Blitz wreck: cab at local +Y
# Turrets whose automatic forward estimate (barrel tip) is off: mesh name -> mesh-local yaw the turret faces.
# Every other turret faces +X (checked on the overview sheets); only these wreck turrets are modelled knocked askew.
TURRET_FORWARD_YAW = {'SM_Destroyed_Tiger1_Turret': -30.0, 'SM_Destroyed_TigerH1_TwinGun_Turret': -30.0}
ASKEW_TURRETS = {'SM_PanzerIIIJ_Destroyed_Turret', 'SM_PanzerIIIJ_Radixite_Destroyed_Turret',
                 'SM_PanzerIIIJ_Rocket_Destroyed_Turret', 'SM_Destroyed_MS1_Turret'}  # barrel-tip estimate
# Panzer1_Saw: a saw arm; PanzerIIIM_SpacedArmor turret: only the spaced-armour skirt frame, no turret body.
# Plans that looked wrong on the plan sheets: do not apply until fixed by hand (hatch_specs.SPECS) or re-checked.
# Plans that looked wrong on the plan sheets and could not be fixed honestly: do not apply. (All 14 flagged in the
# first pass were fixed by hand: hatch_specs.PATCHES, the open_spg family for the Hetzer mortar carrier, NO_CREW.)
FLAGGED = {}
# Door / Side sills set by hand after the door close-ups (mesh -> canonical z), where the floor ray is wrong.
SILL_Z = {
    'SM_Destroyed_BAHull': 92.0,     # modelled door outline on both sides: x -30..24, z 92..157
    'SM_Destroyed_SMK_Hull': 177.0,  # superstructure side wall: lower edge ~175, fender deck 151
    'SM_T35_Destroyed': 173.0,       # vertical superstructure wall on the skirt deck (z 165): hatch edge 8 cm up
    'SM_DestroyedGerAircraftBase_Mount': 119.0,  # open cab: floor 118-121 beside the seats (seats 140-150)
    'SM_DestroyedGerArmory_Mount': 116.0,        # open cab: floor 113-120 beside the seats
    'SM_DestroyedGerMedFactory_Mount': 119.0,    # open cab: floor 119, seats 141
    'SM_OpelDestroyed__71487': 106.0,            # cab floor 106-107 (right floor ray caught a fender plate at 75)
    'SM_Destroyed_Zil_Damaged': 115.0,           # cab floor 113-117 (cab x 56..167, bottom edge 107)
}
# Door x set by hand (canonical), where the door is modelled off the automatic position.
DOOR_X = {'SM_Destroyed_BAHull': -3.0,
          'SM_Destroyed_Zil_Damaged': 105.0}  # auto x fell on the cargo bed; cab door x 60..165
# Compartment_PzIVF1_Assault: sandbag add-on in the Turret slot of Env_Dest_PZIV_Assault, on SM_PanzerIV_Destroyed_Hull
# (which has its own HullTop/Belly/Rear). Sdkfz-140_Turret: gun + frame bars only; the Sdkfz140 hull carries the exits.
# Ground plane (Belly / Rear z) where the 2nd-percentile footprint z is wrong (raised fenders, skirts, debris and
# sunken parts skew it). Value = the flat track run: the lowest 4 cm band holding >= 12% of the upward rays under
# the track bands. Each one checked on a side view (gsheet_*.png); tilted wrecks (IS-1, Panther II), Pz 38(t),
# PZ1 15cm, Sturmtiger and T-35 keep the percentile value because the track run was wrong there.
GROUND_Z = {
    'SM_Destroyed_E25': 8.3, 'SM_Destroyed_E25_Assault': 8.4, 'SM_Destroyed_E25_Hunter': 8.3,
    'SM_Destroyed_Hull_TigerH1_ASPS': 2.1, 'SM_Destroyed_JagdPanther': -1.9, 'SM_Destroyed_JagdPanther_Bollwerk': -1.8,
    'SM_Destroyed_JagdPanther_Pfeil': -1.9, 'SM_Destroyed_JagdPanzerIV70_Ambush': 3.0,
    'SM_Destroyed_Jaguar_Flanker_Hull': -1.8, 'SM_Destroyed_jaguar_Hull': -1.8, 'SM_Destroyed_KV_1S_Hull': -9.5,
    'SM_Destroyed_Marder': -0.5, 'SM_Destroyed_Marder_DualBarrel': -0.5, 'SM_Destroyed_Maus_AA_Hull': 11.3,
    'SM_Destroyed_Maus_Hull': -7.4, 'SM_Destroyed_PantherD_Hull': -1.9, 'SM_Destroyed_PzI150mmBison_DF': -2.4,
    'SM_Destroyed_SMK_Hull': 0.0, 'SM_Destroyed_Sdkfz140': -0.5, 'SM_Destroyed_T28': -2.3,
    'SM_HetzerDestroyed': 0.4, 'SM_HetzerFlame_Destroyed': 0.4, 'SM_HetzerMortar_Destroyed': 0.4,
    'SM_PanzerIIIJ_Radixite_Destroyed_Hull': -0.6, 'SM_PanzerIIIM_Overcharged_Destroyed_Hull': -1.9,
    'SM_PanzerIIIM_SpacedArmor_Destroyed_Hull': -1.8, 'SM_SU85_Destroyed': 11.5, 'SM_StugIII_Destroyed': -1.6,
    'SM_Destroyed_IS-3_Hull': -10.4,
}

NO_CREW = {'SM_Destroyed_Panzer1_Saw', 'SM_PanzerIIIM_SpacedArmor_Destroyed_Turret',
           'SM_Destroyed_Compartment_PzIVF1_Assault', 'SM_Sdkfz-140_Turret_Destroyed'}

FAMILY_RULES = [
    # (regex on mesh name, family)
    (r'Panzer1_Saw', 'none'),
    (r'PzIVG_DoubleTurret', 'hull_ger'),  # a whole Pz IV hull with its turrets merged in
    (r'Sdkfz-140_Turret|Sdkfz140_AA_Turret|PzIIIAA_.*Turret|Ostwind_Destroyed_Turret', 'open_turret'),
    (r'HetzerMortar', 'open_spg'),  # roofless mortar carrier: the crew vaults over the compartment walls
    (r'_Turret|Turret_|Turret\d|Turret$|^KV5_Turret', 'turret'),
    (r'Compartment_PzIVF1_Assault', 'casemate_part'),
    (r'StugIII|Hetzer|E25|JagdPanther|Sturmtiger|SturmTiger|Brummbar|JagdPanzerIV70|SU85|ISU152', 'casemate'),
    (r'Marder|Wespe|PanzerJager|PZ1_15cm|PzI150mm|SU76', 'open_spg'),
    (r'Sdkfz250|sdkfz251|Sdkfz251', 'halftrack_apc'),
    (r'Sdkfz7Flak', 'halftrack_flak'),
    (r'PanzerWerfer', 'halftrack_cab'),
    (r'Kettenkrad', 'kettenkrad'),
    (r'Keubel', 'car'),
    (r'Opel|_Mount$|Zil|ZIS5V|SovietTanker|BM13|GAZMM72K', 'truck'),
    (r'BTR152A|Sdkfz234_3', 'open_armoured_car'),
    (r'BAHull|Sdkfz231|PumaHull|Puma_.*_Hull', 'armoured_car'),
    (r'T34Hull|T44', 'hull_t34'),
    (r'KV1_|KV_1S|KV-2_Hull|KV5_|IS-1_Hull|IS6_Hull|SMK_Hull', 'hull_kv'),
    (r'IS-3_Hull', 'hull_is3'),
    (r'T28$|T35_|BT-7_Hull|Destroyed_T26$|MS1_Hull', 'hull_rus_light'),
    (r'Panzer1$|PZII|PZ38t|Pz38t|Sdkfz140', 'hull_ger_light'),
    (r'.*', 'hull_ger'),
]

TURRET_RULES = [
    # (regex, turret family)
    (r'PanzerIII.*Turret', 'pz34_sidedoors'),
    (r'Tiger1_Turret|TigerH1_TwinGun', 'tiger1'),
    (r'Tiger2_Turret|TigerII_Rocketeer|E50_Turret', 'tiger2'),
    (r'PantherD_Turret|PantherII_Turret', 'panther'),
    (r'Maus_Turret', 'two_roof'),
    (r'T3485|T34100|T44_|IS-1_Turret|IS_2Turret|IS-3_Turret|IS6_Turret|KV_1S_Turret|KV5_Turret|T28Turret|SMK',
     'two_roof'),
    (r'KV-2_Turret', 'kv2'),
    (r'.*', 'one_roof'),
]

SOVIET_HINT = re.compile(r'T34|T44|KV|IS-|IS_|IS6|SMK|T28|T35|BT-7|T26|MS1|SU76|SU85|ISU|BA|BM13|GAZ|Zil|ZIS|'
                         r'SovietTanker|BTR')


def family_of(name):
    for pattern, family in FAMILY_RULES:
        if re.search(pattern, name):
            return family
    return 'hull_ger'


def turret_family(name):
    for pattern, family in TURRET_RULES:
        if re.search(pattern, name):
            return family
    return 'one_roof'


def _on_roof(body, x, y, min_z, below=None):
    z = g.top_z(body.vertices, body.triangles, x, y, below=below)
    return z is not None and z >= min_z, z


def _roof_spot(body, x, y, min_z, step=8.0, tries=6, below=None):
    """Nearest point to (x, y) along X whose roof ray lands at or above min_z (skips ring holes, gaps)."""
    for k in range(tries + 1):
        for sign in ((1, -1) if k else (1,)):
            cx = x + sign * k * step
            ok, _ = _on_roof(body, cx, y, min_z, below)
            if ok:
                return cx, y
    return x, y


def _rear_item(body, kind='Rear', out=0.0):
    """Rear crawl exit under the rear plate: the centreline, or the nearest offset whose crawl path (20 cm up,
    70 cm back) is clear of fuel drums, racks and debris."""
    probe_z = body.ground + 0.35 * (body.roof - body.ground)
    y = body.cy
    for offset in (0.0, -0.35, 0.35, -0.6, 0.6):
        cand = body.cy + offset * body.half_width
        hit = g.surface_along(body.vertices, body.triangles, (-3000.0, cand, probe_z), (1, 0, 0))
        if hit is None:
            continue
        clear = g.raycast(body.vertices, body.triangles, (hit[0] - 5.0, cand, body.ground + 20.0), (-1, 0, 0))
        if clear is None or clear >= 70.0 or hit[0] - 5.0 - clear >= body.x0 - 5.0:
            y = cand
            break
    return {'kind': kind, 'x': 'rear', 'y': y, 'probe_z': probe_z, 'out': out}


def _belly(body):
    return {'kind': 'Belly', 'at': (body.x1 - 0.38 * body.length, body.cy + 0.15 * body.half_width), 'z': 'ground'}


def _side_wall_top(body, x, side, z_probe):
    """(y, z) on top of a side wall at x: side ray at z_probe, then a roof ray just inside the wall."""
    sign = -1.0 if side == 'left' else 1.0
    z_min = body.ground + 0.4 * (z_probe - body.ground)
    hit = None
    while z_probe >= z_min:
        hit = g.surface_along(body.vertices, body.triangles, (x, _ray_y(body, side), z_probe), (0, -sign, 0))
        # a wall on this side; a ray that crossed an open compartment to the far wall does not count
        if hit is not None and (hit[1] - body.cy) * sign >= 0.4 * body.half_width:
            break
        hit = None
        z_probe -= 12.0
    if hit is None:
        return None
    y = hit[1] - sign * 3.0
    z = g.top_z(body.vertices, body.triangles, x, y)
    rim = _wall_rim(body, x, y, sign) if z is not None else None
    return rim if rim else (y, z)


def _wall_rim(body, x, y, sign):
    """Inner top edge of a wall whose outer face slopes: walk inward from the side-ray hit until the top drops
    18 cm or more into the compartment; the last sample before the drop is the rim, if the sample outside it is
    within 6 cm (a real wall top, not a thin rail or pole). None if no drop is found within 36 cm."""
    ks = list(range(-8, 38, 2))
    zs = [g.top_z(body.vertices, body.triangles, x, y - sign * k) for k in ks]
    for i in range(1, len(ks) - 1):
        a, b, out = zs[i], zs[i + 1], zs[i - 1]
        if a is None or out is None:
            continue
        if (b is None or a - b >= 18.0) and abs(out - a) <= 6.0:
            return y - sign * ks[i], a
    return None


def hull_items(name, family, body):
    items = []
    L, hw, cy = body.length, body.half_width, body.cy
    roof_min = body.roof - 40.0
    if family in ('hull_ger', 'hull_ger_light'):
        x = body.x1 - 0.26 * L
        # deck height in the front third: roof rays start just above it, so launchers, merged turrets or racks
        # built over the driver's position do not catch the socket
        rows_all, cols_all = np.indices(body.mask.shape)
        xs_all = body.grid.u_min + (cols_all + 0.5) * af.CM
        front = body.mask & (xs_all >= body.x1 - 0.35 * L) & (xs_all <= body.x1 - 0.1 * L)
        deck = float(np.nanpercentile(np.where(front, body.height, np.nan), 60))
        pairs = [(-1, 'left')] if family == 'hull_ger_light' else [(-1, 'left'), (1, 'right')]
        for sign, side in pairs:
            px, py = _roof_spot(body, x, cy + sign * 0.42 * hw, min(roof_min, deck - 30.0), below=deck + 25.0)
            items.append({'kind': 'HullTop', 'at': (px, py), 'exit': side, 'below': deck + 25.0})
        items += [_belly(body), _rear_item(body)]
        basis = ('reference: driver%s hatch%s on the hull roof in front of the turret (x = front - 26%% of the '
                 'body), Pz-style floor hatch, rear crawl exit' % (
                     '' if family == 'hull_ger_light' else '/radio operator', '' if family == 'hull_ger_light'
                     else 'es'))
    elif family == 'hull_t34':
        px, py = _roof_spot(body, body.x1 - 0.14 * L, cy - 0.22 * hw, body.ground + 0.45 * (body.roof - body.ground))
        items += [{'kind': 'HullTop', 'at': (px, py), 'exit': 'left'}, _belly(body), _rear_item(body)]
        basis = 'reference: T-34/T-44 driver hatch on the glacis left of centre, floor hatch, rear crawl exit'
    elif family == 'hull_is3':
        px, py = _roof_spot(body, body.x1 - 0.2 * L, cy, roof_min)
        items += [{'kind': 'HullTop', 'at': (px, py), 'exit': 'left' if py <= cy else 'right'}, _belly(body), _rear_item(body)]
        basis = 'reference: IS-3 driver hatch in the pike-nose roof, floor hatch, rear crawl exit'
    elif family == 'hull_kv':
        items += [_belly(body), _rear_item(body)]
        basis = 'reference: KV/IS-1/2 style hull without crew roof hatches; floor hatch + rear crawl exit'
    elif family == 'hull_rus_light':
        px, py = _roof_spot(body, body.x1 - 0.18 * L, cy, roof_min - 30.0)
        items += [{'kind': 'HullTop', 'at': (px, py), 'exit': 'left' if py <= cy else 'right'}, _belly(body), _rear_item(body)]
        basis = 'reference: driver hatch at the front centre, floor hatch, rear crawl exit'
    elif family in ('casemate', 'casemate_part'):
        rows_all, cols_all = np.indices(body.mask.shape)
        xs_all = body.grid.u_min + (cols_all + 0.5) * af.CM
        ys_all = body.grid.v_max - (rows_all + 0.5) * af.CM
        in_box = (xs_all >= body.x0) & (xs_all <= body.x1) & (ys_all >= body.y0) & (ys_all <= body.y1)
        top = float(np.nanpercentile(np.where(body.mask & in_box, body.height, np.nan), 99.5))
        mask = body.mask & in_box & (np.nan_to_num(body.height, nan=-1e9) > top - 25.0)
        rows, cols = np.nonzero(mask)
        rx0 = body.grid.u_min + cols.min() * af.CM
        rx1 = body.grid.u_min + (cols.max() + 1) * af.CM
        ry1 = body.grid.v_max - rows.min() * af.CM
        ry0 = body.grid.v_max - (rows.max() + 1) * af.CM
        hx = rx0 + 0.3 * (rx1 - rx0)
        half = (ry1 - ry0) / 2.0
        for sign, side in ((-1, 'left'), (1, 'right')):
            px, py = _roof_spot(body, hx, (ry0 + ry1) / 2 + sign * 0.45 * half, top - 45.0)
            items.append({'kind': 'HullTop', 'at': (px, py), 'exit': side})
        if family == 'casemate':
            items += [_belly(body), _rear_item(body)]
        basis = ('reference: commander/loader roof hatches at the rear third of the casemate roof (roof found as the '
                 'top plateau), floor hatch, rear crawl exit')
    elif family == 'open_spg':
        x = body.x0 + 0.28 * L
        z_probe = body.ground + 0.75 * (body.top - body.ground)
        for side in ('left', 'right'):
            wall = _side_wall_top(body, x, side, z_probe)
            if wall:
                items.append({'kind': 'OpenTop', 'at': (x, wall[0]), 'z': wall[1], 'exit': side})
        items.append(_rear_item(body))
        basis = 'reference: open fighting compartment at the rear: OpenTop on both side walls + rear crawl exit'
    elif family == 'halftrack_apc':
        x = body.x0 + 0.38 * L
        z_probe = body.ground + 0.72 * (body.top - body.ground)
        for side in ('left', 'right'):
            wall = _side_wall_top(body, x, side, z_probe)
            if wall:
                items.append({'kind': 'OpenTop', 'at': (x, wall[0]), 'z': wall[1], 'exit': side})
        items.append(_rear_door(body))
        basis = 'reference: Sd.Kfz. 250/251 open troop compartment (OpenTop both walls) + rear door'
    elif family == 'halftrack_flak':
        x = body.x0 + 0.35 * L
        z_probe = body.ground + 0.55 * (body.roof - body.ground)
        for side in ('left', 'right'):
            wall = _side_wall_top(body, x, side, z_probe)
            if wall:
                items.append({'kind': 'OpenTop', 'at': (x, wall[0]), 'z': wall[1], 'exit': side})
        items += _door_pair(body, body.x1 - 0.42 * L)
        basis = 'reference: Sd.Kfz. 7 open gun platform (OpenTop both sides) + open cab seats (Door both sides)'
    elif family in ('truck', 'halftrack_cab'):
        items += _door_pair(body, body.x1 - 0.30 * L)
        basis = 'reference: cab doors on both sides (x = front - 30% of the body), socket at the sill (cab floor)'
    elif family == 'car':
        items += _door_pair(body, body.cx + 0.05 * L)
        basis = 'reference: Kubelwagen doors both sides'
    elif family == 'kettenkrad':
        x = body.cx
        wall = _side_wall_top(body, x, 'left', body.ground + 0.6 * (body.top - body.ground))
        if wall:
            items.append({'kind': 'OpenTop', 'at': (x, wall[0]), 'z': wall[1], 'exit': 'left'})
        basis = 'reference: driver seat, OpenTop to the left'
    elif family == 'armoured_car':
        items += _door_pair(body, body.cx, height_frac=0.62)
        basis = 'reference: armoured car hull side doors (both sides, mid-length)'
    elif family == 'open_armoured_car':
        x = body.cx - 0.1 * L
        z_probe = body.ground + 0.7 * (body.top - body.ground)
        for side in ('left', 'right'):
            wall = _side_wall_top(body, x, side, z_probe)
            if wall:
                items.append({'kind': 'OpenTop', 'at': (x, wall[0]), 'z': wall[1], 'exit': side})
        basis = 'reference: open-topped fighting compartment, OpenTop on both side walls'
    else:
        basis = 'no rule'
    for item in items:
        if item['kind'] == 'Door' and name in SILL_Z:
            item['sill'] = SILL_Z[name]
        if item['kind'] == 'Door' and 'side' in item and name in DOOR_X:
            item['x'] = DOOR_X[name]
    if name in SILL_Z or name in DOOR_X:
        basis += '; door sill%s set by hand from the close-up' % (' and x' if name in DOOR_X else '')
    if re.search(r'T35_|SMK_Hull', name):
        # multi-turret heavies: hull side hatches (contract table), on the superstructure side above the tracks
        z = body.ground + 0.8 * (body.roof - body.ground)
        for side in ('left', 'right'):
            sign = -1.0 if side == 'left' else 1.0
            hit = g.surface_along(body.vertices, body.triangles, (body.cx, _ray_y(body, side), z), (0, -sign, 0))
            sill = SILL_Z.get(name) if name in SILL_Z else (
                None if hit is None else g.top_z(body.vertices, body.triangles, body.cx, hit[1] - sign * 12.0, below=z))
            items.append({'kind': 'Side', 'side': side, 'x': body.cx, 'z': z, 'sill': sill, 'ray_y': _ray_y(body, side)})
        basis += ('; hull side hatches both sides at mid-length (reference, no hatch modelled); socket at the hatch '
                  'sill on the superstructure wall (set by hand from the close-up)')
    return items, basis


def _ray_y(body, side):
    return body.y0 - 60.0 if side == 'left' else body.y1 + 60.0


def _door_pair(body, x, height_frac=0.55):
    """Cab / side doors at x. The side rays find the wall at a probe height (height_frac of the local cab height,
    lowered in 10 cm steps until both side rays hit the body: open cabs). The socket goes at the SILL: the cab floor
    found by a ray straight down just inside that wall (12 cm in), unless SILL_Z sets it by hand."""
    xs = body.vertices[:, 0]
    near = np.abs(xs - x) < 0.12 * body.length
    cab_top = float(np.percentile(body.vertices[near, 2], 98)) if near.sum() > 10 else body.roof
    z = body.ground + height_frac * (cab_top - body.ground)
    hits = [None, None]
    while z > body.ground + 30.0:
        hits = [g.surface_along(body.vertices, body.triangles, (x, _ray_y(body, side), z),
                                (0, 1 if side == 'left' else -1, 0)) for side in ('left', 'right')]
        if all(h is not None for h in hits):
            break
        z -= 10.0
    items = []
    for side, hit in zip(('left', 'right'), hits):
        sign = -1.0 if side == 'left' else 1.0
        sill = None
        if hit is not None:
            sill = _floor_below(body, [(x + dx, hit[1] - sign * inset) for dx in (-20, -10, 0, 10, 20)
                                       for inset in (12, 22, 32)], z)
        items.append({'kind': 'Door', 'side': side, 'x': x, 'z': z, 'sill': sill, 'ray_y': _ray_y(body, side)})
    return items


def _floor_below(body, points, z_from):
    """Floor height inside an opening: median of rays straight down from z_from over a small patch just inside the
    wall (one ray alone can catch a fender edge or a seat corner). None if most rays find nothing above ground+20."""
    zs = [g.top_z(body.vertices, body.triangles, px, py, below=z_from) for px, py in points]
    zs = [z for z in zs if z is not None and z >= body.ground + 20.0]
    if len(zs) < 0.5 * len(points):
        return None
    return float(np.median(zs))


def _rear_door(body):
    """Rear troop door (Sd.Kfz. 250/251): x from a ray from behind at 70 cm; sill = floor just inside the door."""
    probe_z = body.ground + 70.0
    hit = g.surface_along(body.vertices, body.triangles, (-3000.0, body.cy, probe_z), (1, 0, 0))
    sill = None
    if hit is not None:
        sill = _floor_below(body, [(hit[0] + inset, body.cy + dy) for dy in (-20, -10, 0, 10, 20)
                                   for inset in (12, 22, 32)], probe_z)
    return {'kind': 'Door', 'x': 'rear', 'y': body.cy, 'probe_z': probe_z, 'sill': sill}


def open_turret_items(body):
    """Open-topped turret / gun mount: OpenTop on the top of both side walls at the middle."""
    items = []
    z_probe = body.ground + 0.5 * (body.top - body.ground)
    for side in ('left', 'right'):
        wall = _side_wall_top(body, body.cx, side, z_probe)
        if wall and wall[1] is not None:
            items.append({'kind': 'OpenTop', 'at': (body.cx, wall[0]), 'z': wall[1], 'exit': side})
    if items:
        return items, 'open-topped turret: OpenTop on top of both side walls at mid-length'
    # open frame without walls (Sd.Kfz. 140 mount): roof ray near each side edge
    for y_range, side in (((body.y0, body.cy - 0.4 * body.half_width), 'left'),
                          ((body.cy + 0.4 * body.half_width, body.y1), 'right')):
        spot = af.highest_spot(body, (body.x0, body.x1), y_range, size=3)
        if spot:
            items.append({'kind': 'OpenTop', 'at': (spot[0], spot[1]), 'z': spot[2], 'exit': side})
    return items, 'open gun mount without walls: OpenTop on the highest frame point of each side half'



def turret_items(name, body):
    family = turret_family(name)
    items = []
    L, hw = body.length, body.half_width
    # cupola / main hatch: robust highest spot in the rear 70 %, below thin open lids
    # inner part of the roof only (edges carry racks, stowage boxes, rails)
    spot = af.highest_spot(body, (body.x0 + 0.1 * L, body.x1 - 0.3 * L), (body.cy - 0.75 * hw, body.cy + 0.75 * hw),
                           size=7)
    if spot is None:
        spot = (body.cx, body.cy, body.roof)
    cx, cy, cz = spot
    side = 'left' if cy <= body.cy else 'right'
    items.append({'kind': 'TurretTop', 'at': (cx, cy), 'exit': side})
    basis = 'TurretTop at the highest roof spot (cupola) of the rear 70%%; exits %s' % side
    if family in ('two_roof', 'tiger1', 'tiger2'):
        mirror_y = 2 * body.cy - cy
        if abs(mirror_y - cy) < 0.35 * hw:
            mirror_y = body.cy + (0.45 * hw if side == 'left' else -0.45 * hw)
        mx = cx + (0.15 * L if family in ('tiger1', 'tiger2') else 0.0)
        ok, _ = _on_roof(body, mx, mirror_y, body.roof - 35.0)
        if ok:
            items.append({'kind': 'TurretTop', 'at': (mx, mirror_y), 'exit': 'right' if side == 'left' else 'left'})
            basis += '; second roof hatch (loader) mirrored across the turret'
    if family == 'tiger1':
        items.append({'kind': 'TurretRear', 'side': 'right', 'x': body.x0 + 0.22 * L,
                      'z': body.ground + 0.45 * (body.roof - body.ground), 'inside_y': body.cy,
                      'sill': body.ground + 0.33 * (body.roof - body.ground)})  # modelled oval hatch bottom edge
        basis += '; Tiger I escape hatch on the rear right side (sill at 33% of the turret height = bottom of the modelled oval hatch)'
    if family in ('tiger2', 'panther', 'kv2'):
        items.append({'kind': 'TurretRear', 'x': 'rear', 'y': body.cy,
                      'probe_z': body.ground + 0.5 * (body.roof - body.ground),
                      'sill': body.ground + (0.1 if family == 'kv2' else 0.25) * (body.roof - body.ground)})
        basis += '; rear turret hatch/door (sill at 25% of the turret height, KV-2 door 10%)'
    if family == 'pz34_sidedoors':
        x = body.cx - 0.12 * L
        z = body.ground + 0.42 * (body.roof - body.ground)
        sill = body.ground + 0.12 * (body.roof - body.ground)  # Pz IV pilot: door frame z 12..55 on a 0..94 turret
        items.append({'kind': 'TurretRear', 'side': 'left', 'x': x, 'z': z, 'inside_y': body.cy, 'sill': sill})
        items.append({'kind': 'TurretRear', 'side': 'right', 'x': x, 'z': z, 'inside_y': body.cy, 'sill': sill})
        basis += '; Pz III/IV turret side doors both sides (sill at 12% of the turret height)'
    return items, basis


def auto_spec(name, mesh_info):
    if name in NO_CREW:
        return None
    family = family_of(name)
    if family == 'none':
        return None
    vertices, triangles = g.load_geo(name)
    if family in ('turret', 'open_turret'):
        if name in TURRET_FORWARD_YAW:
            forward, how = TURRET_FORWARD_YAW[name], 'manual, from the sheet'
        elif name in ASKEW_TURRETS:
            forward, how = _tip_yaw(vertices, triangles), 'barrel-tip estimate'
        else:
            forward, how = 0.0, 'gun along +X on the sheet'
        frame_yaw = -forward
        body = af.measure(vertices, triangles, frame_yaw, min_height_frac=0.3)
        if family == 'open_turret':
            items, basis = open_turret_items(body)
        else:
            items, basis = turret_items(name, body)
        basis = 'turret frame: front at local yaw %.0f (%s). %s' % (forward, how, basis)
        role = family
    else:
        frame_yaw = HULL_FRAME_YAW.get(name, 0.0)
        body = af.measure(vertices, triangles, frame_yaw)
        items, basis = hull_items(name, family, body)
        tracked = family.startswith(('hull_', 'casemate', 'open_spg'))
        role = 'tracked_hull' if tracked and family != 'casemate_part' else family
        basis = 'family %s, front=+X%s. %s' % (family, ' after yaw %.0f' % frame_yaw if frame_yaw else '', basis)
    return {'static_mesh': mesh_info['static_mesh'], 'role': role, 'family': family, 'frame_yaw': frame_yaw,
            'body': (body.x0, body.x1, body.y0, body.y1), 'ground': GROUND_Z.get(name, body.ground), 'basis': 'auto ' + basis,
            'review': 'sheet', 'flag': FLAGGED.get(name), 'sockets': items}


def _tip_yaw(vertices, triangles):
    grid, height = af.top_heightmap(vertices, triangles)
    valid = ~np.isnan(height)
    z_lo, z_hi = np.nanpercentile(height, 2), np.nanpercentile(height, 98)
    from scipy import ndimage
    mask = valid & (height > z_lo + 0.45 * (z_hi - z_lo))
    labels, count = ndimage.label(mask)
    sizes = ndimage.sum(np.ones_like(labels), labels, range(1, count + 1))
    main = labels == (1 + int(np.argmax(sizes)))
    rows, cols = np.nonzero(main)
    centre = np.array([grid.u_min + cols.mean() * af.CM, grid.v_max - rows.mean() * af.CM])
    d = vertices[:, :2] - centre
    far = d[np.argmax(np.linalg.norm(d, axis=1))]
    return math.degrees(math.atan2(far[1], far[0]))
