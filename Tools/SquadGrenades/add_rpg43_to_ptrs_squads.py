"""Give every Soviet PTRS squad the RPG-43 anti-tank grenade that Large PTRS and Red Hammer PTRS already carry.

Copies the RPG43Grenade component settings from Rus_Squad_LargePTRSSquad. Rus_Squad_PTRS_Soviet inherits it from
Rus_Squad_PTRS. Mosin PTRS keeps its RG-42 on card slot 7 and gets the RPG-43 on slot 8.

Headless: UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script=<this file> -nullrhi -DisablePlugins=Fab
Set env PTRS_SAVE=1 to save; without it this is a dry run.
"""
import os

import unreal

ROOT = '/Game/RTS_Survival/Blueprints/Squads/Rus/'
SOURCE_BP = ROOT + 'Rus_Squad_LargePTRSSquad'
COMPONENT_NAME = 'RPG43Grenade'
# Blueprint -> card slot for the RPG-43.
TARGETS = {
    ROOT + 'Rus_Squad_PTRS': 7,
    ROOT + 'Guards/Rus_Guard_PTRS': 7,
    ROOT + 'Rus_Squad_MosinPTRS': 8,
}
SAVE = os.environ.get('PTRS_SAVE') == '1'

sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
lib = unreal.SubobjectDataBlueprintFunctionLibrary


def log(msg):
    unreal.log_warning('[PTRSAT] ' + str(msg))


def find_component(bp, predicate):
    handles = sds.k2_gather_subobject_data_for_blueprint(bp)
    for h in handles:
        data = lib.get_data(h)
        obj = lib.get_object(data)
        if obj and predicate(str(lib.get_variable_name(data)), obj):
            return h, obj
    return None, None


def is_grenade(obj):
    return obj.get_class().get_name() == 'GrenadeComponent'


def main():
    source_bp = unreal.load_asset(SOURCE_BP)
    _, source = find_component(source_bp, lambda name, obj: name == COMPONENT_NAME)
    if not source:
        log('ABORT: source component missing')
        return

    for path, slot in TARGETS.items():
        bp = unreal.load_asset(path)
        if not bp:
            log('MISSING ' + path)
            continue
        _, existing = find_component(bp, lambda name, obj: is_grenade(obj) and str(
            obj.get_editor_property('M_Settings').get_editor_property('grenade_ability')).find('RPG43') >= 0)
        if existing:
            log('{}: already has RPG-43, skipped'.format(path))
            continue
        handles = sds.k2_gather_subobject_data_for_blueprint(bp)
        params = unreal.AddNewSubobjectParams(parent_handle=handles[0], new_class=unreal.GrenadeComponent,
                                              blueprint_context=bp)
        new_handle, fail_reason = sds.add_new_subobject(params)
        if not lib.is_handle_valid(new_handle):
            log('{}: add failed: {}'.format(path, fail_reason))
            continue
        sds.rename_subobject(new_handle, unreal.Text(COMPONENT_NAME))
        component = lib.get_object(lib.get_data(new_handle))
        # The struct from get_editor_property writes through to the source here, so put the source slot back after.
        settings = source.get_editor_property('M_Settings')
        source_slot = settings.get_editor_property('preferred_index')
        settings.set_editor_property('preferred_index', slot)
        component.set_editor_property('M_Settings', settings)
        settings.set_editor_property('preferred_index', source_slot)
        source.set_editor_property('M_Settings', settings)

        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        _, check = find_component(bp, lambda name, obj: name == COMPONENT_NAME)
        if not check:
            log('{}: component gone after compile, not saving'.format(path))
            continue
        s = check.get_editor_property('M_Settings')
        log('{}: added {} type={} slot={} dmg={} pen={} stick={} cd={}'.format(
            path, COMPONENT_NAME, s.get_editor_property('grenade_ability'), s.get_editor_property('preferred_index'),
            s.get_editor_property('damage'), s.get_editor_property('max_armor_pen'),
            s.get_editor_property('stick_to_vehicles'), s.get_editor_property('cooldown')))
        if SAVE:
            log('{}: saved={}'.format(path, unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)))

    # Final read of every grenade on the source and targets: slots must be 7 (source), 7, 7, 8.
    for path in [SOURCE_BP] + list(TARGETS):
        bp = unreal.load_asset(path)
        for h in sds.k2_gather_subobject_data_for_blueprint(bp):
            data = lib.get_data(h)
            obj = lib.get_object(data)
            if obj and is_grenade(obj):
                s = obj.get_editor_property('M_Settings')
                log('final {} {} {} slot={}'.format(path.rsplit('/', 1)[1], lib.get_variable_name(data),
                                                     s.get_editor_property('grenade_ability'),
                                                     s.get_editor_property('preferred_index')))


main()
