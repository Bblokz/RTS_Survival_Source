"""Adds the missing Panzerwerfer class to the async spawner (idempotent): its depot slot could not be trained.
Run with UnrealEditor-Cmd -run=pythonscript. Same row as pw_register.py, without the shared-editor bridge."""
import unreal

SPAWNER = '/Game/RTS_Survival/Blueprints/Player/RTS_BP_RTSAsyncSpawner'
UNIT = ('/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/Panzerwerfer/'
        'Ger_Vehicle_Panzerwerfer.Ger_Vehicle_Panzerwerfer_C')
ARRAYS = ('setup_light_ger_vehicles', 'setup_medium_ger_vehicles', 'setup_heavy_ger_vehicles')


def rows(cdo):
    return {name: [row.export_text() for row in cdo.get_editor_property(name)] for name in ARRAYS}


blueprint = unreal.load_asset(SPAWNER)
cdo = unreal.get_default_object(blueprint.generated_class())
before = rows(cdo)
if any('Tank_Panzerwerfer' in text for texts in before.values() for text in texts):
    unreal.log('PZW already registered')
else:
    target = next(name for name in ARRAYS if any('TankSubtype=Tank_Pz38t_R,' in text for text in before[name]))
    assert unreal.load_class(None, UNIT), UNIT
    row = unreal.TankTrainingOptionSetup()
    row.import_text('(TankSubtype=Tank_Panzerwerfer,UnitClass="%s")' % UNIT)
    assert 'Ger_Vehicle_Panzerwerfer_C' in row.export_text(), row.export_text()
    cdo.modify()
    cdo.set_editor_property(target, list(cdo.get_editor_property(target)) + [row])
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    after = rows(unreal.get_default_object(blueprint.generated_class()))
    for name in ARRAYS:
        assert after[name][:len(before[name])] == before[name], name
        assert len(after[name]) == len(before[name]) + (name == target), name
    assert unreal.EditorAssetLibrary.save_asset(SPAWNER, only_if_is_dirty=False)
    unreal.log('PZW registered in %s, rows %s' % (target, {name: len(after[name]) for name in ARRAYS}))
