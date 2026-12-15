"""Point GA_SovietReconFlight at the Po-2 recon plane and build its crash collection."""
import unreal
DA = '/Game/RTS_Survival/Blueprints/GlobalAbilitySystem/DA_GlobalAbilitySystem'
PO2 = '/Game/RTS_Survival/Blueprints/Aircraft/RusAircraft/PO2/Rus_PO2_Aircraft_Recon.Rus_PO2_Aircraft_Recon_C'
da = unreal.load_asset(DA)
m = da.get_editor_property('m_ability_templates_by_type')
ab = [v for k, v in m.items() if 'GA_SOVIET_RECON_FLIGHT' in str(k)][0]
st = ab.get_editor_property('m_strip_flight_settings')
st.set_editor_property('aircraft_class', unreal.SoftClassPath(PO2) if False else unreal.load_class(None, PO2))
ab.set_editor_property('m_strip_flight_settings', st)
da.modify()
print('PO2_DA', ab.get_editor_property('m_strip_flight_settings'))
print('PO2_SAVE', unreal.EditorAssetLibrary.save_asset(DA, only_if_is_dirty=False))
unreal.SystemLibrary.execute_console_command(None, 'RTS.Aircraft.BuildCrashCollections Rus_PO2 Overwrite')
print('PO2_GC', unreal.EditorAssetLibrary.list_assets('/Game/RTS_Survival/Blueprints/Aircraft/CrashCollections', recursive=False)[-60:])
