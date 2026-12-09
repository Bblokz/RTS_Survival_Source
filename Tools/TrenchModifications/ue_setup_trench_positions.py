"""Sets up the assets of the trench positions (ARTSTrenchModification: MG 42, Panzerschreck, mortar, observation post,
DShK), the positions a player or an AI sets onto a piece of his field trench.

  material   Materials/M_TrenchPosition_Steel            painted steel of the posts, cradles and base plates
  meshes     Meshes/SM_TrenchPosition_*                  the five stands (blender_generate_trench_positions.py):
                                                         slots SovTrench_Wood -> the Soviet trench's log atlas,
                                                         TrenchPosition_Steel -> the steel; no collision, the trench
                                                         piece under them blocks and takes the clicks
  icons      UI/T_Ger_Bxp_Trench*, T_Rus_Bxp_TrenchDShK, the five option pictures (blender_trench_position_icons.py +
             SB_OptionImage_*, T_TrenchOperator_*        trench_position_icons_finish.py) as UI textures with a slate
                                                         brush each, and the five operator icons as UI textures
  rows       DT_TrainingOptions Train_BTX_GerTrench*     icon, title, tooltip and description of the four German
                                                         options
  layout     DA_TrainingLayout                           both German factions' HQ: Barriers = trench, wire, hedgehogs
                                                         and the four positions; what else stood in Barriers (the
                                                         Breakthrough bunkers) moves to a tab of its own, "Bunkers"

Every step is idempotent; the four rows are written again on every run. The data table is only saved when every
other row survives the JSON round trip.
Run: UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<this file>" -unattended -NullRHI
Steps: all of them, or the comma list in the environment variable TRENCH_POSITION_STEPS (icons,rows,report for
new pictures; run_trench_position_icons_ue.ps1 sets it). A save that fails is tried again for a few minutes: another
process may hold the file (error 32). The log ends with TRENCH_POSITION_SETUP DONE, or with FAILED and the assets
that did not save.
"""
import json
import os
import time

import unreal

BLENDER_EXPORTS = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/GerDefenses/TrenchPositions/Exports'
ROOT = '/Game/RTS_Survival/Blueprints/Environment/Trenches/TrenchPositions'
MESH_DIR = ROOT + '/Meshes'
MATERIAL_DIR = ROOT + '/Materials'
UI_DIR = ROOT + '/UI'
STEEL_MATERIAL_NAME = 'M_TrenchPosition_Steel'
STEEL_MATERIAL = MATERIAL_DIR + '/' + STEEL_MATERIAL_NAME
WOOD_MATERIAL = '/Game/RTS_Survival/Blueprints/Environment/Trenches/SovFieldTrench/Materials/M_SovFieldTrench_Wood'
MATERIALS = {'SovTrench_Wood': WOOD_MATERIAL, 'TrenchPosition_Steel': STEEL_MATERIAL}
MESHES = ['SM_TrenchPosition_GunPost', 'SM_TrenchPosition_GunPost_Sov', 'SM_TrenchPosition_Step',
          'SM_TrenchPosition_MortarBed', 'SM_TrenchPosition_ScissorScope']
# Dark field grey paint, worn dull.
STEEL_COLOR = (0.085, 0.095, 0.08)
STEEL_METALLIC = 0.35
STEEL_ROUGHNESS = 0.58

TABLE_PATH = '/Game/RTS_Survival/Blueprints/GameUI/TrainingUI/DT_TrainingOptions'
LAYOUT_ASSET_PATH = '/Game/RTS_Survival/Blueprints/GameUI/TrainingUI/DA_TrainingLayout.DA_TrainingLayout'
BXP_ICON_DIR = '/Game/RTS_Survival/Textures/GameUI/UnitIcons/Ger/BuildingExpansions'
ICON_PNG_ROOT = 'D:/UE_Assets/Icons/TrainingUI'
# Texture settings are copied from a building expansion picture of the same make (256 px, placard badges).
ICON_SETTINGS_SOURCE = BXP_ICON_DIR + '/T_Ger_Bxp_PitTwinMG42'
ICON_SETTINGS = ('compression_settings', 'lod_group', 'mip_gen_settings', 'srgb', 'never_stream')
# The image size of the other option brushes in the menu (the pits', the wire's).
BRUSH_IMAGE_SIZE = 124.0
# Position -> (texture, slate brush), both in UI_DIR. The PNG lies in Expansions/<Ger or Rus>.
ICONS = {
    'MG42': ('T_Ger_Bxp_TrenchMG42', 'SB_OptionImage_GerTrenchMG42'),
    'Panzerschreck': ('T_Ger_Bxp_TrenchPanzerschreck', 'SB_OptionImage_GerTrenchPanzerschreck'),
    'Mortar': ('T_Ger_Bxp_TrenchMortar', 'SB_OptionImage_GerTrenchMortar'),
    'Observation': ('T_Ger_Bxp_TrenchObservation', 'SB_OptionImage_GerTrenchObservation'),
    # No menu row: the Soviet AI sets it.
    'DShK': ('T_Rus_Bxp_TrenchDShK', 'SB_OptionImage_RusTrenchDShK'),
}
# The icon above the vacant spot behind a position (FTrenchModificationDefinition::OperatorIconPath): the weapon
# alone, with alpha. UI_DIR/T_TrenchOperator_<position>, from TrenchOperator/T_TrenchOperator_<position>.png.
OPERATOR_ICONS = ['MG42', 'Panzerschreck', 'Mortar', 'Observation', 'DShK']
SAVE_ATTEMPTS = 20
SAVE_RETRY_SECONDS = 15.0
FAILED_SAVES = []
TEXT_NAMESPACE = 'TrenchPositions'
# Short and to the point: what it does, who crews it, how it is set.
HOW_TO_MAN = ' Crewed by the soldier in the trench spot behind it.'
HOW_TO_SET = ' Click a dug piece of your trench: it faces the side your cursor is on. One per piece.'
# Brush: the slate brush asset of the option's icon (the icons step makes them).
ROWS = [
    {'Row': 'Train_BTX_GerTrenchMG42', 'Name': 'Trench MG 42',
     'Brush': UI_DIR + '/' + ICONS['MG42'][1],
     'Description': '<Text_Weapon>MG 42</> on a post. <Text_Accent>Cuts down infantry</>, turns all the way round.'
                    + HOW_TO_MAN + HOW_TO_SET},
    {'Row': 'Train_BTX_GerTrenchPanzerschreck', 'Name': 'Trench Panzerschreck',
     'Brush': UI_DIR + '/' + ICONS['Panzerschreck'][1],
     'Description': '<Text_Weapon>Panzerschreck</> on a firing step. <Text_Accent>Kills tanks at short range</>.'
                    + HOW_TO_MAN + HOW_TO_SET},
    {'Row': 'Train_BTX_GerTrenchMortar', 'Name': 'Trench Mortar',
     'Brush': UI_DIR + '/' + ICONS['Mortar'][1],
     'Description': '<Text_Weapon>8 cm mortar</>. <Text_Accent>Lobs HE over cover</> at infantry and guns.'
                    + HOW_TO_MAN + HOW_TO_SET},
    {'Row': 'Train_BTX_GerTrenchObservation', 'Name': 'Observation Post',
     'Brush': UI_DIR + '/' + ICONS['Observation'][1],
     'Description': 'Scissor binoculars, unarmed. <Text_Accent>Sees far past the trench</> while a soldier holds '
                    'the spot behind it.' + HOW_TO_SET},
]
BARRIERS_NAME = 'Barriers'
BUNKERS_NAME = 'Bunkers'
SLOTS_PER_SUB_SECTION = 9
MAX_SUB_SECTIONS = 5

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary

try:
    STEPS
except NameError:
    STEPS = ['material', 'meshes', 'icons', 'rows', 'layout', 'report']
    if os.environ.get('TRENCH_POSITION_STEPS'):
        STEPS = [step.strip() for step in os.environ['TRENCH_POSITION_STEPS'].split(',') if step.strip()]


def log(message):
    unreal.log('TRENCH_POSITION_SETUP ' + message)


def save(asset):
    """Saves and says whether it worked. A file another process holds (error 32) is tried again for a while."""
    for attempt in range(SAVE_ATTEMPTS):
        if eal.save_loaded_asset(asset, False):
            return True
        log('save of {} failed, attempt {} of {}'.format(asset.get_path_name(), attempt + 1, SAVE_ATTEMPTS))
        time.sleep(SAVE_RETRY_SECONDS)
    FAILED_SAVES.append(asset.get_path_name())
    unreal.log_error('TRENCH_POSITION_SETUP could not save ' + asset.get_path_name())
    return False


# ---------------------------------------------------------------------------------------------------------- material

def make_material():
    if eal.does_asset_exist(STEEL_MATERIAL):
        material = unreal.load_asset(STEEL_MATERIAL)
        mel.delete_all_material_expressions(material)
    else:
        material = asset_tools.create_asset(STEEL_MATERIAL_NAME, MATERIAL_DIR, unreal.Material,
                                            unreal.MaterialFactoryNew())
    color = mel.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -450, -100)
    color.set_editor_property('parameter_name', 'Paint')
    color.set_editor_property('default_value', unreal.LinearColor(STEEL_COLOR[0], STEEL_COLOR[1], STEEL_COLOR[2], 1.0))
    metallic = mel.create_material_expression(material, unreal.MaterialExpressionConstant, -250, 80)
    metallic.set_editor_property('r', STEEL_METALLIC)
    roughness = mel.create_material_expression(material, unreal.MaterialExpressionConstant, -250, 180)
    roughness.set_editor_property('r', STEEL_ROUGHNESS)
    mel.connect_material_property(color, '', unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(metallic, '', unreal.MaterialProperty.MP_METALLIC)
    mel.connect_material_property(roughness, '', unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(material)
    log('material {} saved={}'.format(STEEL_MATERIAL, eal.save_loaded_asset(material, False)))


# ------------------------------------------------------------------------------------------------------------ meshes

def _static_options():
    options = unreal.FbxImportUI()
    options.automated_import_should_detect_type = False
    options.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    options.import_mesh = True
    options.import_as_skeletal = False
    options.import_materials = False
    options.import_textures = False
    data = options.static_mesh_import_data
    data.set_editor_property('combine_meshes', True)
    data.set_editor_property('auto_generate_collision', False)
    data.set_editor_property('generate_lightmap_u_vs', False)
    data.set_editor_property('normal_import_method', unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    return options


def import_meshes():
    for name in MESHES:
        task = unreal.AssetImportTask()
        task.filename = '{}/{}.fbx'.format(BLENDER_EXPORTS, name)
        task.destination_path = MESH_DIR
        task.destination_name = name
        task.automated = True
        task.replace_existing = True
        task.save = False
        task.options = _static_options()
        asset_tools.import_asset_tasks([task])
        mesh = unreal.load_asset('{}/{}'.format(MESH_DIR, name))
        if mesh is None:
            raise RuntimeError('Import produced nothing for ' + name)
        for index, slot in enumerate(mesh.static_materials):
            target = MATERIALS.get(str(slot.material_slot_name))
            if target is None:
                raise RuntimeError('{}: unknown material slot {}'.format(name, slot.material_slot_name))
            mesh.set_material(index, unreal.load_asset(target))
        mesh.set_editor_property('lod_group', 'SmallProp')
        unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).set_nanite_settings(
            mesh, unreal.MeshNaniteSettings(enabled=False), apply_changes=True)
        log('mesh {} tris={} saved={}'.format(name, mesh.get_num_triangles(0), eal.save_loaded_asset(mesh, False)))


# ------------------------------------------------------------------------------------------------------------- icons

def import_texture(png_path, texture_name):
    task = unreal.AssetImportTask()
    task.filename = png_path
    task.destination_path = UI_DIR
    task.destination_name = texture_name
    task.automated = True
    task.replace_existing = True
    task.save = False
    asset_tools.import_asset_tasks([task])
    texture = unreal.load_asset('{}/{}'.format(UI_DIR, texture_name))
    if texture is None:
        raise RuntimeError('Import produced nothing for ' + texture_name)
    return texture


def import_icon(texture_name):
    faction = texture_name.split('_')[1]
    texture = import_texture('{}/Expansions/{}/{}.png'.format(ICON_PNG_ROOT, faction, texture_name), texture_name)
    settings_source = unreal.load_asset(ICON_SETTINGS_SOURCE)
    for setting in ICON_SETTINGS:
        texture.set_editor_property(setting, settings_source.get_editor_property(setting))
    log('icon {} {}x{} saved={}'.format(texture_name, texture.blueprint_get_size_x(), texture.blueprint_get_size_y(),
                                        save(texture)))
    return texture


def import_operator_icon(position):
    texture_name = 'T_TrenchOperator_' + position
    texture = import_texture('{}/TrenchOperator/{}.png'.format(ICON_PNG_ROOT, texture_name), texture_name)
    # A small sprite with alpha: uncompressed, no mips, never streamed.
    texture.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    texture.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
    texture.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    texture.set_editor_property('srgb', True)
    texture.set_editor_property('never_stream', True)
    log('operator icon {}.{} {}x{} saved={}'.format(texture.get_path_name().rsplit('.', 1)[0], texture_name,
                                                    texture.blueprint_get_size_x(), texture.blueprint_get_size_y(),
                                                    save(texture)))


def point_brush_at(brush_name, texture):
    brush_path = '{}/{}'.format(UI_DIR, brush_name)
    if eal.does_asset_exist(brush_path):
        brush_asset = unreal.load_asset(brush_path)
    else:
        brush_asset = asset_tools.create_asset(brush_name, UI_DIR, unreal.SlateBrushAsset, None)
    # The struct is taken from the brush asset itself: in a live editor a struct read off another asset aliases it.
    brush = brush_asset.get_editor_property('brush')
    brush.set_editor_property('resource_object', texture)
    image_size = unreal.DeprecateSlateVector2D()
    image_size.set_editor_property('x', BRUSH_IMAGE_SIZE)
    image_size.set_editor_property('y', BRUSH_IMAGE_SIZE)
    brush.set_editor_property('image_size', image_size)
    brush_asset.set_editor_property('brush', brush)
    log('brush {} saved={}'.format(brush_path, save(brush_asset)))


def import_icons():
    for texture_name, brush_name in ICONS.values():
        point_brush_at(brush_name, import_icon(texture_name))
    for position in OPERATOR_ICONS:
        import_operator_icon(position)


# -------------------------------------------------------------------------------------------------------------- rows

def make_text(key, value):
    escaped = value.replace('\\', '\\\\').replace('"', '\\"')
    return 'NSLOCTEXT("{}", "{}", "{}")'.format(TEXT_NAMESPACE, key, escaped)


def make_row(row):
    row_key = row['Row']
    brush_path = row['Brush']
    if not isinstance(unreal.load_asset(brush_path), unreal.SlateBrushAsset):
        raise RuntimeError('{}: {} is not a slate brush asset'.format(row_key, brush_path))
    image = "/Script/Engine.SlateBrushAsset'{}.{}'".format(brush_path, brush_path.split('/')[-1])
    return {
        'Name': row_key,
        'ImageBrush': image,
        'Description': make_text(row_key + '_Description', row['Description']),
        'Tooltip': make_text(row_key + '_Tooltip', row['Name']),
        'Title': make_text(row_key + '_Title', '<Text_Title>{}</>'.format(row['Name'])),
    }


def add_rows():
    table = unreal.load_asset(TABLE_PATH)
    own_names = [row['Row'] for row in ROWS]
    all_rows = json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(table))
    original_rows = [row for row in all_rows if row['Name'] not in own_names]
    new_rows = [make_row(row) for row in ROWS]
    unreal.DataTableFunctionLibrary.fill_data_table_from_json_string(table, json.dumps(original_rows + new_rows))
    round_trip_rows = json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(table))
    round_trip_by_name = {row['Name']: row for row in round_trip_rows}
    changed = [row['Name'] for row in original_rows if round_trip_by_name.get(row['Name']) != row]
    missing = [row['Name'] for row in new_rows if row['Name'] not in round_trip_by_name]
    if changed or missing:
        unreal.log_error('TRENCH_POSITION_SETUP table not saved; changed rows {} missing rows {}'.format(
            changed, missing))
        return
    for row in new_rows:
        log('row {} -> {}'.format(row['Name'], round_trip_by_name[row['Name']]['ImageBrush']))
    log('table saved={} rows={}'.format(save(table), len(round_trip_rows)))


# ------------------------------------------------------------------------------------------------------------ layout

def describe(layout_slot):
    unit_type = layout_slot.get_editor_property('unit_type')
    if unit_type == unreal.AllUnitType.UN_TYPE_NONE:
        return '-'
    if unit_type == unreal.AllUnitType.UN_TYPE_BUILDING_EXPANSION:
        return str(layout_slot.get_editor_property('field_defense_type')).split('.')[-1].split(':')[0]
    return str(unit_type)


def is_empty(layout_slot):
    return layout_slot.get_editor_property('unit_type') == unreal.AllUnitType.UN_TYPE_NONE


def field_defense_of(layout_slot):
    if layout_slot.get_editor_property('unit_type') != unreal.AllUnitType.UN_TYPE_BUILDING_EXPANSION:
        return None
    return layout_slot.get_editor_property('field_defense_type')


def make_slot(expansion_type):
    layout_slot = unreal.TrainingLayoutSlot()
    layout_slot.set_editor_property('unit_type', unreal.AllUnitType.UN_TYPE_BUILDING_EXPANSION)
    layout_slot.set_editor_property('field_defense_type', expansion_type)
    return layout_slot


def padded(slots):
    if len(slots) > SLOTS_PER_SUB_SECTION:
        raise RuntimeError('More than nine slots in one tab: {}'.format([describe(s) for s in slots]))
    return list(slots) + [unreal.TrainingLayoutSlot() for _ in range(SLOTS_PER_SUB_SECTION - len(slots))]


def name_of(sub_section):
    return str(sub_section.get_editor_property('display_name'))


def update_headquarters(sub_sections, barrier_types, position_types):
    """Returns the HQ's new sub sections, or None when Barriers already holds the four positions."""
    barriers_index = next((i for i, s in enumerate(sub_sections) if name_of(s) == BARRIERS_NAME), -1)
    if barriers_index < 0:
        return None
    filled = [s for s in sub_sections[barriers_index].get_editor_property('slots') if not is_empty(s)]
    if all(any(field_defense_of(s) == position for s in filled) for position in position_types):
        return None
    barriers = [s for s in filled if field_defense_of(s) in barrier_types]
    moved = [s for s in filled if field_defense_of(s) not in barrier_types
             and field_defense_of(s) not in position_types]
    barriers += [make_slot(position) for position in position_types]
    new_sub_sections = list(sub_sections)
    new_barriers = new_sub_sections[barriers_index]
    new_barriers.set_editor_property('slots', padded(barriers))
    new_sub_sections[barriers_index] = new_barriers
    if not moved:
        return new_sub_sections
    bunkers_index = next((i for i, s in enumerate(new_sub_sections) if name_of(s) == BUNKERS_NAME), -1)
    if bunkers_index < 0:
        if len(new_sub_sections) >= MAX_SUB_SECTIONS:
            raise RuntimeError('No room for a Bunkers tab')
        bunkers = unreal.TrainingLayoutSubSection()
        bunkers.set_editor_property('display_name', unreal.Text(BUNKERS_NAME))
        bunkers.set_editor_property('slots', padded(moved))
        new_sub_sections.append(bunkers)
        return new_sub_sections
    bunkers = new_sub_sections[bunkers_index]
    kept = [s for s in bunkers.get_editor_property('slots') if not is_empty(s)]
    bunkers.set_editor_property('slots', padded(kept + moved))
    new_sub_sections[bunkers_index] = bunkers
    return new_sub_sections


def update_layout():
    bxp = unreal.BuildingExpansionType
    barrier_types = [bxp.BTX_GER_FIELD_TRENCH, bxp.BTX_GER_BARBED_WIRE_LINE, bxp.BTX_GER_HEDGEHOG_LINE]
    position_types = [bxp.BTX_GER_TRENCH_MG42, bxp.BTX_GER_TRENCH_PANZERSCHRECK, bxp.BTX_GER_TRENCH_MORTAR,
                      bxp.BTX_GER_TRENCH_OBSERVATION]
    hq = unreal.NomadicSubtype.NOMADIC_GER_HQ
    layout_asset = unreal.load_asset(LAYOUT_ASSET_PATH)
    faction_layouts = layout_asset.get_editor_property('faction_layouts')
    changed = False
    for faction in list(faction_layouts.keys()):
        faction_layout = faction_layouts[faction]
        buildings = faction_layout.get_editor_property('buildings')
        if hq not in buildings:
            continue
        building = buildings[hq]
        sub_sections = list(building.get_editor_property('sub_sections'))
        new_sub_sections = update_headquarters(sub_sections, barrier_types, position_types)
        if new_sub_sections is None:
            log('{}: HQ left alone ({})'.format(faction, [name_of(s) for s in sub_sections]))
            continue
        building.set_editor_property('sub_sections', new_sub_sections)
        buildings[hq] = building
        faction_layout.set_editor_property('buildings', buildings)
        faction_layouts[faction] = faction_layout
        changed = True
    if not changed:
        log('layout: nothing to change')
        return
    layout_asset.modify()
    layout_asset.set_editor_property('faction_layouts', faction_layouts)
    if not eal.save_loaded_asset(layout_asset, False):
        raise RuntimeError('Could not save DA_TrainingLayout')
    log('layout saved')


# ------------------------------------------------------------------------------------------------------------ report

def report():
    for name in MESHES:
        mesh = unreal.load_asset('{}/{}'.format(MESH_DIR, name))
        if mesh is None:
            unreal.log_error('TRENCH_POSITION_SETUP missing mesh ' + name)
            continue
        slots = [(str(s.material_slot_name), s.material_interface.get_name() if s.material_interface else None)
                 for s in mesh.static_materials]
        bounds = mesh.get_bounding_box()
        log('report mesh {} tris={} min=({:.1f},{:.1f},{:.1f}) max=({:.1f},{:.1f},{:.1f}) {}'.format(
            name, mesh.get_num_triangles(0), bounds.min.x, bounds.min.y, bounds.min.z, bounds.max.x, bounds.max.y,
            bounds.max.z, slots))
    for texture_name, brush_name in ICONS.values():
        brush_asset = unreal.load_asset('{}/{}'.format(UI_DIR, brush_name))
        resource = brush_asset.get_editor_property('brush').get_editor_property('resource_object') if brush_asset \
            else None
        log('report brush {} -> {}'.format(brush_name, resource.get_path_name() if resource else 'MISSING'))
    for position in OPERATOR_ICONS:
        texture = unreal.load_asset('{}/T_TrenchOperator_{}'.format(UI_DIR, position))
        log('report operator icon {}'.format(texture.get_path_name() if texture else 'MISSING ' + position))
    table = unreal.load_asset(TABLE_PATH)
    rows = {row['Name']: row for row in
            json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(table))}
    for row in ROWS:
        found = rows.get(row['Row'])
        log('report row {} {}'.format(row['Row'], found['ImageBrush'] if found else 'MISSING'))
    layout_asset = unreal.load_asset(LAYOUT_ASSET_PATH)
    faction_layouts = layout_asset.get_editor_property('faction_layouts')
    hq = unreal.NomadicSubtype.NOMADIC_GER_HQ
    for faction in list(faction_layouts.keys()):
        buildings = faction_layouts[faction].get_editor_property('buildings')
        if hq not in buildings:
            continue
        for sub_section in buildings[hq].get_editor_property('sub_sections'):
            log('report layout {} / {} = {}'.format(
                faction, name_of(sub_section), [describe(s) for s in sub_section.get_editor_property('slots')]))


STEP_FUNCTIONS = {'material': make_material, 'meshes': import_meshes, 'icons': import_icons, 'rows': add_rows,
                  'layout': update_layout,
                  'report': report}
for step in STEPS:
    STEP_FUNCTIONS[step]()
if FAILED_SAVES:
    unreal.log_error('TRENCH_POSITION_SETUP FAILED, not saved: {}'.format(FAILED_SAVES))
else:
    log('DONE steps={}'.format(STEPS))
