"""One-off: Rus_Squad_PTRS_Soviet has an empty entry in SquadUnitClasses (logged as an error on every spawn). Removes it."""
import unreal

path = '/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_PTRS_Soviet'
defaults = unreal.get_default_object(unreal.load_object(None, path + '.Rus_Squad_PTRS_Soviet_C'))
units = list(defaults.get_editor_property('SquadUnitClasses'))
unreal.log_warning(f'RTS_PTRS before {[u and str(u) for u in units]}')
kept = [u for u in units if u and str(u) != 'None']
soft_empty = [u for u in units if u not in kept]
if soft_empty and kept:
    defaults.set_editor_property('SquadUnitClasses', kept)
    blueprint = unreal.load_asset(path)
    unreal.log_warning(f'RTS_PTRS saved {unreal.EditorAssetLibrary.save_loaded_asset(blueprint, False)} '
                       f'after {[str(u) for u in defaults.get_editor_property("SquadUnitClasses")]}')
