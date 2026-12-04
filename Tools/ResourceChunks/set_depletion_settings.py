"""Sets UResourceDepletionComponent settings on the resource Blueprints (2026-12-04).

Needs an editor build that has FResourceDepletionSettings.bHandleEmptyInsteadOfBlueprint. Run in the shared editor
once it runs that build, or in a throwaway DebugGame editor:
  UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject
    -ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall
    -ExecCmds="py D:/UE5Projects/RTS_Survival/Source/Tools/ResourceChunks/set_depletion_settings.py"
    -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -QuitAfterDepletionSettings

- Radixite crystals: their BP_OnResourceStorageEmpty hides the crystal and drives the geometry collection by hand, so
  the component handles the empty resource instead (stump debris + the crystal collapse sound and VFX it used).
- Crater: no empty event; the component throws the crystals' and the core's stumps and the crater stays.
- Metal towers: less height noise on the break order (the lattice otherwise leaves hanging braces).
"""
import json
import unreal

ROOT = '/Game/RTS_Survival/Blueprints/Resources/ChildBps/'
CRYSTALS = ['Radixite/Resource_Radixite_Crystal' + suffix for suffix in
            ('', '_Large', '_LargePoint', '_LargeWithGrowth', '_LargeWithGrowthFast', '_NoDecal', '_SmallDecal',
             '_SmDecal_Growth')]
CRATER = 'Radixite/Resource_Radixite_Crater0'
TOWERS = ['Metal/Resource_MetalTower']
TOWER_HEIGHT_JITTER = 0.04
RESULT = 'D:/UE5Projects/RTS_Survival/Saved/ResourceDepletionTest/settings_result.json'

SUBOBJECTS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
LIBRARY = unreal.SubobjectDataBlueprintFunctionLibrary


def crystal_collapse_fx_text():
    """FCollapseFX as import text: its fields are EditDefaultsOnly, which Python refuses to set on a loose struct."""
    vfx = '/Game/RTS_Survival/Blueprints/Resources/Crystals/VFX/NS_CrystalCollapse'
    sfx = '/Game/RTS_Survival/Sounds/DestructionAndCollapse/CollapsingCrystals/Cue_CollapsingCrystal'
    attenuation = '/Game/RTS_Survival/Sounds/Settings/Engine/Att_Engine'
    concurrency = '/Game/RTS_Survival/Sounds/Settings/Collapse/SC_Collapse'

    def ref(path):
        return f'"{path}.{path.rsplit("/", 1)[-1]}"'
    return (f'(CollapseVfx={ref(vfx)},FxLocationOffset=(X=0.0,Y=0.0,Z=150.0),CollapseSfx={ref(sfx)},'
            f'SfxAttenuation={ref(attenuation)},SfxConcurrency={ref(concurrency)})')


def depletion_template(blueprint):
    for handle in SUBOBJECTS.k2_gather_subobject_data_for_blueprint(blueprint):
        template = LIBRARY.get_object(LIBRARY.get_data(handle))
        if isinstance(template, unreal.ResourceDepletionComponent):
            return template
    return None


def apply(path, change):
    blueprint = unreal.load_asset(ROOT + path)
    template = depletion_template(blueprint)
    if template is None:
        return f'{path}: no ResourceDepletion component'
    settings = template.get_editor_property('settings')
    change(settings)
    template.set_editor_property('settings', settings)
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    saved = unreal.EditorAssetLibrary.save_loaded_asset(blueprint, False)
    after = depletion_template(blueprint).get_editor_property('settings')
    return (f'{path}: saved={saved} handle_empty={after.handle_empty_instead_of_blueprint} '
            f'destroy={after.destroy_owner_when_empty} jitter={after.order_height_jitter:.2f} '
            f'vfx={after.empty_collapse_fx.collapse_vfx.get_name() if after.empty_collapse_fx.collapse_vfx else None}')


def handle_empty(destroy_owner):
    def change(settings):
        settings.import_text(f'(bHandleEmptyInsteadOfBlueprint=True,EmptyCollapseFX={crystal_collapse_fx_text()},'
                             f'bDestroyOwnerWhenEmpty={destroy_owner})')
    return change


def lower_jitter(settings):
    settings.import_text(f'(OrderHeightJitter={TOWER_HEIGHT_JITTER})')


def main():
    lines = []
    try:
        lines += [apply(path, handle_empty(True)) for path in CRYSTALS]
        lines.append(apply(CRATER, handle_empty(False)))
        lines += [apply(path, lower_jitter) for path in TOWERS]
    except Exception as error:  # noqa: BLE001 - report, never hang a throwaway editor
        lines.append('ERROR ' + repr(error))
    for line in lines:
        unreal.log('RTS_DEPLETION_SETTINGS ' + line)
    import os
    os.makedirs(os.path.dirname(RESULT), exist_ok=True)
    json.dump(lines, open(RESULT, 'w', encoding='utf-8'), indent=1)
    if '-QuitAfterDepletionSettings'.lower() in unreal.SystemLibrary.get_command_line().lower():
        unreal.SystemLibrary.quit_editor()


main()
