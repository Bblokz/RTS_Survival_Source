# Team colour on the unload cranes (refinery, HQ, metal depot): worn paint on a few solid pieces, bare tank metal elsewhere.
# - M_RefineryCrane_TankMetal gets a paint layer in the owner's colour (custom primitive data 4-7, written by
#   AResourceUnloadStation through FRTS_TeamColor). TC_CranePaint 0 (default) or no colour picked = the unchanged metal.
#   The paint covers two boxes in mesh space (TC_BoxAMin/Max, TC_BoxBMin/Max) and is worn off on the metal's scuffs.
# - One instance per part, MI_CraneTeam_<Part>, holds that part's boxes and switches the paint on.
# Headless, with no editor or game holding the assets:
#   UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file> -nullrhi
# RTS_DRY_RUN=1: everything in memory, nothing saved. Safe to re-run: change PARTS and run again to move the paint.
import os

import unreal

BASE = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/'
REFINERY = BASE + 'GerEco/OpelBlitz_Ref/UnloadCrane/'
HQ = BASE + 'SKDFZ-7/UnloadCrane/'
DEPOT = BASE + 'GerEco/Opel_MetalVault/UnloadElevator/'
METAL = REFINERY + 'M_RefineryCrane_TankMetal'
ALL = ((-9999, -9999, -9999), (9999, 9999, 9999))
OFF = ((0, 0, 0), (0, 0, 0))
# Part -> (meshes, box A, box B). Boxes are (min, max) in mesh centimetres.
PARTS = {
    'GrabHead': ([REFINERY + 'SM_RefUnload_GrabHead', HQ + 'SM_HQUnload_GrabHead'], ALL, OFF),
    # Knuckle crane: machinery cabinet; sleeve at the boom tip.
    'Turret': ([REFINERY + 'SM_RefUnload_Turret'], ((-59, -38, 11), (59, 38, 45)), OFF),
    'Boom2': ([REFINERY + 'SM_RefUnload_Boom2'], ((284, -20, -22), (323, 20, 14)), OFF),
    # Luffing crane: counterweight and mast head; jib sleeves.
    'LuffHouse': ([REFINERY + 'SM_RefTwin_LuffHouse'], ((-207, -58, 22), (-140.5, 58, 118)), ((-85, -19, 415), (-55, 19, 445))),
    'LuffJib': ([REFINERY + 'SM_RefTwin_LuffJib'], ((352, -20, -26), (392, 20, 18)), ((-19, -22, -22), (19, 22, 22))),
    # HQ: the gantry cross beams over the rail; the trolley's box.
    'HQRail': ([HQ + 'SM_HQUnload_Rail'], ((-500, -420, 626), (960, 290, 660)), OFF),
    'HQTrolley': ([HQ + 'SM_HQUnload_TrolleyBody'], ((-39, -19, -47), (39, 19, -21.5)), OFF),
    # Metal depot: the hood over the elevator head; a band round the hopper's outer end (not over the belt).
    'DepotFrame': ([DEPOT + 'SM_DepotElevator_Frame'], ((-76, -122, 409), (32, 23, 487)), ((-92, -454, 104), (48, -392, 147))),
}
PAINT_ROUGHNESS = 0.55
MASK_HLSL = """[branch] if (TeamWeight <= 0.0 || Enabled <= 0.0) { return 0.0; }
float3 A = saturate((Pos - AMin) * 2.0 + 0.5) * saturate((AMax - Pos) * 2.0 + 0.5);
float3 B = saturate((Pos - BMin) * 2.0 + 0.5) * saturate((BMax - Pos) * 2.0 + 0.5);
float InA = A.x * A.y * A.z * step(1.0, AMax.x - AMin.x);
float InB = B.x * B.y * B.z * step(1.0, BMax.x - BMin.x);
// The metal's light scuffs show through the paint.
float Lum = dot(pow(max(Base, 0.0), 1.0 / 2.2), float3(0.30, 0.59, 0.11));
float Worn = smoothstep(0.38, 0.425, Lum) * 0.75;
return max(InA, InB) * (1.0 - Worn) * 0.94 * saturate(Enabled) * saturate(TeamWeight);
"""
PAINT_HLSL = """[branch] if (Mask <= 0.0) { return Base; }
float3 S = pow(max(Base, 0.0), 1.0 / 2.2);
// The metal's own brightness stays in the paint as grime (gamma space, as the Soviet wall stripe).
float Grime = clamp(0.62 + 5.0 * (dot(S, float3(0.30, 0.59, 0.11)) - 0.362), 0.4, 0.85);
return pow(max(lerp(S, pow(saturate(Team), 1.0 / 2.2) * Grime, Mask), 0.0), 2.2);
"""
DRY_RUN = os.environ.get('RTS_DRY_RUN') == '1'
LOG = 'RTS_CRANE_TEAM'
MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
MP = unreal.MaterialProperty


def log(msg):
    unreal.log_warning('%s %s' % (LOG, msg))


def load(path):
    asset = unreal.load_asset(path)
    if asset is None:
        raise RuntimeError('missing %s' % path)
    return asset


def link(source, output, target, pin):
    if not MEL.connect_material_expressions(source, output, target, pin):
        raise RuntimeError('link failed: %s.%s -> %s.%s' % (source.get_name(), output, target.get_name(), pin))


def add_paint_layer(metal):
    if 'TC_CranePaint' in [str(name) for name in MEL.get_scalar_parameter_names(metal)]:
        log('paint layer present')
        return False
    samples = {p: MEL.get_material_property_input_node(metal, p) for p in (MP.MP_BASE_COLOR, MP.MP_METALLIC, MP.MP_ROUGHNESS)}

    def node(cls, x, y, **props):
        expression = MEL.create_material_expression(metal, cls, x, y)
        for key, value in props.items():
            expression.set_editor_property(key, value)
        return expression

    def custom(code, pins, out, x, y):
        inputs = []
        for name in pins:
            pin = unreal.CustomInput()
            pin.set_editor_property('input_name', name)
            inputs.append(pin)
        return node(unreal.MaterialExpressionCustom, x, y, code=code, output_type=out, inputs=inputs)

    team = node(unreal.MaterialExpressionVectorParameter, -450, 700, parameter_name='TeamColor', group='TeamColor',
                default_value=unreal.LinearColor(0, 0, 0, 0), use_custom_primitive_data=True, primitive_data_index=4)
    enabled = node(unreal.MaterialExpressionScalarParameter, -450, 900, parameter_name='TC_CranePaint', group='TeamColor',
                   default_value=0.0)
    position = node(unreal.MaterialExpressionLocalPosition, -450, 1000,
                    included_offsets=unreal.PositionIncludedOffsets.EXCLUDE_OFFSETS)
    mask = custom(MASK_HLSL, ['Base', 'TeamWeight', 'Enabled', 'Pos', 'AMin', 'AMax', 'BMin', 'BMax'],
                  unreal.CustomMaterialOutputType.CMOT_FLOAT1, 0, 800)
    base = samples[MP.MP_BASE_COLOR]
    link(base, 'RGB', mask, 'Base')
    link(team, 'A', mask, 'TeamWeight')
    link(enabled, '', mask, 'Enabled')
    link(position, '', mask, 'Pos')
    for index, pin in enumerate(('AMin', 'AMax', 'BMin', 'BMax')):
        box = node(unreal.MaterialExpressionVectorParameter, -450, 1150 + index * 180, parameter_name='TC_Box' + pin,
                   group='TeamColor', default_value=unreal.LinearColor(0, 0, 0, 0))
        link(box, '', mask, pin)
    paint = custom(PAINT_HLSL, ['Base', 'Team', 'Mask'], unreal.CustomMaterialOutputType.CMOT_FLOAT3, 300, -300)
    link(base, 'RGB', paint, 'Base')
    link(team, '', paint, 'Team')
    link(mask, '', paint, 'Mask')
    ok = MEL.connect_material_property(paint, '', MP.MP_BASE_COLOR)
    for prop, painted, y in ((MP.MP_METALLIC, 0.0, 0), (MP.MP_ROUGHNESS, PAINT_ROUGHNESS, 300)):
        lerp = node(unreal.MaterialExpressionLinearInterpolate, 300, y, const_b=painted)
        link(samples[prop], 'R', lerp, 'A')
        link(mask, '', lerp, 'Alpha')
        ok = MEL.connect_material_property(lerp, '', prop) and ok
    if not ok:
        raise RuntimeError('material output link failed')
    MEL.recompile_material(metal)
    log('paint layer added')
    return True


def make_instance(part, box_a, box_b, metal):
    name = 'MI_CraneTeam_' + part
    path = REFINERY + name
    if EAL.does_asset_exist(path):
        instance = load(path)
    else:
        instance = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, REFINERY[:-1], unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(instance, metal)
    MEL.set_material_instance_scalar_parameter_value(instance, 'TC_CranePaint', 1.0)
    for pin, corner in (('AMin', box_a[0]), ('AMax', box_a[1]), ('BMin', box_b[0]), ('BMax', box_b[1])):
        MEL.set_material_instance_vector_parameter_value(instance, 'TC_Box' + pin, unreal.LinearColor(*corner, 0))
    MEL.update_material_instance(instance)
    return instance


def apply_team_color():
    metal = load(METAL)
    changed = [metal] if add_paint_layer(metal) else []
    for part, (paths, box_a, box_b) in PARTS.items():
        instance = make_instance(part, box_a, box_b, metal)
        changed.append(instance)
        for path in paths:
            mesh = load(path)
            mesh.set_material(0, instance)
            log('%s -> %s' % (mesh.get_name(), mesh.static_materials[0].material_interface.get_name()))
            changed.append(mesh)
    return changed


assets = apply_team_color()
if DRY_RUN:
    log('DRY RUN, nothing saved')
else:
    failed = [a.get_name() for a in assets if not EAL.save_loaded_asset(a, False)]
    log('SAVE FAILED %s' % failed if failed else 'saved %d assets' % len(assets))
log('DONE')
