"""Headless follow-up to ue_inventory.py. Writes Saved/CrewEscape/Wrecks/raw_extra.json:
  template_components: per wreck BP, the SCS/inherited component templates (non-randomised relative transforms;
                       the spawned actors' turret transforms are construction-script random samples).
  referencer_classes : asset class of every package that references a wreck mesh (Blueprint/World/GeometryCollection..).
  orphan_vehicle_bps : Blueprints deriving from the tank master classes that no spawner row / variant points at,
                       with their wreck references (MS-1, Opel supply truck, Sd.Kfz. 221 ...).
"""
import json
import traceback

import unreal

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Wrecks/'
raw = json.load(open(ROOT + 'raw_inventory.json'))
registry = unreal.AssetRegistryHelpers.get_asset_registry()
registry.search_all_assets(True)
registry.wait_for_completion()
dep_options = unreal.AssetRegistryDependencyOptions(
    include_soft_package_references=True, include_hard_package_references=True, include_searchable_names=False,
    include_soft_management_references=False, include_hard_management_references=False)
out = {'template_components': {}, 'referencer_classes': {}, 'orphan_vehicle_bps': [], 'errors': []}


def log(msg):
    unreal.log('CEW ' + msg)


def parent_tag(package):
    for data in registry.get_assets_by_package_name(unreal.Name(package)) or []:
        tag = data.get_tag_value('ParentClass')
        if tag:
            tag = str(tag)
            return tag.split("'")[1] if "'" in tag else tag
    return ''


# ---------------------------------------------------------------- template components (SCS + inherited)
subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
for package in raw['wrecks']:
    try:
        blueprint = unreal.load_asset(package)
        comps = []
        for handle in subsystem.k2_gather_subobject_data_for_blueprint(blueprint):
            data = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle)
            component = unreal.SubobjectDataBlueprintFunctionLibrary.get_object_for_blueprint(data, blueprint)
            if not isinstance(component, unreal.StaticMeshComponent):
                continue
            mesh = component.get_editor_property('static_mesh')
            loc = component.get_editor_property('relative_location')
            rot = component.get_editor_property('relative_rotation')
            scale = component.get_editor_property('relative_scale3d')
            comps.append({'name': str(unreal.SubobjectDataBlueprintFunctionLibrary.get_variable_name(data)),
                          'mesh': mesh.get_path_name() if mesh else None,
                          'loc': [loc.x, loc.y, loc.z], 'rot_pyr': [rot.pitch, rot.yaw, rot.roll],
                          'scale': [scale.x, scale.y, scale.z],
                          'inherited': bool(unreal.SubobjectDataBlueprintFunctionLibrary.is_inherited_component(data))})
        out['template_components'][package] = comps
    except Exception:
        out['errors'].append('template %s: %s' % (package, traceback.format_exc()))
log('templates=%d' % len(out['template_components']))

# ---------------------------------------------------------------- referencer classes
packages = set()
for mesh in raw['meshes'].values():
    packages.update(mesh.get('referencers', []))
for package in sorted(packages):
    classes = sorted({str(d.asset_class_path.asset_name) for d in registry.get_assets_by_package_name(
        unreal.Name(package)) or []})
    out['referencer_classes'][package] = {'classes': classes, 'parent': parent_tag(package)}
log('referencers=%d' % len(packages))

# ---------------------------------------------------------------- tank-derived BPs no spawner row points at
listed = [v for v in raw['vehicles'] if v['kind'] != 'orphan_bp']
known = {v['package'] for v in listed if v.get('package')}
for v in listed:
    for link in v.get('chain', []):
        known.add(link['package'])
wreck_prefixes = ('Env_Dest', 'ScavObj_', 'BP_Destroyed', 'Bp_ScavengableObject')
all_bps = registry.get_assets(unreal.ARFilter(
    package_paths=['/Game'], recursive_paths=True,
    class_paths=[unreal.TopLevelAssetPath('/Script/Engine', 'Blueprint')]))
parents = {str(a.package_name): parent_tag(str(a.package_name)) for a in all_bps}
NATIVE_ROOTS = ('/Script/RTS_Survival.TankMaster', '/Script/RTS_Survival.TrackedTankMaster',
                '/Script/RTS_Survival.ChaosTank', '/Script/RTS_Survival.WheeledTank',
                '/Script/RTS_Survival.NomadicVehicle', '/Script/RTS_Survival.BaseTruck')


def native_root(package, depth=0):
    parent = parents.get(package, '')
    if not parent or depth > 12:
        return ''
    if parent.startswith('/Script/'):
        return parent
    return native_root(parent.split('.')[0], depth + 1)


roots_seen = {}
tank_root_cache = {}


def is_tank_root(root):
    if root not in tank_root_cache:
        try:
            cls = unreal.load_class(None, root)
            tank_root_cache[root] = bool(cls) and unreal.MathLibrary.class_is_child_of(
                cls, unreal.TankMaster.static_class())
        except Exception:
            tank_root_cache[root] = False
    return tank_root_cache[root]


for package in sorted(parents):
    root = native_root(package)
    roots_seen[root] = roots_seen.get(root, 0) + 1
    if package in known or not root or not is_tank_root(root):
        continue
    deps = [str(d) for d in registry.get_dependencies(unreal.Name(package), dep_options) or []]
    wrecks = sorted(d for d in deps if d.split('/')[-1].startswith(wreck_prefixes))
    out['orphan_vehicle_bps'].append({'package': package, 'native_root': root, 'parent': parents[package],
                                      'wrecks': wrecks})
out['native_roots_seen'] = {k: v for k, v in roots_seen.items() if 'RTS_Survival' in k}
out['tank_roots'] = sorted(k for k, v in tank_root_cache.items() if v)
log('orphans=%d' % len(out['orphan_vehicle_bps']))
with open(ROOT + 'raw_extra.json', 'w') as handle:
    json.dump(out, handle, indent=1)
log('DONE errors=%d' % len(out['errors']))
