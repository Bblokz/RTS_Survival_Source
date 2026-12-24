"""Puts UAircraftJetExhaustComponent with NS_Ho229_JetExhaust on both Ho 229 Blueprints (python commandlet)."""
import unreal

FOLDER = '/Game/RTS_Survival/Blueprints/Aircraft/GerAircraft/HO229/'
EAL = unreal.EditorAssetLibrary
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SLIB = unreal.SubobjectDataBlueprintFunctionLibrary
system = unreal.load_asset(FOLDER + 'JetExhaust/NS_Ho229_JetExhaust')
assert system

for name in ('Ger_Aircraft_Horten229', 'Ger_Aircraft_Horten229_Airborne'):
    bp = unreal.load_asset(FOLDER + name)
    handles = SDS.k2_gather_subobject_data_for_blueprint(bp)
    found = [obj for obj in (SLIB.get_object_for_blueprint(SDS.k2_find_subobject_data_from_handle(h), bp) for h in handles)
             if isinstance(obj, unreal.AircraftJetExhaustComponent)]
    if found:
        component = found[0]
    else:
        handle, fail = SDS.add_new_subobject(unreal.AddNewSubobjectParams(
            parent_handle=handles[0], new_class=unreal.AircraftJetExhaustComponent, blueprint_context=bp))
        assert fail.is_empty(), fail
        SDS.rename_subobject(handle, unreal.Text('JetExhaust'))
        component = SLIB.get_object(SLIB.get_data(handle))
    component.set_editor_property('ExhaustSystem', system)
    # Rim of the right nozzle on SK_Ho229, measured in Blender.
    component.set_editor_property('Nozzle', unreal.Vector(-80, 66.8, 192))
    component.set_editor_property('AttachBoneName', 'B_Frame')
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    saved = EAL.save_asset(FOLDER + name, only_if_is_dirty=False)
    unreal.log_warning('HORTEN exhaust on %s nozzle=%s saved=%s' % (name, component.get_editor_property('Nozzle'), saved))
