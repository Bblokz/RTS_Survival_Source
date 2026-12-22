"""Builds the translucent materials the bomb impacts use in place of the dithered (masked + DitherTemporalAA) ones.

Run in a headless editor (no RHI needed; shaders compile on first use):
  UnrealEditor-Cmd.exe RTS_Survival.uproject -nullrhi -unattended -ExecutePythonScript=<this file>
Then point the systems at them: RTS.ImpactVfx.SwapMaterials Source/Tools/ImpactVfx/bomb_translucent_swap.json

WHY NOT DUPLICATE THE MASKED MASTER: every root pin has a hidden UseConstant flag. On the masked masters it is set on
Opacity (the pin was never wired), MaterialEditingLibrary.connect_material_property does not clear it, and
FScalarMaterialInput::CompileWithDefault then returns the constant (1) and ignores the wire. The copy draws solid black
quads whatever is connected to Opacity. A new material has the flags cleared, so the node graph is copied into one.

Opacity = DepthFade(saturate(alpha * 1.2 - 0.1)): the mean coverage of the dither that used to get that alpha (derived in
make_arty_translucent_materials.py), so thin smoke stays as thin as it was (sparks keep the raw alpha). The source masters are shared with many other explosions
and are not touched. Existing copies are kept; delete one to have it rebuilt.

ALSO USED BY the aircraft crash effects (NS_AircraftCrash_*): they draw these materials, and
Tools/AircraftCrashVfx/make_crash_effects.py imports make_master. Keep the asset paths and that function's signature.

LIGHTING: the lit copies use Surface ForwardShading. The default (Volumetric NonDirectional) turned the grey smoke black
from the game camera and Surface TranslucencyVolume left it much darker; forward shading matches the masked original.
"""
import os

import unreal

DEST = '/Game/RTS_Survival/ImpactSfxVfx/BombImpact/Materials'
ALL = '/Game/RTS_Survival/SpecialEffects/AllExplosions/Materials'
ARMY = '/Game/RTS_Survival/SpecialEffects/ArmyVFX/Materials'
DEPTH_FADE_DISTANCE = 60.0
DITHER_MATCH_SCALE = 1.2
DITHER_MATCH_OFFSET = -0.1
# Sparks are very bright at a very low alpha: the dither match would cut them away completely.
RAW_ALPHA = {'M_Bomb_Glow'}

# source master -> copy name
MASTERS = {
    f'{ALL}/M_RTS_Explosion_1': 'M_Bomb_Explosion',
    f'{ALL}/M_Smoke_1': 'M_Bomb_Smoke',
    f'{ALL}/M_Smoke_Wisp_2': 'M_Bomb_SmokeWisp',
    f'{ALL}/M_RTS_Glow_3': 'M_Bomb_Glow',
    '/Game/RTS_Survival/SpecialEffects/AA_OptimExplosions/Materials/M_RTS_Impact_3': 'M_Bomb_Impact',
}
# source instance -> (copy name, new parent). ArmyVFX M_Explosion_1 has the same graph as M_RTS_Explosion_1.
INSTANCES = {
    f'{ARMY}/MI_Explosion_1': ('MI_Bomb_Explosion_1', 'M_Bomb_Explosion'),
    f'{ALL}/MI_Explosion_10': ('MI_Bomb_Explosion_10', 'M_Bomb_Explosion'),
    f'{ALL}/MI_Glow_3': ('MI_Bomb_Glow_3', 'M_Bomb_Glow'),
}
USAGES = ('used_with_niagara_sprites', 'used_with_particle_sprites', 'used_with_beam_trails')

MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
MP = unreal.MaterialProperty
failures = []


def log(text, is_failure=False):
    if is_failure:
        failures.append(text)
    unreal.log(f'RTS_BOMB_TRANSLUCENT {"FAIL " if is_failure else ""}{text}')


def output_name(consumer, producer):
    return MEL.get_input_node_output_name_for_material_expression(consumer, producer) or ''


def connect(producer, producer_output, consumer, input_name):
    # Function call inputs are listed as "Name (S)" but are connected as "Name".
    for name in (input_name, input_name.rsplit(' (', 1)[0]):
        if MEL.connect_material_expressions(producer, producer_output, consumer, name):
            return
    log(f'cannot connect {producer.get_name()}:{producer_output!r} -> {consumer.get_name()}:{input_name!r}', True)


def copy_node(source, target, node, copies):
    """Copies a node and everything it reads into target; a node read twice is copied once."""
    if node in copies:
        return copies[node]
    copy = MEL.duplicate_material_expression(target, None, node)
    copies[node] = copy
    names = MEL.get_material_expression_input_names(node)
    inputs = MEL.get_inputs_for_material_expression(source, node)
    if len(names) != len(inputs):
        log(f'{node.get_name()}: {len(names)} input names for {len(inputs)} inputs', True)
    for name, producer in zip(names, inputs):
        if producer is not None:
            connect(copy_node(source, target, producer, copies), output_name(node, producer), copy, str(name))
    return copy


def root_output(source, prop):
    return MEL.get_material_property_input_node_output_name(source, prop) or ''


def match_dither_coverage(target, alpha, alpha_output):
    scale = MEL.create_material_expression(target, unreal.MaterialExpressionMultiply, -620, 400)
    scale.set_editor_property('const_b', DITHER_MATCH_SCALE)
    offset = MEL.create_material_expression(target, unreal.MaterialExpressionAdd, -480, 400)
    offset.set_editor_property('const_b', DITHER_MATCH_OFFSET)
    saturate = MEL.create_material_expression(target, unreal.MaterialExpressionSaturate, -340, 400)
    connect(alpha, alpha_output, scale, 'A')
    connect(scale, '', offset, 'A')
    connect(offset, '', saturate, '')
    return saturate


def make_master(source_path, name):
    source = unreal.load_asset(source_path)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    target = tools.create_asset(name, DEST, unreal.Material, unreal.MaterialFactoryNew())
    for setting in ('shading_model', 'two_sided', *USAGES):
        target.set_editor_property(setting, source.get_editor_property(setting))
    copies = {}
    for prop in (MP.MP_BASE_COLOR, MP.MP_EMISSIVE_COLOR, MP.MP_NORMAL):
        node = MEL.get_material_property_input_node(source, prop)
        if node is None:
            continue
        if not MEL.connect_material_property(copy_node(source, target, node, copies), root_output(source, prop), prop):
            log(f'{name}: {prop} not connected', True)
    dither = MEL.get_material_property_input_node(source, MP.MP_OPACITY_MASK)
    alpha = MEL.get_inputs_for_material_expression(source, dither)[0]
    fade = MEL.create_material_expression(target, unreal.MaterialExpressionDepthFade, -200, 400)
    fade.set_editor_property('fade_distance_default', DEPTH_FADE_DISTANCE)
    alpha_copy, alpha_output = copy_node(source, target, alpha, copies), output_name(dither, alpha)
    if name not in RAW_ALPHA:
        alpha_copy, alpha_output = match_dither_coverage(target, alpha_copy, alpha_output), ''
    connect(alpha_copy, alpha_output, fade, 'Opacity')
    if not MEL.connect_material_property(fade, '', MP.MP_OPACITY):
        log(f'{name}: opacity not connected', True)
    target.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    if source.get_editor_property('shading_model') != unreal.MaterialShadingModel.MSM_UNLIT:
        target.set_editor_property('translucency_lighting_mode',
                                   unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    MEL.recompile_material(target)
    EAL.save_loaded_asset(target, False)
    log(f'master {name}: {len(copies)} nodes copied from {source_path}')


def make_instance(source_path, name, parent):
    instance = EAL.duplicate_asset(source_path, f'{DEST}/{name}')
    MEL.set_material_instance_parent(instance, unreal.load_asset(f'{DEST}/{parent}'))
    MEL.update_material_instance(instance)
    EAL.save_loaded_asset(instance, False)
    log(f'instance {name} under {parent}')


def check_master(name):
    """The root pins are not readable from Python, so read them from the text export: no wired pin may be constant."""
    path = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), f'{name}.t3d')
    task = unreal.AssetExportTask()
    task.object = unreal.load_asset(f'{DEST}/{name}')
    task.filename = path
    task.automated = True
    task.prompt = False
    task.replace_identical = True
    task.exporter = unreal.ObjectExporterT3D()
    unreal.Exporter.run_asset_export_task(task)
    with open(path, encoding='utf-8-sig', errors='replace') as handle:
        text = handle.read()
    os.remove(path)
    stuck = [line.strip()[:60] for line in text.splitlines() if 'UseConstant=True' in line and 'Expression=' in line]
    has_opacity = any(line.strip().startswith('Opacity=(Expression=') for line in text.splitlines())
    is_translucent = 'BlendMode=BLEND_Translucent' in text
    is_lit_right = 'ShadingModel=MSM_Unlit' in text or 'TranslucencyLightingMode=TLM_SurfacePerPixelLighting' in text
    is_clean = not stuck and has_opacity and is_translucent and is_lit_right and 'Dither' not in text
    log(f'check {name}: opacity_wired={has_opacity} translucent={is_translucent} stuck={stuck} '
        f'lighting_ok={is_lit_right} dither={"Dither" in text}',
        not is_clean)


def main():
    for source, name in MASTERS.items():
        if not EAL.does_asset_exist(f'{DEST}/{name}'):
            make_master(source, name)
        check_master(name)
    for source, (name, parent) in INSTANCES.items():
        if not EAL.does_asset_exist(f'{DEST}/{name}'):
            make_instance(source, name, parent)
    log(f'RESULT DONE failures={len(failures)}')


if __name__ == '__main__':
    try:
        main()
    finally:
        unreal.SystemLibrary.quit_editor()
