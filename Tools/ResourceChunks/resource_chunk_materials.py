"""Masked chunk materials for the resource depletion chunks (run inside the editor's Python, 2026-12-04).

    exec(open('D:/UE5Projects/RTS_Survival/Source/Tools/ResourceChunks/resource_chunk_materials.py', encoding='utf-8').read())
    families = make_resource_materials(uv_channel=2, families=['Crystal', 'MetalScrap'])
    make_resource_materials(uv_channel=1, families=['OreMetal'])

Uses the bunker pipeline's masked masters (`<Master>_WallChunks_UV<n>`, WallChunks/bunker_chunks_ue.py) for the four
resource masters. The crystal chunk master also gets `WallChunkEmissiveAdd` (added to its emissive) so cut radixite
glows. Per family it makes:
  - `<slot MI>_Chunks`: masked copy of each slot material, shown once the first chunk broke (and on the debris);
  - `MI_<Family>_FractureIntact`: opaque child of the family's main slot material for the cut-face slot while intact
    (those faces are inside the solid then, never seen; a distinct material lets the slot map on its own);
  - `MI_<Family>_Fracture`: masked cut-face material shown after the first break (glowing core / bright raw metal).
"""
import unreal

exec(open('D:/UE5Projects/RTS_Survival/Source/Tools/WallChunks/bunker_chunks_ue.py', encoding='utf-8').read())

CRYSTALS = '/Game/RTS_Survival/Blueprints/Resources/Crystals'
ORE = '/Game/RTS_Survival/Blueprints/Resources/Metal/OreMountains'
SCRAP = '/Game/RTS_Survival/Blueprints/Resources/Metal/Meshes'

# family: (folder for the instances, slot materials to mask, main slot material, two sided, fracture look)
FAMILIES = {
    'Crystal': (f'{CRYSTALS}/Chunks', [f'{CRYSTALS}/Textures/MI_Crystal1', f'{CRYSTALS}/Textures/MI_Crystals1',
                                       f'{CRYSTALS}/Textures/MI_Crystals2'],
                f'{CRYSTALS}/Textures/MI_Crystal1', False,
                {'tint': (1.25, 0.6, 0.45), 'rough': -0.2, 'emissive': (0.45, 0.07, 0.02)}),
    'OreMetal': (f'{ORE}/Meshes/Chunks', [f'{ORE}/Materials/MI_OreMetal_{n}' for n in
                                          ('Blutbarren', 'Gelbguss', 'Glaskopf', 'Katzengold')],
                 f'{ORE}/Materials/MI_OreMetal_Blutbarren', False, {'tint': (1.7, 1.6, 1.45), 'rough': -0.35}),
    'MetalScrap': (f'{SCRAP}/Chunks', [f'{SCRAP}/Materials/MI_MetalResource_Barrels',
                                       f'{SCRAP}/Materials/MI_MetalResource_Rails',
                                       f'{SCRAP}/Materials/M_RTS_MetalResource',
                                       '/Game/RTS_Survival/Meshes/Debris/ScorchedCity/Materials/M_ScorchAtlas'],
                   f'{SCRAP}/Materials/M_RTS_MetalResource', True, {'tint': (1.7, 1.6, 1.45), 'rough': -0.35}),
}


def add_emissive_boost(master):
    """WallChunkEmissiveAdd on the crystal chunk master's emissive (default black = unchanged look)."""
    if 'WallChunkEmissiveAdd' in [str(n) for n in MEL.get_vector_parameter_names(master)]:
        return
    emissive = MEL.get_material_property_input_node(master, PROP.MP_EMISSIVE_COLOR)
    boost = MEL.create_material_expression(master, unreal.MaterialExpressionVectorParameter, 200, -800)
    boost.set_editor_property('parameter_name', 'WallChunkEmissiveAdd')
    boost.set_editor_property('default_value', unreal.LinearColor(0, 0, 0, 1))
    mask = MEL.create_material_expression(master, unreal.MaterialExpressionComponentMask, 350, -800)
    for channel in 'rgba':
        mask.set_editor_property(channel, channel != 'a')
    MEL.connect_material_expressions(boost, '', mask, '')
    if emissive is None:
        MEL.connect_material_property(mask, '', PROP.MP_EMISSIVE_COLOR)
    else:
        summed = MEL.create_material_expression(master, unreal.MaterialExpressionAdd, 550, -700)
        MEL.connect_material_expressions(emissive, '', summed, 'A')
        MEL.connect_material_expressions(mask, '', summed, 'B')
        MEL.connect_material_property(summed, '', PROP.MP_EMISSIVE_COLOR)
    MEL.recompile_material(master)
    EAL.save_loaded_asset(master, False)


def _asset_name(path):
    return path.rsplit('/', 1)[-1]


def make_resource_materials(uv_channel=2, families=None):
    """families: names to (re)make, default all. The ore mounds carry their chunk ids in UV1 (2026-12-04)."""
    result = {}
    for family, (folder, slots, main, two_sided, look) in FAMILIES.items():
        if families and family not in families:
            continue
        EAL.make_directory(folder)
        masked = {}
        for slot in slots:
            masked[slot] = make_chunk_instance(slot, folder, uv_channel, _asset_name(slot) + '_Chunks',
                                               two_sided=two_sided).get_path_name().split('.')[0]
        fracture = make_chunk_instance(main, folder, uv_channel, f'MI_{family}_Fracture', two_sided=two_sided)
        MEL.set_material_instance_vector_parameter_value(fracture, 'WallChunkTint', unreal.LinearColor(*look['tint'], 1))
        MEL.set_material_instance_scalar_parameter_value(fracture, 'WallChunkRoughnessAdd', look['rough'])
        if 'emissive' in look:
            add_emissive_boost(fracture.get_base_material())
            MEL.set_material_instance_vector_parameter_value(fracture, 'WallChunkEmissiveAdd',
                                                             unreal.LinearColor(*look['emissive'], 1))
        MEL.update_material_instance(fracture)
        EAL.save_loaded_asset(fracture, False)
        intact_path = f'{folder}/MI_{family}_FractureIntact'
        intact = unreal.load_asset(intact_path) if EAL.does_asset_exist(intact_path) else \
            unreal.AssetToolsHelpers.get_asset_tools().create_asset(
                f'MI_{family}_FractureIntact', folder, unreal.MaterialInstanceConstant,
                unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(intact, unreal.load_asset(main))
        EAL.save_loaded_asset(intact, False)
        result[family] = {'masked': masked, 'fracture': fracture.get_path_name().split('.')[0],
                          'fracture_intact': intact_path}
        print('RESOURCE_MATERIALS', family, result[family], 'mask PS', check_mask_live(fracture.get_base_material()))
    return result
