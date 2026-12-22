"""SK_Kursk sun light function: slow cloud banks over the steppe with a standing sunbreak on the middle field (2026-12-22).

Fork of Source/Tools/BerlinMap/lighting/berlin_light_function_build.py (doc: Source/Docs/Lighting/BerlinLighting.md):
same proven graph (copies of the First Mission assets), own Custom code and defaults. Run in the editor:
    import ku_light_function_build as LF; LF.run()
"""
import sys

import unreal

sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/MapDesigner/Skirmish/Kursk')
import gen_kursk as K  # noqa: E402

SKY = '/Game/RTS_Survival/Materials/Sky/'
COPIES = [(SKY + 'MPC_FirstMissionSunbreaks', SKY + 'MPC_KurskSky'),
          (SKY + 'MF_FirstMissionSunbreakField', SKY + 'MF_KurskSkyField'),
          (SKY + 'M_LF_FirstMissionSunbreaks', SKY + 'M_LF_KurskSky')]
DEFAULTS = {
    # broad banks: a game-height view holds one edge at a time, the shade stays readable for units
    'SunbreakWorldSize': 11500.0, 'CloudCoverPower': 0.52, 'SunbreakContrast': 1.5,
    'ShadeTransmission': 0.28, 'SunTransmission': 1.0,
    'CloudDriftScale': 1.0, 'RayDetailDrift': 110.0,
    'RayDetailWorldSize': 4200.0, 'RayDetailStrength': 0.22, 'RayDetailFloor': 0.88,
    'LegacyWeight': 1.0,
}
FIELD_CODE = '''
float2 WindDir = normalize(float2(0.45, 1.0));
float2 Across = float2(-WindDir.y, WindDir.x);
float Speed = RayDetailDrift * CloudDriftScale;
float2 P = Position.xy;

// fixed composition term, the same for both teams (point symmetric): the middle field stands in a lasting break of the
// cloud, the two hill crowns catch light, the map rim sinks into shade
float Middle = 1.0 - smoothstep(5000.0, 15000.0, length(P * float2(1.15, 0.85)));
float2 HillPos = float2(HILL_X, HILL_Y);
float Crowns = 1.0 - smoothstep(3500.0, 9500.0, min(length(P - HillPos), length(P + HillPos)));
float Rim = smoothstep(27000.0, 43000.0, max(abs(P.x), abs(P.y)));
float Clear = saturate(LegacyWeight) * saturate(max(Middle, 0.7 * Crowns));
float Pall = saturate(LegacyWeight) * Rim;

// drifting cloud banks: soft value noise, three octaves (the Berlin smoke pall's noise), long along the wind
struct FKurskCloud
{
    float Hash(float2 Cell) { return frac(sin(dot(Cell, float2(127.1, 311.7))) * 43758.5453); }
    float Value(float2 Q)
    {
        float2 Cell = floor(Q);
        float2 F = frac(Q);
        F = F * F * (3.0 - 2.0 * F);
        return lerp(lerp(Hash(Cell), Hash(Cell + float2(1.0, 0.0)), F.x),
                    lerp(Hash(Cell + float2(0.0, 1.0)), Hash(Cell + float2(1.0, 1.0)), F.x), F.y);
    }
    float Soft3(float2 Q) { return Value(Q) * 0.60 + Value(Q * 2.03 + 17.3) * 0.28 + Value(Q * 4.11 + 41.7) * 0.12; }
};
FKurskCloud CloudNoise;
float WorldSize = max(SunbreakWorldSize, 2000.0);
float2 Ground = P - Time * Speed * WindDir;
float2 BankUV = float2(dot(Ground, WindDir), dot(Ground, Across) * 1.7) / WorldSize;
float Cloud = CloudNoise.Soft3(BankUV);
float Threshold = CloudCoverPower - 0.06 * Pall + 0.12 * Clear;
float Soft = 0.15 / max(SunbreakContrast, 0.1);
float Opening = 1.0 - smoothstep(Threshold - Soft, Threshold + Soft, Cloud);
float2 WispGround = P - Time * Speed * 1.25 * WindDir;
float2 WispUV = float2(dot(WispGround, WindDir), dot(WispGround, Across) * 1.5) / max(RayDetailWorldSize, 1000.0);
float Fine = lerp(1.0, smoothstep(0.3, 0.7, CloudNoise.Soft3(WispUV + 73.1)), saturate(RayDetailStrength));
float Pools = Opening * lerp(RayDetailFloor, 1.0, Fine);
float Transmission = lerp(ShadeTransmission, SunTransmission, Pools) * (1.0 - 0.10 * Pall);
return float3(saturate(Transmission), Opening, Fine);
'''.replace('HILL_X', '%.1f' % (K.HILL[0] * 100.0)).replace('HILL_Y', '%.1f' % (K.HILL[1] * 100.0))


def log(message):
    unreal.log_warning('KURSK_LIGHT ' + message)


def run():
    eal = unreal.EditorAssetLibrary
    for source, target in COPIES:
        if not eal.does_asset_exist(target):
            if not eal.duplicate_asset(source, target):
                raise RuntimeError('duplicate failed: ' + target)
    collection = unreal.load_asset(SKY + 'MPC_KurskSky')
    params = collection.get_editor_property('scalar_parameters')
    names = []
    for index, parameter in enumerate(params):
        name = str(parameter.get_editor_property('parameter_name'))
        names.append(name)
        parameter.set_editor_property('default_value', DEFAULTS[name])
        params[index] = parameter
    collection.set_editor_property('scalar_parameters', params)
    eal.save_loaded_asset(collection, False)
    field = unreal.load_asset(SKY + 'MF_KurskSkyField')
    bound = 0
    for index in range(len(params)):
        expression = unreal.load_object(None, field.get_path_name() + ':MaterialExpressionCollectionParameter_%d' % index)
        if expression is None:
            raise RuntimeError('collection parameter node %d missing in the field function' % index)
        expression.set_editor_property('collection', collection)
        bound += 1
    custom = unreal.load_object(None, field.get_path_name() + ':MaterialExpressionCustom_0')
    if custom is None:
        raise RuntimeError('Custom node missing in the field function')
    inputs = [str(i.get_editor_property('input_name')) for i in custom.get_editor_property('inputs')]
    custom.set_editor_property('code', FIELD_CODE)
    custom.set_editor_property('desc', 'Kursk: slow cloud banks plus a standing sunbreak on the middle field')
    unreal.MaterialEditingLibrary.update_material_function(field)
    eal.save_loaded_asset(field, False)
    # The light function itself is rebuilt from scratch every run: absolute world position -> field -> transmission.
    # (Repointing the copied First Mission material at the Berlin field dropped its pin links and left the sun black.)
    mel = unreal.MaterialEditingLibrary
    light_function = unreal.load_asset(SKY + 'M_LF_KurskSky')
    mel.delete_all_material_expressions(light_function)
    light_function.set_editor_property('material_domain', unreal.MaterialDomain.MD_LIGHT_FUNCTION)
    function_inputs = [str(e.get_editor_property('input_name')) for e in unreal.ObjectIterator(unreal.MaterialExpressionFunctionInput)
                       if e.get_path_name().startswith(field.get_path_name() + ':')]
    function_outputs = [str(e.get_editor_property('output_name')) for e in unreal.ObjectIterator(unreal.MaterialExpressionFunctionOutput)
                        if e.get_path_name().startswith(field.get_path_name() + ':')]
    call = mel.create_material_expression(light_function, unreal.MaterialExpressionMaterialFunctionCall, -500, 0)
    call.set_material_function(field)
    linked_inputs = []
    for name in function_inputs:
        if 'pos' in name.lower():
            position = mel.create_material_expression(light_function, unreal.MaterialExpressionWorldPosition, -900, 0)
            if not mel.connect_material_expressions(position, '', call, name):
                raise RuntimeError('could not wire world position into ' + name)
            linked_inputs.append(name)
    out_name = next((n for n in function_outputs if 'trans' in n.lower()), function_outputs[0] if function_outputs else '')
    mask = mel.create_material_expression(light_function, unreal.MaterialExpressionComponentMask, -200, 0)
    mask.set_editor_property('r', True)
    mask.set_editor_property('g', False)
    mask.set_editor_property('b', False)
    mask.set_editor_property('a', False)
    if not mel.connect_material_expressions(call, out_name, mask, ''):
        raise RuntimeError('could not wire the field output %r' % out_name)
    if not mel.connect_material_property(mask, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR):
        raise RuntimeError('could not wire emissive')
    mel.recompile_material(light_function)
    eal.save_loaded_asset(light_function, False)
    log('parameters %s' % names)
    log('custom inputs %s; collection nodes bound %d' % (inputs, bound))
    log('field inputs %s outputs %s; wired position into %s, output %r' % (function_inputs, function_outputs, linked_inputs, out_name))


if __name__ == '__main__':
    run()
