"""Read-only: on every map that places the PostApo or Military concrete fences (found through the asset registry), the
placed instances' component state (debris, wall line end, crumble, rubble cap, mesh, mesh scale) must match the
Blueprints (no stale per-instance overrides). -nullrhi pythonscript commandlet."""
import unreal

CONCRETE = '/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Military/ConcreteWall/'
BPS = ['BP_Dest_PostApo_ConcreteFence', 'BP_Dest_PostApo_ConcreteFenceLong', 'BP_Dest_PostApo_ConcreteFenceCorner',
       'BP_Dest_PostApo_ConcreteFenceGate', 'BP_Dest_Military_ConcreteFence_1', 'BP_Dest_Military_ConcreteFence_2']
PREFIXES = ('BP_Dest_PostApo_ConcreteFence', 'BP_Dest_Military_ConcreteFence')

reg = unreal.AssetRegistryHelpers.get_asset_registry()
opts = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True, include_hard_package_references=True)
maps = set()
for name in BPS:
    for ref in reg.get_referencers(CONCRETE + name, opts) or []:
        path = str(ref)
        data = reg.get_assets_by_package_name(path)
        if any(str(d.asset_class_path.asset_name) == 'World' for d in data):
            maps.add(path)
unreal.log('MAP_FENCES maps %s' % sorted(maps))
for path in sorted(maps):
    unreal.EditorLoadingAndSavingUtils.load_map(path)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    states = {}
    for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        name = a.get_class().get_name()
        if not name.startswith(PREFIXES):
            continue
        holes = a.get_component_by_class(unreal.WallHoleDamageComponent)
        breach = a.get_component_by_class(unreal.WallTankBreachComponent)
        mesh = [c for c in a.get_components_by_class(unreal.StaticMeshComponent) if c.get_name() == 'StaticMesh'][0]
        settings = breach.get_editor_property('settings')
        points = holes.get_editor_property('field_settings').get_editor_property('wall_path_points')
        key = (name.replace('BP_Dest_', '').replace('_C', ''), holes.get_editor_property('debris_meshes')[0].get_name(),
               round(points[-1].x), round(points[-1].y), settings.get_editor_property('crumble_in_place_on_death'),
               round(settings.get_editor_property('rubble_max_mesh_scale'), 2),
               holes.get_editor_property('collapse_settings').get_editor_property('collapse_into_chunks_on_death'),
               mesh.static_mesh.get_name(), round(mesh.get_editor_property('relative_scale3d').x, 2),
               round(mesh.get_editor_property('relative_scale3d').y, 2))
        states[key] = states.get(key, 0) + 1
    unreal.log('MAP_FENCES %s %s' % (path.rsplit('/', 1)[1], sorted(states.items())))
