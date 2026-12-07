"""Headless (-run=pythonscript -nullrhi): inventory of every vehicle's wreck classes and their static meshes.

Writes Saved/CrewEscape/Wrecks/raw_inventory.json and per-mesh geometry dumps in Saved/CrewEscape/Wrecks/geo/
(<MeshName>.bin: header json line, then float32 xyz vertices and int32 triangle indices, LOD0, all sections).
build_inventory.py (outside Unreal) turns the raw file into inventory.json.

Vehicle classes: RTS_BP_RTSAsyncSpawner CDO Setup*Vehicles / Setup*Nomadics rows plus DA_UnitVariants tank variants.
Wreck classes: Blueprint packages named Env_Dest* / ScavObj_* / BP_DestroyedTank* that the vehicle BP (or any BP in
its parent chain) depends on (hard or soft package reference; the death graph uses a soft class literal).
Components: the wreck class is spawned in the editor world at the origin so every static mesh component (inherited
ones included) is read with its attach parent and actor-space transform; then the actor is destroyed.
"""
import json
import os
import struct
import traceback

import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Wrecks/'
GEO = OUT + 'geo/'
SPAWNER_CLASS = '/Game/RTS_Survival/Blueprints/Player/RTS_BP_RTSAsyncSpawner.RTS_BP_RTSAsyncSpawner_C'
VARIANTS_ASSET = '/Game/RTS_Survival/Blueprints/GameUI/TrainingUI/DA_UnitVariants'
WRECK_PREFIXES = ('Env_Dest', 'ScavObj_', 'BP_DestroyedTank', 'Bp_ScavengableObject', 'BP_Destroyed')
SETUP_TANK = ['setup_light_rus_vehicles', 'setup_light_ger_vehicles', 'setup_medium_rus_vehicles',
              'setup_medium_ger_vehicles', 'setup_heavy_rus_vehicles', 'setup_heavy_ger_vehicles']
SETUP_NOMADIC = ['setup_rus_nomadics', 'setup_ger_nomadics']


def log(msg):
    unreal.log('CEW ' + msg)


def soft_path(soft):
    if soft is None:
        return ''
    if isinstance(soft, unreal.Object):
        return soft.get_path_name()
    try:
        s = str(soft.get_editor_property('asset_path_name')) if hasattr(soft, 'get_editor_property') else ''
    except Exception:
        s = ''
    if not s or s == 'None':
        s = str(soft)
    return s


def class_to_package(class_path):
    # '/Game/X/BP_A.BP_A_C' -> '/Game/X/BP_A'
    return class_path.split('.')[0] if class_path else ''


def enum_int(value):
    try:
        return int(value.value)
    except Exception:
        return int(value)


registry = unreal.AssetRegistryHelpers.get_asset_registry()
registry.search_all_assets(True)
registry.wait_for_completion()
dep_options = unreal.AssetRegistryDependencyOptions(
    include_soft_package_references=True, include_hard_package_references=True,
    include_searchable_names=False, include_soft_management_references=False,
    include_hard_management_references=False)

# ------------------------------------------------------------------ all wreck blueprints
all_bps = registry.get_assets(unreal.ARFilter(
    package_paths=['/Game'], recursive_paths=True,
    class_paths=[unreal.TopLevelAssetPath('/Script/Engine', 'Blueprint')]))
wreck_packages = sorted(str(a.package_name) for a in all_bps if str(a.asset_name).startswith(WRECK_PREFIXES))
wreck_set = set(wreck_packages)
log('wreck blueprints=%d' % len(wreck_packages))

# ------------------------------------------------------------------ vehicles
raw = {'vehicles': [], 'wrecks': {}, 'meshes': {}, 'errors': []}
spawner = unreal.get_default_object(unreal.load_object(None, SPAWNER_CLASS))
for prop in SETUP_TANK:
    for row in spawner.get_editor_property(prop):
        raw['vehicles'].append({'kind': 'tank', 'source': prop,
                                'subtype_int': enum_int(row.get_editor_property('tank_subtype')),
                                'subtype_str': str(row.get_editor_property('tank_subtype')),
                                'class': soft_path(row.get_editor_property('unit_class'))})
for prop in SETUP_NOMADIC:
    for row in spawner.get_editor_property(prop):
        raw['vehicles'].append({'kind': 'nomadic', 'source': prop,
                                'subtype_int': enum_int(row.get_editor_property('nomadic_subtype')),
                                'subtype_str': str(row.get_editor_property('nomadic_subtype')),
                                'class': soft_path(row.get_editor_property('unit_class'))})
try:
    variants = unreal.load_asset(VARIANTS_ASSET)
    tank_variants = None
    for name in ('m_tank_variants', 'tank_variants', 'M_TankVariants'):
        try:
            tank_variants = variants.get_editor_property(name)
            break
        except Exception:
            continue
    if tank_variants is None:
        raw['errors'].append('could not read tank variants map')
    else:
        for subtype, entry in tank_variants.items():
            for definition in entry.get_editor_property('variants'):
                raw['vehicles'].append({'kind': 'tank_variant', 'source': 'DA_UnitVariants',
                                        'subtype_int': enum_int(subtype), 'subtype_str': str(subtype),
                                        'variant': str(definition.get_editor_property('display_name')),
                                        'class': soft_path(definition.get_editor_property('unit_class'))})
except Exception as exc:
    raw['errors'].append('variants: ' + repr(exc))
# Tank-derived Blueprints no spawner row or variant points at (found by ue_inventory_extra.py).
if os.path.exists(OUT + 'raw_extra.json'):
    for orphan in json.load(open(OUT + 'raw_extra.json')).get('orphan_vehicle_bps', []):
        raw['vehicles'].append({'kind': 'orphan_bp', 'source': 'tank-derived BP outside the spawner',
                                'subtype_int': -1, 'subtype_str': '', 'native_root': orphan['native_root'],
                                'class': orphan['package'] + '.' + orphan['package'].split('/')[-1] + '_C'})
log('vehicle rows=%d' % len(raw['vehicles']))


def bp_parent_chain(package):
    """Blueprint packages from the vehicle BP up to the first native parent."""
    chain = []
    seen = set()
    while package and package.startswith('/Game') and package not in seen:
        seen.add(package)
        chain.append(package)
        parent = parent_class_path(package)
        if not parent:
            break
        package = class_to_package(parent)
    return chain


def parent_class_path(package):
    """'/Game/X/BP_Parent.BP_Parent_C' (or '/Script/...') from the asset registry ParentClass tag."""
    for data in registry.get_assets_by_package_name(unreal.Name(package)) or []:
        tag = data.get_tag_value('ParentClass')
        if tag:
            tag = str(tag)
            if "'" in tag:
                tag = tag.split("'")[1]
            return tag
    return ''


def wreck_deps(package):
    deps = registry.get_dependencies(unreal.Name(package), dep_options) or []
    names = [str(d) for d in deps]
    wrecks = sorted(d for d in names if d in wreck_set)
    hints = sorted(d for d in names if d not in wreck_set and any(
        h in d.split('/')[-1].lower() for h in ('wreck', 'destroy', 'dest_')))
    return wrecks, hints


for vehicle in raw['vehicles']:
    package = class_to_package(vehicle['class'])
    vehicle['package'] = package
    if not package or package == 'None':
        vehicle['chain'] = []
        continue
    try:
        chain = bp_parent_chain(package)
    except Exception as exc:
        raw['errors'].append('chain %s: %r' % (package, exc))
        chain = [package]
    vehicle['chain'] = []
    for level, link in enumerate(chain):
        wrecks, hints = wreck_deps(link)
        vehicle['chain'].append({'package': link, 'level': level, 'wrecks': wrecks, 'hints': hints})

# ------------------------------------------------------------------ wreck components
used_wrecks = sorted({w for v in raw['vehicles'] for c in v['chain'] for w in c['wrecks']})
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
actor_subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def transform_dict(t):
    loc = t.translation
    rot = t.rotation.rotator()
    sc = t.scale3d
    return {'loc': [round(loc.x, 2), round(loc.y, 2), round(loc.z, 2)],
            'rot_pyr': [round(rot.pitch, 3), round(rot.yaw, 3), round(rot.roll, 3)],
            'scale': [round(sc.x, 4), round(sc.y, 4), round(sc.z, 4)]}


def read_wreck(package):
    bp = unreal.load_asset(package)
    info = {'parent': None, 'components': []}
    info['parent'] = parent_class_path(package)
    cls = bp.generated_class()
    actor = actor_subsystem.spawn_actor_from_class(cls, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    if actor is None:
        info['error'] = 'spawn failed'
        return info
    try:
        actor_tf = actor.get_actor_transform()
        for comp in actor.get_components_by_class(unreal.StaticMeshComponent):
            mesh = comp.get_editor_property('static_mesh')
            parent_comp = comp.get_attach_parent()
            rel = unreal.Transform(comp.get_editor_property('relative_location'),
                                   comp.get_editor_property('relative_rotation'),
                                   comp.get_editor_property('relative_scale3d'))
            actor_space = comp.get_world_transform().make_relative(actor_tf)
            info['components'].append({
                'name': comp.get_name(),
                'class': comp.get_class().get_name(),
                'mesh': mesh.get_path_name() if mesh else None,
                'attach_parent': parent_comp.get_name() if parent_comp else None,
                'attach_socket': str(comp.get_attach_socket_name()),
                'visible': bool(comp.get_editor_property('visible')),
                'hidden_in_game': bool(comp.get_editor_property('hidden_in_game')),
                'tags': [str(t) for t in comp.get_editor_property('component_tags')],
                'relative': transform_dict(rel),
                'actor_space': transform_dict(actor_space)})
    finally:
        actor.destroy_actor()
    return info


for package in used_wrecks:
    try:
        raw['wrecks'][package] = read_wreck(package)
    except Exception as exc:
        raw['wrecks'][package] = {'error': repr(exc)}
        raw['errors'].append('wreck %s: %s' % (package, traceback.format_exc()))
log('wrecks read=%d' % len(raw['wrecks']))

# ------------------------------------------------------------------ meshes: sockets, bounds, referencers, geometry
mesh_paths = sorted({c['mesh'] for w in raw['wrecks'].values() for c in w.get('components', []) if c['mesh']})
used_names = {}
for mesh_path in mesh_paths:
    entry = {}
    raw['meshes'][mesh_path] = entry
    try:
        mesh = unreal.load_asset(mesh_path.split('.')[0])
        bounds = mesh.get_bounding_box()
        entry['bbox_min'] = [bounds.min.x, bounds.min.y, bounds.min.z]
        entry['bbox_max'] = [bounds.max.x, bounds.max.y, bounds.max.z]
        entry['sockets'] = []
        for socket in mesh.get_sockets_by_tag(''):
            loc = socket.get_editor_property('relative_location')
            rot = socket.get_editor_property('relative_rotation')
            entry['sockets'].append({'name': str(socket.get_editor_property('socket_name')),
                                     'loc': [loc.x, loc.y, loc.z], 'rot_pyr': [rot.pitch, rot.yaw, rot.roll],
                                     'tag': str(socket.get_editor_property('tag'))})
        package = mesh_path.split('.')[0]
        referencers = registry.get_referencers(unreal.Name(package), dep_options) or []
        entry['referencers'] = sorted(str(r) for r in referencers)
        name = mesh.get_name()
        if name in used_names and used_names[name] != mesh_path:
            name = name + '__' + str(abs(hash(mesh_path)) % 100000)
        used_names[name] = mesh_path
        entry['name'] = name
        if os.path.exists(GEO + name + '.bin') and not os.environ.get('CEW_REDUMP'):
            with open(GEO + name + '.bin', 'rb') as handle:
                header = json.loads(handle.readline().decode('utf-8'))
            if header.get('mesh') == mesh_path:
                entry['num_vertices'], entry['num_triangles'] = header['nv'], header['nt']
                continue
        vertices_out = []
        indices_out = []
        sections = mesh.get_num_sections(0)
        for section in range(sections):
            result = unreal.ProceduralMeshLibrary.get_section_from_static_mesh(mesh, 0, section)
            verts, tris = result[0], result[1]
            base = len(vertices_out) // 3
            for v in verts:
                vertices_out.extend((v.x, v.y, v.z))
            indices_out.extend(i + base for i in tris)
        entry['num_vertices'] = len(vertices_out) // 3
        entry['num_triangles'] = len(indices_out) // 3
        with open(GEO + name + '.bin', 'wb') as handle:
            header = json.dumps({'mesh': mesh_path, 'nv': len(vertices_out) // 3, 'nt': len(indices_out) // 3})
            handle.write((header + '\n').encode('utf-8'))
            handle.write(struct.pack('<%df' % len(vertices_out), *vertices_out))
            handle.write(struct.pack('<%di' % len(indices_out), *indices_out))
    except Exception as exc:
        entry['error'] = repr(exc)
        raw['errors'].append('mesh %s: %s' % (mesh_path, traceback.format_exc()))
log('meshes=%d' % len(raw['meshes']))

with open(OUT + 'raw_inventory.json', 'w') as handle:
    json.dump(raw, handle, indent=1)
log('DONE vehicles=%d wrecks=%d meshes=%d errors=%d' % (
    len(raw['vehicles']), len(raw['wrecks']), len(raw['meshes']), len(raw['errors'])))
