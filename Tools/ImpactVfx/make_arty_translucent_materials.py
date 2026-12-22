"""Builds translucent copies of the dithered (masked + DitherTemporalAA) materials the artillery impacts use.

Run in a headless editor with a real RHI (shaders compile, errors land in the log):
  UnrealEditor-Cmd.exe RTS_Survival.uproject -RenderOffscreen -unattended -ExecutePythonScript=<this file>

Every source master feeds an alpha product into DitherTemporalAA (or DitherTemporalAA_Large) and that into Opacity
Mask. The copy (in 5Artillery/Materials) instead feeds DepthFade(saturate(alpha * 1.2 - 0.1)) into Opacity, drops
the dither node and switches to BLEND_Translucent. The remap is the dither's mean coverage: DitherTemporalAA outputs
alpha + 0.16665 * k - 0.5 with k = 0..4 per pixel, clipped at 0.3333, so a pixel shows in (alpha - 0.1667) * 6 of 5
cases: nothing below ~0.1, solid above ~0.9. Raw alpha instead would show faint fringes the threshold hid and
thin the dense parts. Lighting:
- lit masters use TLM_VolumetricDirectional (per-pixel lookup of the translucency lighting volume, uses the material
  normal; no per-pixel surface lighting) and keep casting shadows through bCastDynamicShadowAsMasked. The shadow pass
  gets the remapped alpha WITHOUT DepthFade (Shadow Pass Switch), so DepthFade (which needs scene depth) stays out of
  the shadow depth pass;
- unlit masters (flash, glow) stay unlit.
Emissive is sanitised as a precaution (guard_emissive): pow(texture, x) can be Inf/NaN where the texture is black,
which the dither used to clip but translucency would blend. Pow bases get max(base, 0.001), Emissive is clamped to
[0, EMISSIVE_CAP].
The source masters are shared with many non-artillery explosions and are left untouched. Material instances are
copied and reparented to the new masters. The Niagara systems are pointed at the copies by
RTS.ImpactVfx.SwapMaterials with arty_translucent_swap.json (see Source/Docs/VFX/HowitzerImpacts.md). That command
also turns Niagara Pixel Coverage off on every sprite drawing one of these copies, as the engine applies it only to
translucent materials, so the masked originals never had it.
"""
import unreal

DEST = '/Game/RTS_Survival/ImpactSfxVfx/5Artillery/Materials'
ALL = '/Game/RTS_Survival/SpecialEffects/AllExplosions/Materials'
ARMY = '/Game/RTS_Survival/SpecialEffects/ArmyVFX/Materials'
MSV = '/Game/MsvFx_Niagara_Explosion_Pack_01/Resources/Materials'
DEPTH_FADE_DISTANCE = 60.0
DITHER_MATCH_SCALE = 1.2
DITHER_MATCH_OFFSET = -0.1
POW_BASE_FLOOR = 0.001
EMISSIVE_CAP = 5000.0

# source master -> copy name.
# NOT converted (they stay masked + dithered): the lit AllExplosions / ArmyVFX masters M_RTS_Explosion_1, M_Smoke_1,
# M_Smoke_2, M_Smoke_Wisp, M_Smoke_Wisp_2 and ArmyVFX M_Explosion_1 (fireball `main` and smoke_shockwave/smoke_after
# emitters). Their translucent copies drew the sprites as huge opaque black/orange quads that hid the scene, even with
# Opacity wired to a constant 0. Cause: a hidden UseConstant flag on the duplicated Opacity pin, which also affects
# M_Arty_Impact_3 and M_Arty_Glow_3 made here (Source/Docs/VFX/HowitzerImpacts.md). make_bomb_translucent_materials.py
# avoids it by copying the graph into a new material.
MASTERS = {
    f'{MSV}/MasterMTL/M_Smoke': 'M_Arty_MsvSmoke',
    '/Game/RTS_Survival/SpecialEffects/AA_OptimExplosions/Materials/M_RTS_Impact_3': 'M_Arty_Impact_3',
    f'{ALL}/M_RTS_Glow_3': 'M_Arty_Glow_3',
}
# source instance -> (copy name, source master it must hang under)
INSTANCES = {
    f'{MSV}/InstanceMTL/MI_Smoke_01': ('MI_Arty_MsvSmoke_01', f'{MSV}/MasterMTL/M_Smoke'),
    f'{ALL}/MI_Glow_3': ('MI_Arty_Glow_3', f'{ALL}/M_RTS_Glow_3'),
}

MEL = unreal.MaterialEditingLibrary
# The "Shadow Pass Switch" node (class MaterialExpressionShadowReplace; inputs Default / Shadow).
SHADOW_PASS_SWITCH = unreal.MaterialExpressionShadowReplace
EAL = unreal.EditorAssetLibrary
results = []


def log(text):
    results.append(text)
    unreal.log(f'RTS_ARTY_TRANSLUCENT {text}')


def fresh_copy(source, name):
    target = f'{DEST}/{name}'
    if EAL.does_asset_exist(target):
        EAL.delete_asset(target)
    copy = EAL.duplicate_asset(source, target)
    if copy is None:
        raise RuntimeError(f'cannot duplicate {source} -> {target}')
    return copy


def output_name(consumer, producer):
    try:
        return MEL.get_input_node_output_name_for_material_expression(consumer, producer) or ''
    except Exception:
        return ''


def scalar(material, name, value, x, y):
    parameter = MEL.create_material_expression(material, unreal.MaterialExpressionScalarParameter, x, y)
    parameter.set_editor_property('parameter_name', name)
    parameter.set_editor_property('default_value', value)
    return parameter


def dither_match(material, alpha, alpha_output, x, y):
    """saturate(alpha * DitherMatchScale + DitherMatchOffset): the dither's mean coverage (see the file header)."""
    scaled = MEL.create_material_expression(material, unreal.MaterialExpressionMultiply, x - 520, y)
    shifted = MEL.create_material_expression(material, unreal.MaterialExpressionAdd, x - 390, y)
    clamped = MEL.create_material_expression(material, unreal.MaterialExpressionSaturate, x - 260, y)
    ok = MEL.connect_material_expressions(alpha, alpha_output, scaled, 'A')
    ok = MEL.connect_material_expressions(scalar(material, 'DitherMatchScale', DITHER_MATCH_SCALE, x - 780, y + 60), '', scaled, 'B') and ok
    ok = MEL.connect_material_expressions(scaled, '', shifted, 'A') and ok
    ok = MEL.connect_material_expressions(scalar(material, 'DitherMatchOffset', DITHER_MATCH_OFFSET, x - 650, y + 140), '', shifted, 'B') and ok
    ok = MEL.connect_material_expressions(shifted, '', clamped, '') and ok
    return clamped, ok


def shadow_switch(material, depth_fade, clamped):
    """Opacity = DepthFade(...) in the main pass, the plain remapped alpha in the shadow pass."""
    x = depth_fade.get_editor_property('material_expression_editor_x')
    y = depth_fade.get_editor_property('material_expression_editor_y')
    switch = MEL.create_material_expression(material, SHADOW_PASS_SWITCH, x + 200, y)
    ok = MEL.connect_material_expressions(depth_fade, '', switch, 'Default')
    ok = MEL.connect_material_expressions(clamped, '', switch, 'Shadow') and ok
    ok = MEL.connect_material_property(switch, '', unreal.MaterialProperty.MP_OPACITY) and ok
    return ok


def collect_powers(material, node, found, seen):
    if node is None or node in seen:
        return
    seen.append(node)
    if isinstance(node, unreal.MaterialExpressionPower):
        found.append(node)
    for child in MEL.get_inputs_for_material_expression(material, node):
        collect_powers(material, child, found, seen)


def guard_emissive(material):
    """Floor every pow base under Emissive and clamp Emissive (see the file header). Returns (changed, ok)."""
    emissive = MEL.get_material_property_input_node(material, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    if emissive is None or isinstance(emissive, unreal.MaterialExpressionClamp):
        return False, True
    ok = True
    powers = []
    collect_powers(material, emissive, powers, [])
    for power in powers:
        inputs = MEL.get_inputs_for_material_expression(material, power)
        base = inputs[0] if inputs else None
        if base is None:
            continue
        x = power.get_editor_property('material_expression_editor_x')
        y = power.get_editor_property('material_expression_editor_y')
        floored = MEL.create_material_expression(material, unreal.MaterialExpressionMax, x - 160, y - 80)
        floored.set_editor_property('const_b', POW_BASE_FLOOR)
        ok = MEL.connect_material_expressions(base, output_name(power, base), floored, 'A') and ok
        ok = MEL.connect_material_expressions(floored, '', power, 'Base') and ok
    x = emissive.get_editor_property('material_expression_editor_x')
    y = emissive.get_editor_property('material_expression_editor_y')
    clamp = MEL.create_material_expression(material, unreal.MaterialExpressionClamp, x + 200, y)
    clamp.set_editor_property('min_default', 0.0)
    clamp.set_editor_property('max_default', EMISSIVE_CAP)
    ok = MEL.connect_material_expressions(emissive, '', clamp, '') and ok
    ok = MEL.connect_material_property(clamp, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR) and ok
    log(f'  emissive guard: pow bases floored={len(powers)} connected={ok}')
    return True, ok


def upgrade_existing_master(name):
    """An earlier run made the copy with raw alpha into DepthFade: insert the dither match in place (the impact
    systems already reference the copy, so it is not deleted and recreated)."""
    material = unreal.load_asset(f'{DEST}/{name}')
    depth_fade = MEL.get_material_property_input_node(material, unreal.MaterialProperty.MP_OPACITY)
    if isinstance(depth_fade, SHADOW_PASS_SWITCH):
        changed, ok = guard_emissive(material)
        if changed:
            MEL.recompile_material(material)
            EAL.save_loaded_asset(material, False)
        log(f'master {name}: up to date (emissive guard added={changed} connected={ok})')
        return material
    inputs = MEL.get_inputs_for_material_expression(material, depth_fade)
    alpha = inputs[0] if inputs else None
    if alpha is None:
        log(f'FAIL master {name}: DepthFade has no opacity input')
        return material
    ok = True
    clamped = alpha
    if not isinstance(alpha, unreal.MaterialExpressionSaturate):
        x = depth_fade.get_editor_property('material_expression_editor_x')
        y = depth_fade.get_editor_property('material_expression_editor_y')
        clamped, ok = dither_match(material, alpha, output_name(depth_fade, alpha), x, y)
        ok = MEL.connect_material_expressions(clamped, '', depth_fade, 'Opacity') and ok
    ok = guard_emissive(material)[1] and ok
    if material.get_editor_property('cast_dynamic_shadow_as_masked'):
        ok = shadow_switch(material, depth_fade, clamped) and ok
    MEL.recompile_material(material)
    log(f'master {name}: dither match + shadow switch in place connected={ok}')
    EAL.save_loaded_asset(material, False)
    return material


def make_translucent_master(source, name):
    if EAL.does_asset_exist(f'{DEST}/{name}'):
        return upgrade_existing_master(name)
    material = fresh_copy(source, name)
    dither = MEL.get_material_property_input_node(material, unreal.MaterialProperty.MP_OPACITY_MASK)
    if dither is None:
        raise RuntimeError(f'{name}: nothing on Opacity Mask')
    inputs = MEL.get_inputs_for_material_expression(material, dither)
    alpha = inputs[0] if inputs else None
    if alpha is None:
        raise RuntimeError(f'{name}: dither node has no alpha input')
    alpha_output = output_name(dither, alpha)
    x = dither.get_editor_property('material_expression_editor_x')
    y = dither.get_editor_property('material_expression_editor_y')
    depth_fade = MEL.create_material_expression(material, unreal.MaterialExpressionDepthFade, x, y)
    distance = MEL.create_material_expression(material, unreal.MaterialExpressionScalarParameter, x - 260, y + 120)
    distance.set_editor_property('parameter_name', 'DepthFadeDistance')
    distance.set_editor_property('default_value', DEPTH_FADE_DISTANCE)
    clamped, ok = dither_match(material, alpha, alpha_output, x, y)
    ok = MEL.connect_material_expressions(clamped, '', depth_fade, 'Opacity') and ok
    ok = MEL.connect_material_expressions(distance, '', depth_fade, 'FadeDistance') and ok
    ok = MEL.connect_material_property(depth_fade, '', unreal.MaterialProperty.MP_OPACITY) and ok
    MEL.delete_material_expression(material, dither)
    ok = guard_emissive(material)[1] and ok
    material.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    is_unlit = material.get_editor_property('shading_model') == unreal.MaterialShadingModel.MSM_UNLIT
    if not is_unlit:
        material.set_editor_property('translucency_lighting_mode', unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_DIRECTIONAL)
        material.set_editor_property('cast_dynamic_shadow_as_masked', True)
        ok = shadow_switch(material, depth_fade, clamped) and ok
    MEL.recompile_material(material)
    left = MEL.get_material_property_input_node(material, unreal.MaterialProperty.MP_OPACITY_MASK)
    log(f'master {name} from {source.split("/")[-1]} alpha={alpha.get_class().get_name()}:{alpha_output!r} '
        f'connected={ok} unlit={is_unlit} mask_left={left is not None} '
        f'tlm={material.get_editor_property("translucency_lighting_mode")}')
    EAL.save_loaded_asset(material, False)
    return material


def make_instance(source, name, expected_parent, new_parent):
    if EAL.does_asset_exist(f'{DEST}/{name}'):
        log(f'instance {name} exists, kept')
        return
    instance = fresh_copy(source, name)
    parent = instance.get_editor_property('parent')
    parent_path = parent.get_path_name().split('.')[0] if parent else None
    if parent_path != expected_parent:
        log(f'WARNING {name}: parent {parent_path} is not {expected_parent}; reparented anyway')
    MEL.set_material_instance_parent(instance, new_parent)
    MEL.update_material_instance(instance)
    log(f'instance {name} from {source.split("/")[-1]} parent={new_parent.get_name()} '
        f'blend={instance.get_base_material().get_editor_property("blend_mode")}')
    EAL.save_loaded_asset(instance, False)


def main():
    if not EAL.does_directory_exist(DEST):
        EAL.make_directory(DEST)
    copies = {}
    for source, name in MASTERS.items():
        try:
            copies[source] = make_translucent_master(source, name)
        except Exception as error:
            log(f'FAIL master {name}: {error}')
    for source, (name, master) in INSTANCES.items():
        if master not in copies:
            log(f'FAIL instance {name}: master copy missing')
            continue
        try:
            make_instance(source, name, master, copies[master])
        except Exception as error:
            log(f'FAIL instance {name}: {error}')
    log(f'RESULT DONE failures={sum(1 for line in results if line.startswith("FAIL"))}')


try:
    main()
finally:
    unreal.SystemLibrary.quit_editor()
