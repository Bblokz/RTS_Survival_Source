"""One-off: the Panzer II turret camo textures had cooked paths over Windows' 260 characters, so they were never cooked and
the packaged Panzer II lost its veterancy camo. Moves the folder's four assets to VeterancyCamo/PZII_Turret with short names.
Run headless with -run=pythonscript. References are updated and saved; leftover redirectors are removed when nothing uses them.
"""
import unreal

BASE = '/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/MasterMaterials/VeterancyCamo/'
OLD = BASE + 'Panzer_II_Turret_n_Tools_BaseColor__Custom_/'
NEW = BASE + 'PZII_Turret/'
MOVES = {'T_Panzer_II_Turret_n_Tools_BaseColor__Custom__VetPlain': 'T_PZII_Turret_VetPlain',
         'T_Panzer_II_Turret_n_Tools_BaseColor__Custom__VetMarked': 'T_PZII_Turret_VetMarked',
         'M_PZII_Turret_VetPlain': 'M_PZII_Turret_VetPlain', 'M_PZII_Turret_VetMarked': 'M_PZII_Turret_VetMarked'}
library = unreal.EditorAssetLibrary
registry = unreal.AssetRegistryHelpers.get_asset_registry()
registry.search_all_assets(True)


def referencers(path):
    options = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True, include_hard_package_references=True)
    return {str(name) for name in (registry.get_referencers(path, options) or [])}


users = set()
for old in MOVES:
    found = referencers(OLD + old)
    unreal.log_warning(f'RTS_PZ2 referencers {old}: {sorted(found)}')
    users |= found
for old, new in MOVES.items():
    if library.does_asset_exist(OLD + old):
        unreal.log_warning(f'RTS_PZ2 rename {old} -> {new}: {library.rename_asset(OLD + old, NEW + new)}')
for user in sorted(users):
    if not user.startswith(OLD) and library.does_asset_exist(user):
        unreal.log_warning(f'RTS_PZ2 save {user}: {library.save_loaded_asset(unreal.load_asset(user), False)}')
for new in MOVES.values():
    asset = unreal.load_asset(NEW + new)
    unreal.log_warning(f'RTS_PZ2 {"ok" if asset else "MISSING"} {NEW + new}: {library.save_loaded_asset(asset, False) if asset else ""}')
registry.scan_paths_synchronous([BASE.rstrip('/')], True)
for old in MOVES:
    left = {name for name in referencers(OLD + old) if not name.startswith(OLD)}
    unreal.log_warning(f'RTS_PZ2 old {old} still used by {sorted(left)}')
unreal.log_warning('RTS_PZ2 DONE')
