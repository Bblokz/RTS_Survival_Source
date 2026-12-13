"""Prints the parent class of the inner corner wall Blueprints and the gate C Blueprint (headless check).

Run with UnrealEditor-Cmd -run=pythonscript -script=<this file>; writes Saved/SkirmishAI/Walls/inner_corner_parent.json.
"""
import json
import os

import unreal

FOLDER = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Wall/'
ASSETS = [
    FOLDER + 'Rus_Building_WallInnerCorner',
    FOLDER + 'Rus_Building_WallInnerCorner_Soviet',
    FOLDER + 'Rus_Building_Wall_Soviet',
    '/Game/RTS_Survival/Blueprints/Buildings/Walls/RusWalls/Gates/BP_RusWallGateC',
]


def main():
    out = {}
    for path in ASSETS:
        registry = unreal.AssetRegistryHelpers.get_asset_registry()
        data = registry.get_asset_by_object_path(path + '.' + path.rsplit('/', 1)[1])
        entry = {'found': data.is_valid()}
        if data.is_valid():
            entry['parent_class'] = str(data.get_tag_value('ParentClass'))
            entry['native_parent'] = str(data.get_tag_value('NativeParentClass'))
        out[path] = entry
    target = os.path.join(unreal.Paths.project_saved_dir(), 'SkirmishAI', 'Walls', 'inner_corner_parent.json')
    with open(target, 'w') as handle:
        json.dump(out, handle, indent=1)
    unreal.log('INNER_CORNER_PARENT ' + json.dumps(out))


main()
