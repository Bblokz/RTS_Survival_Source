import unreal
da=unreal.load_asset('/Game/RTS_Survival/Blueprints/GlobalAbilitySystem/DA_GlobalAbilitySystem')
m=da.get_editor_property('m_ability_templates_by_type')
for k,v in m.items():
    if 'RECON' in str(k).upper():
        print('K', k, v.get_class().get_name(), v.get_path_name())
        for p in ['m_strip_flight_settings','m_flight_settings','m_recon_settings']:
            try: print('  ', p, v.get_editor_property(p))
            except Exception as e: pass
