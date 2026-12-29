"""Reads the dust effects: curves, sprite materials and how those are lit. Changes nothing."""
import unreal
R = '/Game/RTS_Survival/'
E = R + 'Blueprints/Environment/DestructableEnvActor/Effects/'
SYSTEMS = (E + 'NS_DestructionSmoke_Large', E + 'NS_DestructionSmoke_Dusty', R + 'ImpactSfxVfx/5Artillery/Stone/NS_Artillery_StoneImpact',
           R + 'ImpactSfxVfx/4SuperHeavyCalibre/Stone/NS_RTSDebrisExplosion_Huge')
V = R + 'SpecialEffects/ArmyVFX/Materials/'
MATERIALS = (V + 'M_Fire_Smoke', V + 'M_Fire_Smoke_Translucent', R + 'SpecialEffects/AllExplosions/Materials/MI_Explosion_Sand',
             R + 'Blueprints/GroundVehicles/BaseAndNomadic/NomadicDeploy/FX/MI_Deploy_Dust')
say = lambda text: unreal.log_warning('RUINFALL ' + text)
keep = [unreal.load_asset(p) for p in SYSTEMS]


def dump(cls, names):
    for o in unreal.ObjectIterator(cls):
        path = o.get_path_name() if o else ''
        if not any(path.startswith(p + '.') for p in SYSTEMS):
            continue
        say('%s %s' % (cls.__name__, path[-130:]))
        for name in names:
            try:
                value = o.get_editor_property(name)
                say('    %s %s' % (name, value.export_text()[:300] if hasattr(value, 'export_text') else value))
            except Exception as e:  # noqa: BLE001
                say('    %s: %r' % (name, e))


for m in MATERIALS:
    a = unreal.load_asset(m)
    if a is None:
        say('missing ' + m)
        continue
    b = a.get_base_material()
    say('MATERIAL %s base=%s shading=%s blend=%s lighting=%s' % (a.get_name(), b.get_path_name(), b.get_editor_property('shading_model'),
                                                                b.get_editor_property('blend_mode'), b.get_editor_property('translucency_lighting_mode')))
    try:
        lib = unreal.MaterialEditingLibrary
        say('    emissive=%s base colour=%s' % (lib.get_material_property_input_node(b, unreal.MaterialProperty.MP_EMISSIVE_COLOR),
                                               lib.get_material_property_input_node(b, unreal.MaterialProperty.MP_BASE_COLOR)))
        say('    scalars %s' % [(str(n), round(lib.get_material_default_scalar_parameter_value(b, n), 3)) for n in lib.get_scalar_parameter_names(b)])
        say('    vectors %s' % [(str(n), lib.get_material_default_vector_parameter_value(b, n).to_tuple()) for n in lib.get_vector_parameter_names(b)])
    except Exception as e:  # noqa: BLE001
        say('    %r' % e)
for cls, names in (('NiagaraDataInterfaceColorCurve', ('red_curve', 'green_curve', 'alpha_curve')), ('NiagaraSpriteRendererProperties', ('material',))):
    if hasattr(unreal, cls):
        dump(getattr(unreal, cls), names)
