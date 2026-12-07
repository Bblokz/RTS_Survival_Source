"""Turns raw_inventory.json (ue_inventory.py, headless Unreal) into inventory.json. Plain Python, run outside Unreal.

python build_inventory.py   -> Saved/CrewEscape/Wrecks/inventory.json
"""
import json
import os
import sys
from collections import defaultdict
from datetime import date

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import size_classes  # noqa: E402

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Wrecks/'

# Components that never get hatches: thrown or loose parts.
NON_CREW_COMPONENTS = ('EngineDeck', 'Weapon', 'Rack', 'RackSpill', 'Wheel_')
# Meshes on a crew component that still hold no crew (rocket frames, launchers, mounts without a cabin).
NON_CREW_MESH_KEYWORDS = ('Launcher',)


# Tank-derived BPs no spawner row points at: (guessed subtype or None, size class, note)
ORPHAN_GUESS = {
    'BF_Armory_Truck': ('Nomadic_GerArmory', 'VerySmall', 'BF_ copy of a nomadic truck'),
    'BF_ExperimentalFactory_Truck': ('Nomadic_GerExperimentalUnitsFactory', 'VerySmall', 'BF_ copy'),
    'Ger_HQ_Truck_Breakthrough': ('Nomadic_GerHq', 'VerySmall', 'Breakthrough copy'),
    'BF_MechanizedDepot_Truck': ('Nomadic_GerMechanizedDepot', 'VerySmall', 'BF_ copy'),
    'BP_Ger_OpelSupplyTruck': ('Tank_OpelSupplyTruck', 'VerySmall', 'spawned by supply points, not the spawner'),
    'Ger_Vehicle_Panzerwerfer': ('Tank_Panzerwerfer', 'VerySmall', ''),
    'Ger_ArmoredCar_251_Medic': ('Tank_Sdkfz251', 'VerySmall', 'medic 251; subtype guessed'),
    'Ger_Vehicle_Sdkfz_9_37': ('Tank_Sdkfz9_37mm', 'VerySmall', 'references the Pz 38(t) wreck'),
    'Ger_Vehicle_JagdE100': (None, 'SpecialHeavy', 'no ETankSubtype; inherits the JagdPanther wreck'),
    'Ger_Vehicle_JagdPanther_Flamer': ('Tank_JagdPanther', 'Heavy', 'variant BP'),
    'Ger_Vehicle_JagdTiger_Scrap128': ('Tank_JagdTiger', 'SpecialHeavy', 'references the JagdPanther wreck'),
    'Ger_Vehicle_PanzerII_F_Strike': ('Tank_PzII_F', 'Light', 'variant BP'),
    'Ger_Vehicle_PanzerII_HFire': ('Tank_PZII_Flame', 'Light', 'subtype guessed'),
    'Ger_Vehicle_SDKFZ-140_Bunker': ('Tank_Sdkfz_140', 'Light', 'bunker variant'),
    'Ger_Vehicle_SDKFZ-140_Rockets': ('Tank_Sdkfz_140', 'Light', 'variant BP'),
    'Rus_Vehicle_MS1': ('Tank_MS1', 'VerySmall', ''),
    'Rus_Vehicle_MS1_Soviet': ('Tank_MS1', 'VerySmall', ''),
    'Rus_Vehicle_T50': (None, 'Light', 'no ETankSubtype; references the BT-7 wreck'),
    'Rus_Vehicle_T50_Soviet': (None, 'Light', 'no ETankSubtype'),
    'Rus_ArmoredCar_ZIS5V': (None, 'VerySmall', 'truck, no ETankSubtype'),
    'Rus_ArmoredCar_ZilRadio': (None, 'VerySmall', 'truck, no ETankSubtype'),
    'Rus_ArmoredCar_ZilTroops': (None, 'VerySmall', 'truck, no ETankSubtype'),
    'BP_Ore_CargoTruck': (None, 'VerySmall', 'surrendering ore truck'),
    'BP_Ore_CaseTruck': (None, 'VerySmall', 'surrendering ore truck'),
    'BP_Ore_FuelTruck': (None, 'VerySmall', 'surrendering ore truck'),
}
TEST_BPS = ('ArmoredCar_ToCopy', 'MissionVehicle', 'SquadOptim_Damagedtank', 'Ger_Vehicle_PanzerIII_M_Thumbnail',
            'Ger_Vehicle_PanzerIV_G_NavArea')


def short(path):
    return (path or '').split('/')[-1].split('.')[0]


def pick_wrecks(chain):
    """Own wreck references win; otherwise the nearest parent BP's (inherited death graph)."""
    for link in chain:
        if link['wrecks']:
            return link['wrecks'], ('own' if link['level'] == 0 else 'inherited from ' + short(link['package']))
    return [], 'none'


def component_role(component):
    if not component['mesh']:
        return 'empty'
    name = component['name']
    if any(name.startswith(prefix) for prefix in NON_CREW_COMPONENTS):
        return 'debris'
    if any(key.lower() in short(component['mesh']).lower() for key in NON_CREW_MESH_KEYWORDS):
        return 'no_crew_part'
    if name == 'Hull':
        return 'hull'
    if name.startswith('Turret'):
        return 'turret'
    return 'other'


def main():
    raw = json.load(open(ROOT + 'raw_inventory.json'))
    tank_names = size_classes.parse_enum('ETankSubtype')
    nomadic_names = size_classes.parse_enum('ENomadicSubtype')

    rows_by_subtype = defaultdict(list)
    orphans = [v for v in raw['vehicles'] if v['kind'] == 'orphan_bp']
    for vehicle in raw['vehicles']:
        if vehicle['kind'] == 'orphan_bp':
            continue
        names = nomadic_names if vehicle['kind'] == 'nomadic' else tank_names
        subtype = names[vehicle['subtype_int']]
        wrecks, via = pick_wrecks(vehicle.get('chain', []))
        rows_by_subtype[(vehicle['kind'] == 'nomadic', subtype)].append({
            'source': vehicle['source'] + ((' / ' + vehicle['variant']) if vehicle.get('variant') else ''),
            'vehicle_bp': vehicle['package'] or None,
            'bp_chain': [link['package'] for link in vehicle.get('chain', [])],
            'wreck_classes': wrecks,
            'wreck_via': via,
        })

    wreck_users = defaultdict(set)
    mesh_users = defaultdict(lambda: {'subtypes': set(), 'wrecks': set(), 'roles': set(), 'components': set()})
    subtypes_out = []
    for (is_nomadic, subtype), rows in sorted(rows_by_subtype.items(), key=lambda item: (item[0][0], item[0][1])):
        kind = 'nomadic' if is_nomadic else 'tank'
        size = size_classes.size_class(subtype, kind)
        entry = {'subtype': subtype, 'kind': kind, 'size_class': size,
                 'size_note': size_classes.NOTES.get(subtype), 'vehicles': []}
        for row in rows:
            if not row['vehicle_bp']:
                continue  # variant definition without its own class (uses the base class)
            wreck_entries = []
            for wreck in row['wreck_classes']:
                wreck_users[wreck].add(subtype)
                info = raw['wrecks'].get(wreck, {})
                components = []
                for component in info.get('components', []):
                    role = component_role(component)
                    components.append({
                        'component': component['name'], 'role': role, 'static_mesh': component['mesh'],
                        'attach_parent': component['attach_parent'], 'relative': component['relative'],
                        'actor_space': component['actor_space'], 'visible': component['visible'],
                        'hidden_in_game': component['hidden_in_game']})
                    if component['mesh']:
                        users = mesh_users[component['mesh']]
                        users['subtypes'].add(subtype)
                        users['wrecks'].add(wreck)
                        users['roles'].add(role)
                        users['components'].add(component['name'])
                wreck_entries.append({'wreck_bp': wreck, 'parent_class': info.get('parent'),
                                      'static_mesh_components': components})
            entry['vehicles'].append({'source': row['source'], 'vehicle_bp': row['vehicle_bp'],
                                      'bp_chain': row['bp_chain'], 'wreck_via': row['wreck_via'],
                                      'wrecks': wreck_entries})
        subtypes_out.append(entry)

    present = {e['subtype'] for e in subtypes_out}
    for name in tank_names[1:]:
        if name not in present:
            subtypes_out.append({'subtype': name, 'kind': 'tank', 'size_class': size_classes.size_class(name),
                                 'size_note': size_classes.NOTES.get(name), 'vehicles': [],
                                 'exception': 'no spawner row (not spawnable via RTS_BP_RTSAsyncSpawner)'})

    unlisted = []
    for vehicle in orphans:
        bp = short(vehicle['package'])
        guess, size, note = ORPHAN_GUESS.get(bp, (None, 'None' if 'Train' in bp else 'UNKNOWN', ''))
        is_test = bp in TEST_BPS or 'Master' in bp
        wrecks, via = pick_wrecks(vehicle.get('chain', []))
        label = guess or ('unlisted:' + bp)
        wreck_entries = []
        for wreck in wrecks:
            info = raw['wrecks'].get(wreck, {})
            components = []
            for component in info.get('components', []):
                role = component_role(component)
                components.append({'component': component['name'], 'role': role,
                                   'static_mesh': component['mesh'], 'attach_parent': component['attach_parent'],
                                   'relative': component['relative'], 'actor_space': component['actor_space'],
                                   'visible': component['visible'], 'hidden_in_game': component['hidden_in_game']})
                if component['mesh'] and not is_test:
                    users = mesh_users[component['mesh']]
                    users['subtypes'].add(label)
                    users['wrecks'].add(wreck)
                    users['roles'].add(role)
                    users['components'].add(component['name'])
            if not is_test:
                wreck_users[wreck].add(label)
            wreck_entries.append({'wreck_bp': wreck, 'parent_class': info.get('parent'),
                                  'static_mesh_components': components})
        unlisted.append({'vehicle_bp': vehicle['package'], 'native_root': vehicle.get('native_root'),
                         'guessed_subtype': guess, 'size_class': size, 'note': note, 'test_or_master_bp': is_test,
                         'bp_chain': [link['package'] for link in vehicle.get('chain', [])], 'wreck_via': via,
                         'wrecks': wreck_entries})

    size_by_subtype = {e['subtype']: e['size_class'] for e in subtypes_out}
    for entry in unlisted:
        size_by_subtype.setdefault(entry['guessed_subtype'] or ('unlisted:' + short(entry['vehicle_bp'])),
                                   entry['size_class'])
    size_rank = ['None', 'VerySmall', 'Light', 'Medium', 'Heavy', 'SpecialHeavy']
    extra = json.load(open(ROOT + 'raw_extra.json')) if os.path.exists(ROOT + 'raw_extra.json') else {}
    ref_classes = extra.get('referencer_classes', {})
    live_vehicle_bps = {v['package'] for v in raw['vehicles'] if v.get('package')}
    for v in raw['vehicles']:
        live_vehicle_bps.update(link['package'] for link in v.get('chain', []))
    unique_meshes = []
    for mesh_path, users in sorted(mesh_users.items()):
        info = raw['meshes'].get(mesh_path, {})
        roles = users['roles']
        crew = bool(roles & {'hull', 'turret', 'other'})
        non_wreck_refs = []
        for ref in info.get('referencers', []):
            if short(ref).startswith(('Env_Dest', 'ScavObj_', 'BP_Destroyed', 'Bp_Scavengable')):
                continue
            classes = ref_classes.get(ref, {}).get('classes', [])
            kind = ('LIVE_VEHICLE_BP' if ref in live_vehicle_bps else
                    'map' if 'World' in classes else ','.join(classes) or 'unknown')
            non_wreck_refs.append({'package': ref, 'kind': kind})
        sizes = sorted({size_by_subtype.get(s, 'UNKNOWN') for s in users['subtypes']},
                       key=lambda c: size_rank.index(c) if c in size_rank else 99)
        unique_meshes.append({
            'static_mesh': mesh_path, 'name': info.get('name', short(mesh_path)),
            'roles': sorted(roles), 'components': sorted(users['components']), 'crew_leavable': crew,
            'size_classes': sizes, 'subtypes': sorted(users['subtypes']), 'wreck_bps': sorted(users['wrecks']),
            'existing_sockets': [s['name'] for s in info.get('sockets', [])],
            'bbox_min': info.get('bbox_min'), 'bbox_max': info.get('bbox_max'),
            'triangles': info.get('num_triangles'),
            'non_wreck_referencers': non_wreck_refs,
            'shared_with_live_vehicle': any(r['kind'] == 'LIVE_VEHICLE_BP' for r in non_wreck_refs)})

    configured = {e['subtype'] for e in subtypes_out if e['kind'] == 'tank' and not e.get('exception')}
    exceptions = {
        'not_spawnable_no_spawner_row': [n for n in tank_names if n != 'Tank_None' and n not in configured],
        'nomadic_not_in_spawner': [n for n in nomadic_names if n != 'Nomadic_None' and n not in
                                   {e['subtype'] for e in subtypes_out if e['kind'] == 'nomadic'}],
        'no_wreck_reference_found': sorted({e['subtype'] for e in subtypes_out for v in e['vehicles']
                                            if not v['wrecks']}),
        'no_survivors_size_none': sorted(e['subtype'] for e in subtypes_out if e['size_class'] == 'None'),
    }
    inventory = {
        'generated': str(date.today()),
        'method': ('Vehicle classes: RTS_BP_RTSAsyncSpawner Setup*Vehicles/Setup*Nomadics rows + DA_UnitVariants tank '
                   'variant classes. Wreck classes: Env_Dest*/ScavObj_*/BP_Destroyed* Blueprint packages referenced '
                   '(asset registry, hard+soft) by the vehicle BP, else by the nearest parent BP. Components: wreck '
                   'spawned in the headless editor world at the origin; actor_space = component transform relative '
                   'to the actor.'),
        'counts': {
            'tank_subtypes_in_enum': len(tank_names) - 1,
            'tank_subtypes_with_spawner_row': len(configured),
            'nomadic_subtypes_with_spawner_row': sum(1 for e in subtypes_out if e['kind'] == 'nomadic'),
            'vehicle_bps_from_spawner_and_variants': len({v['vehicle_bp'] for e in subtypes_out for v in e['vehicles']}),
            'unlisted_tank_derived_bps': len(unlisted),
            'wreck_bps': len(wreck_users),
            'unique_wreck_meshes': len(unique_meshes),
            'crew_leavable_meshes': sum(1 for m in unique_meshes if m['crew_leavable']),
        },
        'exceptions': exceptions,
        'notes': [
            'Wreck mapping is static (asset-registry references from the vehicle BP or its nearest parent BP); it was '
            'not verified by killing each vehicle at runtime.',
            'actor_space/relative transforms come from one spawned sample: the wreck construction script drops the '
            'Turret on a random hull socket (T_0/T_1/T_2) with random yaw and tilt; template_components holds the '
            'unrandomised component templates.',
        ],
        'subtypes': subtypes_out,
        'unlisted_vehicle_bps': unlisted,
        'wreck_template_components': {k: v for k, v in extra.get('template_components', {}).items()
                                      if k in wreck_users},
        'unique_meshes': unique_meshes,
    }
    with open(ROOT + 'inventory.json', 'w') as handle:
        json.dump(inventory, handle, indent=1)
    print(json.dumps(inventory['counts'], indent=1))
    print(json.dumps(exceptions, indent=1))


if __name__ == '__main__':
    main()
