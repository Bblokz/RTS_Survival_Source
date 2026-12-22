import unreal
cls = unreal.load_class(None, '/Game/RTS_Survival/Blueprints/Behaviours/ForAimAbility/Beh_Aim_BrumbarBarrage.Beh_Aim_BrumbarBarrage_C')
cdo = unreal.get_default_object(cls)
for name in ('behaviour_weapon_attributes', 'behaviour_weapon_multipliers', 'weapon_attributes', 'behaviour_weapon_attribute_multipliers'):
    try:
        unreal.log('NW_BEH %s %s' % (name, cdo.get_editor_property(name).export_text()))
    except Exception as error:
        unreal.log('NW_BEH no %s' % name)
unreal.log('NW_BEH DONE OK')
