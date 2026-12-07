"""Lists static meshes that can serve as crew props (rounds, bombs, clips, rockets, belts) with their bounds, so
the crew prop notifies can scale one mesh to a calibre.

Commandlet: UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file> -unattended -nullrhi
Writes Saved/TWCrewAnims/prop_meshes.json.
"""
import json
import unreal

WORDS = ('shell', 'round', 'clip', 'bomb', 'rocket', 'warhead', 'casing', 'ammo', 'belt', 'mine_', 'grenade',
         'binoc', 'projectile', 'cartridge', 'nebel', 'mortar')
registry = unreal.AssetRegistryHelpers.get_asset_registry()
found = []
for data in registry.get_assets_by_path('/Game', recursive=True):
    if str(data.asset_class_path.asset_name) != 'StaticMesh':
        continue
    name = str(data.asset_name)
    if not any(word in name.lower() for word in WORDS):
        continue
    mesh = data.get_asset()
    if mesh is None:
        continue
    box = mesh.get_bounding_box()
    found.append({'path': str(data.package_name), 'min': [box.min.x, box.min.y, box.min.z],
                  'max': [box.max.x, box.max.y, box.max.z],
                  'size': [box.max.x - box.min.x, box.max.y - box.min.y, box.max.z - box.min.z]})
with open(unreal.Paths.project_saved_dir() + 'TWCrewAnims/prop_meshes.json', 'w') as handle:
    json.dump(found, handle, indent=1)
unreal.log_warning('TWCREW_PROPS %d meshes' % len(found))
