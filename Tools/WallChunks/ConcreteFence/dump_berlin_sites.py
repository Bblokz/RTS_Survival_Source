"""Read-only Ger_Berlin dump: power-station walls (class, transform, mesh scale) and everything around the AIRPAD_Pad_*
landing pads (instanced meshes per component and mesh, actors, decals). Also lists maps that reference the concrete
fence Blueprints. Run in a -nullrhi pythonscript commandlet."""
import json
import math
import os
import unreal

MAP = '/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin'
OUT = 'D:/UE5Projects/RTS_Survival/Saved/WallChunks/ConcreteFence/berlin_sites.json'
CONCRETE = '/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Military/ConcreteWall/'
RADIUS = 6000.0

unreal.EditorLoadingAndSavingUtils.load_map(MAP)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
actors = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)
result = {'walls': [], 'pads': [], 'near': {}, 'refs': {}}


def v(p):
    return [round(p.x, 1), round(p.y, 1), round(p.z, 1)]


pads = []
for a in actors:
    label = a.get_actor_label()
    cls = a.get_class().get_name()
    if label.startswith('AIRPAD_Pad_') or label == 'AirPatrol_South':
        t = a.get_actor_transform()
        pads.append((label, a.get_actor_location()))
        result['pads'].append({'label': label, 'loc': v(t.translation), 'yaw': round(t.rotation.rotator().yaw, 1)})
    if label.startswith('BER_Power_') or 'ConcreteFence' in cls:
        entry = {'label': label, 'class': cls, 'loc': v(a.get_actor_location()),
                 'yaw': round(a.get_actor_rotation().yaw, 1), 'scale': v(a.get_actor_scale3d())}
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            if c.get_name() == 'StaticMesh':
                entry['mesh_rel_scale'] = v(c.get_editor_property('relative_scale3d'))
        result['walls'].append(entry)

centres = [p for p in pads if p[0].startswith('AIRPAD_Pad_')]
cx = sum(p[1].x for p in centres) / max(len(centres), 1)
cy = sum(p[1].y for p in centres) / max(len(centres), 1)
result['centre'] = [cx, cy]
reach = RADIUS + max([math.hypot(p[1].x - cx, p[1].y - cy) for p in centres] + [0])
near_actors = []
ism_counts = {}
for a in actors:
    label = a.get_actor_label()
    loc = a.get_actor_location()
    for comp in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
        n = comp.get_instance_count()
        if n == 0:
            continue
        mesh = comp.static_mesh
        key = '%s | %s | %s' % (label, comp.get_name(), mesh.get_name() if mesh else None)
        hits = []
        for i in range(n):
            t = comp.get_instance_transform(i, True)
            p = t.translation
            d = min(math.hypot(p.x - q[1].x, p.y - q[1].y) for q in centres)
            if d < RADIUS:
                hits.append(round(d))
        if hits:
            ism_counts[key] = {'n': len(hits), 'total': n, 'min_d': min(hits),
                               'collision': str(comp.get_collision_enabled()),
                               'nav': comp.get_editor_property('can_ever_affect_navigation'),
                               'cls': comp.get_class().get_name()}
    if math.hypot(loc.x - cx, loc.y - cy) > reach:
        continue
    d = min(math.hypot(loc.x - q[1].x, loc.y - q[1].y) for q in centres)
    if d < RADIUS and not a.get_components_by_class(unreal.InstancedStaticMeshComponent):
        near_actors.append({'label': label, 'class': a.get_class().get_name(), 'loc': v(loc), 'd': round(d),
                            'folder': str(a.get_folder_path())})
result['near']['ism'] = ism_counts
result['near']['actors'] = sorted(near_actors, key=lambda e: e['d'])

reg = unreal.AssetRegistryHelpers.get_asset_registry()
for name in ('BP_Dest_PostApo_ConcreteFence', 'BP_Dest_PostApo_ConcreteFenceLong', 'BP_Dest_PostApo_ConcreteFenceCorner',
             'BP_Dest_PostApo_ConcreteFenceGate'):
    opts = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True,
                                                 include_hard_package_references=True)
    refs = reg.get_referencers(CONCRETE + name, opts) or []
    result['refs'][name] = [str(r) for r in refs]

os.makedirs(os.path.dirname(OUT), exist_ok=True)
open(OUT, 'w').write(json.dumps(result, indent=1))
unreal.log('BERLIN_SITES done walls=%d ism=%d actors=%d' % (len(result['walls']), len(ism_counts), len(near_actors)))
