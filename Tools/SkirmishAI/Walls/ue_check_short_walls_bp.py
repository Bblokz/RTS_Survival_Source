"""Headless read-only check of the short Soviet wall Blueprints (and the straight's for reference): asset-registry
ParentClass tag, generated class path, every scene component's placement (location, rotation, scale; mesh for the
BuildingMeshComponent), and the three meshes' material slots and per-LOD section counts.
Writes Saved/SkirmishAI/Walls/short_walls_bp_check.json."""
import json
import os

import unreal

WALL = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Wall/'
NAMES = ['Rus_Building_Wall', 'Rus_Building_Wall_Soviet', 'Rus_Building_WallHalf', 'Rus_Building_WallHalf_Soviet',
         'Rus_Building_WallQuarter', 'Rus_Building_WallQuarter_Soviet']
OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), 'SkirmishAI', 'Walls',
                   'short_walls_bp_check.json')
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SLIB = unreal.SubobjectDataBlueprintFunctionLibrary


def describe(bp):
    out = {}
    for handle in SDS.k2_gather_subobject_data_for_blueprint(bp):
        obj = SLIB.get_object_for_blueprint(SDS.k2_find_subobject_data_from_handle(handle), bp)
        if obj is None:
            continue
        name = obj.get_name().split('_GEN_VARIABLE')[0]
        if not isinstance(obj, unreal.SceneComponent):
            continue
        loc = obj.get_editor_property('relative_location')
        rot = obj.get_editor_property('relative_rotation')
        scale = obj.get_editor_property('relative_scale3d')
        entry = {'loc': [round(loc.x, 3), round(loc.y, 3), round(loc.z, 3)],
                 'rot': [round(rot.pitch, 3), round(rot.yaw, 3), round(rot.roll, 3)],
                 'scale': [round(scale.x, 4), round(scale.y, 4), round(scale.z, 4)], 'outer': obj.get_outer().get_name()}
        if name == 'BuildingMeshComponent':
            mesh = obj.get_editor_property('static_mesh')
            entry['mesh'] = mesh.get_path_name() if mesh else None
        out[name] = entry
    return out


def main():
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    out = {}
    for name in NAMES:
        path = WALL + name
        data = registry.get_asset_by_object_path(path + '.' + name)
        entry = {'found': data.is_valid()}
        if data.is_valid():
            entry['parent_class'] = str(data.get_tag_value('ParentClass'))
            bp = unreal.load_asset(path)
            entry['generated_class'] = unreal.BlueprintEditorLibrary.generated_class(bp).get_path_name()
            entry['components'] = describe(bp)
        out[name] = entry
    meshes = {}
    for name in ('SM_RustedRefinery_WalkableWall', 'SM_RustedRefinery_WalkableWallHalf', 'SM_RustedRefinery_WalkableWallQuarter'):
        mesh = unreal.load_asset('/Game/RTS_Survival/Meshes/RustedRefinery/' + name)
        meshes[name] = {
            'materials': [[str(m.get_editor_property('material_slot_name')),
                           m.get_editor_property('material_interface').get_path_name() if m.get_editor_property('material_interface') else None]
                          for m in mesh.get_editor_property('static_materials')],
            'lods': mesh.get_num_lods(),
            'sections_per_lod': [mesh.get_num_sections(lod) for lod in range(mesh.get_num_lods())],
            'sockets': len(mesh.get_sockets_by_tag('')),
        }
    out['meshes'] = meshes
    with open(OUT, 'w') as handle:
        json.dump(out, handle, indent=1)
    unreal.log('RTS_SHORT_WALLS_BP_CHECK ' + json.dumps(out))


main()
