"""Hatch specs per wreck mesh, in the mesh's canonical frame (front = +X, see make_plans.py).

Item forms:
  {'kind': K, 'at': (x, y)}                      roof hatch; z from a ray down (optional 'below': start under a lid)
  {'kind': K, 'at': (x, y), 'z': 'ground'}       Belly / Rear on the ground plane
  {'kind': K, 'side': 'left'|'right', 'x': x, 'z': z}   hatch/door in a side wall; y from a ray from outside
  {'kind': 'Rear', 'x': 'rear', 'y': y}         ground plane under the rear plate (x from a ray from behind)
  'exit': 'left'|'right'|'front'|'back'|deg overrides the default exit direction.
basis: what the placement rests on ('modelled' = hatch visible in the mesh; 'reference' = real vehicle layout
placed on the mesh's roof/ground because the low-poly wreck has no hatch detail).
review: 'full' (full-size previews looked at), 'sheet' (contact sheet only).
"""

PZIV_HULL = 'SM_PanzerIV_Destroyed_Hull'
PZIV_TURRET = 'SM_PanzerIV_Destroyed_Turret'

SPECS = {
    PZIV_HULL: {
        'static_mesh': '/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Meshes/'
                       'SM_PanzerIV_Destroyed_Hull.SM_PanzerIV_Destroyed_Hull',
        'role': 'tracked_hull', 'frame_yaw': 0.0,
        'body': (-300.0, 300.0, -140.0, 140.0),
        'ground': 2.0,
        'basis': ('front=+X from engine-deck hatches at -X and glacis at +X. HullTop: reference (driver left, radio '
                  'operator right on the superstructure roof between the turret-ring octagon front (x~110) and the '
                  'roof front edge (x~169); no lids modelled), z from roof ray. Belly: reference (Pz IV floor hatch '
                  'behind the radio operator, right of centre). Rear: under the rear plate (x from ray at z=60). '
                  'Ground z=2 (track contact; bbox min -35 is a debris plate).'),
        'review': 'full',
        'sockets': [
            {'kind': 'HullTop', 'at': (142.0, -58.0)},
            {'kind': 'HullTop', 'at': (142.0, 58.0)},
            {'kind': 'Belly', 'at': (95.0, 35.0), 'z': 'ground'},
            {'kind': 'Rear', 'x': 'rear', 'y': 0.0, 'probe_z': 60.0},
        ],
        'window': (-320.0, 340.0, -260.0, 280.0, -40.0, 230.0),
    },
    PZIV_TURRET: {
        'static_mesh': '/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Meshes/'
                       'SM_PanzerIV_Destroyed_Turret.SM_PanzerIV_Destroyed_Turret',
        'role': 'turret', 'frame_yaw': 40.0,
        'body': (-125.0, 110.0, -95.0, 95.0),
        'basis': ('mesh modelled knocked askew: turret front at local yaw -40 (mantlet/barrel), origin at the ring '
                  'base. TurretTop: modelled (open cupola ring, rim z~94, centre canonical (-60,-11)); exits left. '
                  'TurretRear: left side door modelled (riveted door frame x -70..-5, z 12..55), right door mirrored '
                  '(reference: Pz IV has doors on both turret sides); y from side-wall rays; socket at the door sill z 12 (frame '
                  'bottom edge).'),
        'review': 'full',
        'sockets': [
            {'kind': 'TurretTop', 'at': (-60.0, -11.0), 'z': 94.0, 'exit': 'left'},
            {'kind': 'TurretRear', 'side': 'left', 'x': -37.0, 'z': 33.0, 'sill': 12.0},
            {'kind': 'TurretRear', 'side': 'right', 'x': -37.0, 'z': 33.0, 'sill': 12.0},
        ],
        'window_canon': (-170.0, 140.0, -130.0, 130.0, -10.0, 130.0),
    },
}


# Partial fixes on top of the automatic spec (auto_specs.auto_spec): the listed kinds are dropped, the items added.
# Each was looked at full size (Saved/CrewEscape/Wrecks/flag_fixes/). Canonical frame = mesh-local for all of these.
_BA_TOP = {'replace': ['TurretTop'], 'add': [{'kind': 'TurretTop', 'at': (-6.0, 3.0), 'exit': 'left'}],
           'basis': 'hand: TurretTop on the modelled octagonal roof hatch (-6, 3), not on the periscope cone'}
_M251 = {'replace': ['OpenTop', 'Door'],
         'add': [{'kind': 'Door', 'x': 'rear', 'y': -8.58, 'probe_z': 64.0, 'sill': 33.0}],
         'basis': 'hand: same hull as SM_sdkfz251_Destroyed, so its rear door (sill = troop floor z 33) is used; no '
                  'OpenTop: the launch racks stand right outside both compartment walls (z 100-200), a vault over '
                  'either wall lands in a rack'}
_PZ3M = {'replace': ['TurretRear'],
         'add': [{'kind': 'TurretRear', 'side': side, 'x': 10.0, 'z': 22.0, 'inside_y': 0.0, 'sill': 13.0}
                 for side in ('left', 'right')],
         'basis': 'hand: turret side doors at x 10 (turret side walls y -80 / +85, found from inside), sill z 13 '
                  '(12% of the turret height, as the Pz IV pilot). The Schuerzen ring stands ~60 cm outside the '
                  'walls (y -140 / +145) with no door gap modelled: the exit runs into it'}
_SDKFZ7_PLATFORM = {
    'replace': ['OpenTop'],
    'add': [{'kind': 'OpenTop', 'at': (-63.12, -141.1), 'z': 144.0, 'exit': 'left'},
            {'kind': 'OpenTop', 'at': (-63.12, 125.4), 'z': 144.0, 'exit': 'right'}],
    'basis': 'hand: OpenTop on the outer edges of the gun platform floor (z 144), the same on all three Sd.Kfz. 7 '
             'platforms; the wall-rim search found the gun shield and the searchlight arm instead'}

PATCHES = {
    'SM_Destroyed_BATurret': _BA_TOP,
    'SM_Destroyed_BATurret23MM': _BA_TOP,
    'SM_Destroyed_Maus_AA_Turret': {
        'replace': ['TurretTop'],
        'add': [{'kind': 'TurretTop', 'at': (8.0, -47.0), 'exit': 'left'},
                {'kind': 'TurretTop', 'at': (9.0, 50.0), 'exit': 'right'},
                {'kind': 'TurretTop', 'at': (-103.0, 8.0), 'exit': 'right'}],
        'basis': 'hand: TurretTop on three of the modelled open roof hatch rings (roof z 137, rims 141), not on '
                 'the rail bar'},
    'SM_PzIVG_DoubleTurret_Destroyed': {
        'replace': ['HullTop'],
        'add': [{'kind': 'TurretTop', 'at': (-180.0, -30.0), 'exit': 'left'},
                {'kind': 'TurretTop', 'at': (90.0, 20.0), 'exit': 'right'}],
        'basis': 'hand: the merged front turret covers the driver/radio hatches, so no HullTop; TurretTop on the '
                 'merged main-turret cupola (z ~344) and on the front turret roof (z ~244)'},
    'SM_Sdkfz251Mortar_GuidedMissile_Destroyed': _M251,
    'SM_Sdkfz251Mortar_Incendiary_Destroyed': _M251,
    'SM_PzIIIAA_Flak41_Turret_Destroyed': {
        'replace': ['OpenTop'],
        'add': [{'kind': 'OpenTop', 'at': (0.0, -80.0), 'exit': 'left'},
                {'kind': 'OpenTop', 'at': (0.0, 78.0), 'exit': 'right'}],
        'basis': 'hand: open Flak 41 mount: OpenTop on the rim of the crew turntable platform (z 7-8, radius ~85), '
                 'beside the gun, clear of the ammo boxes'},
    'SM_DestroyedCommunication_Mount': {
        'replace': ['Door'],
        'add': [{'kind': 'Door', 'at': (100.0, -60.0), 'z': 181.0, 'exit': 'left'},
                {'kind': 'Door', 'at': (100.0, 110.0), 'z': 131.0, 'exit': 'right'}],
        'basis': 'hand: halftrack open cab at x ~100 (steering wheel x ~170); the wreck lies tilted ~17 deg, so the '
                 'cab floor (sill) is z 181 at the left edge and z 131 at the right edge'},
    'SM_PanzerIIIM_Destroyed_Turret': _PZ3M,
    'SM_PanzerIIIM_Overcharged_Destroyed_Turret': _PZ3M,
    # Heavy hulls (full-size crawl review, heavy_review/): no Belly where the hull floor sits on the ground plane or
    # the floor along the crawl to the hull front drops below 14 cm (a prone man would crawl through the armour).
    # JagdPanther Bollwerk, Maus AA, IS-3 and E25 Assault keep their Belly: their earlier drop came from a wrong ground
    # plane (GROUND_Z); at the fixed ground the crawl clears 23, 70, 17 and 30 cm (E25 Assault: under the dozer blade).
    'SM_Destroyed_PantherII_Hull': {'replace': ['Belly'], 'add': [], 'modify': {'Rear': {'out': 28.0}},
                                    'basis': 'hand: no Belly (no running gear, hull floor 1-3 cm above ground); Rear '
                                             'moved 28 cm back, past a part sticking out 20 cm above ground'},
    'KV5_Destroyed': {'replace': ['Belly'], 'add': [],
                      'basis': 'hand: no Belly, hull floor 1-3 cm above the ground plane'},
    'KV1_Destroyed': {'modify': {'Rear': {'y': -40.0, 'out': 15.0}},
                      'basis': 'hand: Rear moved to y -40 and 15 cm back, clear of the rear fuel drum (y 0..65, z 30+)'},
    'SM_PzIVH_Ostwind_Destroyed_Turret': {
        'replace': ['OpenTop'],
        'add': [{'kind': 'OpenTop', 'at': (0.0, -79.0), 'z': 120.0, 'exit': 'left'},
                {'kind': 'OpenTop', 'at': (0.0, 79.0), 'z': 120.0, 'exit': 'right'}],
        'basis': 'hand: OpenTop on the top rim of the sloped hexagonal walls (z 120, y +-79 at x 0); the automatic '
                 'wall-top ray landed on the outer slope at z 80'},
    'SM_Destroyed_Sdkfz7Flak': _SDKFZ7_PLATFORM,
    'SM_Destroyed_Sdkfz7FlakSearchlight': _SDKFZ7_PLATFORM,
    'SM_Destroyed_Sdkfz7Flak36': _SDKFZ7_PLATFORM,
    'SM_PZ1_15cm_Destroyed': {
        'replace': ['OpenTop'],
        'add': [{'kind': 'OpenTop', 'at': (-119.98, -59.88), 'z': 125.78, 'exit': 'left'},
                {'kind': 'OpenTop', 'at': (-119.98, 60.09), 'z': 125.5, 'exit': 'right'}],
        'basis': 'hand: OpenTop on the rear deck edges (z 126) beside the gun box; the wall-rim search picked the '
                 'thin gun-box plates at y +-30, z 183'},
    'SM_Sdkfz251_RadixiteCharged_Destroyed': {
        'replace': ['OpenTop'],
        'add': [{'kind': 'OpenTop', 'at': (-85.72, -71.6), 'z': 158.0, 'exit': 'left'},
                {'kind': 'OpenTop', 'at': (-85.72, 54.0), 'z': 156.5, 'exit': 'right'}],
        'basis': 'hand: OpenTop on the inner top edge of both sloped side walls; on the right a stowed load leans '
                 'on the outside of the wall and the automatic ray stopped on it'},
    'SM_Destroyed_Sdkfz251_AmmoCarrier': {
        'replace': ['OpenTop'],
        'add': [{'kind': 'OpenTop', 'at': (-81.82, -65.0), 'z': 181.5, 'exit': 'left'},
                {'kind': 'OpenTop', 'at': (-81.82, 62.0), 'z': 196.2, 'exit': 'right'}],
        'basis': 'hand: OpenTop on the top of both side walls (left z 181, right z 196: the wreck leans); the '
                 'automatic rays stopped on ammunition stowed outside the walls. Low confidence: cluttered top'},
    'SM_SU76_Hull_Destroyed': {
        'replace': ['OpenTop'],
        'add': [{'kind': 'OpenTop', 'at': (-108.16, -60.0), 'z': 193.0, 'exit': 'left'},
                {'kind': 'OpenTop', 'at': (-108.16, 55.0), 'z': 193.0, 'exit': 'right'}],
        'basis': 'hand: the fighting compartment of this wreck is covered (flat top z 193 from y -65 to 55); '
                 'OpenTop on the two edges of that top, not on the sloped outer walls'},
}
