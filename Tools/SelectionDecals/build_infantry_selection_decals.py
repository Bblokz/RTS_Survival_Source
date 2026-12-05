"""Throwaway-editor run (headless): builds the infantry selection ring materials and puts them on RTS_BP_SquadUnit.
Never run this in the shared editor; it quits the editor when done. Runner: run_build_infantry_selection_decals.sh.

Why: the old ring (M_Selection_Round_Thin on a 64 cm decal) is a ~3 cm line of ~51 cm diameter, so from the
top-down RTS camera the soldier's own body hides most of it and at max zoom the decal fades out (FadeScreenSize).
The new ring is ~1 m across, its line width follows the camera distance (about the same few pixels at every zoom)
and it has a dark halo so it also reads on sand and snow. M_Selection_Round_Thin itself is left untouched.

Colours come from the same material parameter collection and parameter names as the old materials
(Selected_Color / Deselcted_Color, typo included), so the player's selection colour settings keep working.
"""
import os

import unreal

MEL = unreal.MaterialEditingLibrary
FOLDER = '/Game/RTS_Survival/Materials/Selection/Infantry'
OLD_SELECTED = '/Game/RTS_Survival/Materials/Selection/M_Selection_Round_Thin'
OLD_DESELECTED = '/Game/RTS_Survival/Materials/Selection/Deselected/M_Selection_Round_Thin_Deselected'
# Every infantry base that referenced the old ring; their children inherit the change.
INFANTRY_BASES = [
    '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/RTS_BP_SquadUnit',
    '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/RTS_BP_MedicSquadUnit',
    '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/RTS_BP_GuardUnit',
    '/Game/RTS_Survival/Blueprints/Squads/SoloInfantry/RTS_BP_SoloInfantryUnit',
]
# Set INFSEL_SKIP_MATERIALS=1 to reuse the built materials and only (re)apply them.
# Set INFSEL_HOSTILE_ONLY=1 to build only the red hostile ring and set it as hostile_marker_material on the bases
# (USelectionComponent::HostileMarkerMaterial; needs editor binaries with that property). Nothing else is touched.
HOSTILE_NAME = 'M_Selection_Infantry_Hostile'
# Fixed red, not from the collection: the player's selection colour setting must not recolour enemies.
HOSTILE_COLOUR = unreal.LinearColor(0.85, 0.05, 0.03, 1.0)

# Decal box (cm, half extents): X is the projection depth (slopes up to ~25 deg across the ring stay painted),
# Y/Z the ring's square. The material's DecalHalfSizeCm must match Y/Z.
DECAL_HALF_DEPTH_CM = 40.0
DECAL_HALF_SIZE_CM = 64.0
# Shared ring look (scalar parameter defaults).
RING = {
    'DecalHalfSizeCm': DECAL_HALF_SIZE_CM,
    # Outer edge of the ring as a fraction of the half size: 0.8 x 64 = 51 cm radius, clear of the soldier.
    'OuterRadius': 0.8,
    # Line width = camera distance x this (about 3 px at 1080p, 90 deg FOV), clamped to the min and max below.
    'WidthPerCameraCm': 0.0032,
    'MinWidthCm': 6.0,
    'MaxWidthCm': 16.0,
    # Dark halo on each side of the line, as a fraction of the line width.
    'HaloWidthFraction': 0.45,
}
SELECTED = dict(RING, HaloOpacity=0.6, EmissiveBoost=1.5)
DESELECTED = dict(RING, HaloOpacity=0.35, RingOpacity=0.85)
# A bit thinner and dimmer than the selection ring so a field of enemies does not shout; light emissive so it
# still reads in dark maps.
HOSTILE = dict(RING, WidthPerCameraCm=0.0026, MinWidthCm=5.0, MaxWidthCm=12.0, HaloOpacity=0.35, RingOpacity=0.9,
               EmissiveBoost=0.6)

LOG = []


def log(message):
    LOG.append(str(message))
    unreal.log_warning('INFSEL ' + str(message))


class Graph:
    """Small helper that lays out expressions left to right and connects them by pin name."""

    def __init__(self, material):
        self.material = material
        self.column = {}

    def node(self, cls, column, **props):
        row = self.column.get(column, 0)
        self.column[column] = row + 1
        expression = MEL.create_material_expression(self.material, cls, -1400 + column * 220, -300 + row * 110)
        for key, value in props.items():
            expression.set_editor_property(key, value)
        return expression

    def op(self, cls, column, a, b):
        expression = self.node(cls, column)
        self.link(a, expression, 'A')
        self.link(b, expression, 'B')
        return expression

    def link(self, source, target, pin):
        if not MEL.connect_material_expressions(source, '', target, pin):
            raise RuntimeError('could not connect %s -> %s.%s' % (source.get_name(), target.get_name(), pin))

    def scalar(self, name, value):
        return self.node(unreal.MaterialExpressionScalarParameter, 0, parameter_name=name, default_value=value)

    def const(self, value, column):
        return self.node(unreal.MaterialExpressionConstant, column, r=value)

    def smooth(self, column, low, high, value):
        expression = self.node(unreal.MaterialExpressionSmoothStep, column)
        self.link(low, expression, 'Min')
        self.link(high, expression, 'Max')
        self.link(value, expression, 'Value')
        return expression

    def band(self, column, inner, outer, soft, radius):
        """1 between inner and outer, soft edges of +-soft; ring = step(inner) - step(outer)."""
        sub, add = unreal.MaterialExpressionSubtract, unreal.MaterialExpressionAdd
        rise = self.smooth(column, self.op(sub, column - 1, inner, soft), self.op(add, column - 1, inner, soft), radius)
        fall = self.smooth(column, self.op(sub, column - 1, outer, soft), self.op(add, column - 1, outer, soft), radius)
        return self.op(sub, column + 1, rise, fall)


def find_collection_parameter(material):
    """The old material's collection parameter node (collection + name) so the new one reads the same colour."""
    for prop in (unreal.MaterialProperty.MP_EMISSIVE_COLOR, unreal.MaterialProperty.MP_BASE_COLOR):
        stack = [MEL.get_material_property_input_node(material, prop)]
        while stack:
            node = stack.pop()
            if node is None:
                continue
            if isinstance(node, unreal.MaterialExpressionCollectionParameter):
                return node.get_editor_property('collection'), node.get_editor_property('parameter_name')
            stack.extend(MEL.get_inputs_for_material_expression(material, node))
    raise RuntimeError('no collection parameter in ' + material.get_path_name())


def build_material(name, params, colour, selected):
    path = FOLDER + '/' + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property('material_domain', unreal.MaterialDomain.MD_DEFERRED_DECAL)
    material.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    g = Graph(material)
    mul, div = unreal.MaterialExpressionMultiply, unreal.MaterialExpressionDivide
    sub, add = unreal.MaterialExpressionSubtract, unreal.MaterialExpressionAdd
    mx, mn = unreal.MaterialExpressionMax, unreal.MaterialExpressionMin
    p = {key: g.scalar(key, value) for key, value in params.items()}

    # Radius: 0 at the decal centre, 1 at the middle of each edge.
    uv = g.node(unreal.MaterialExpressionTextureCoordinate, 1)
    centre = g.node(unreal.MaterialExpressionConstant2Vector, 1, r=0.5, g=0.5)
    radius = g.op(mul, 3, g.op(unreal.MaterialExpressionDistance, 2, uv, centre), g.const(2.0, 2))

    # Line width from the camera distance, as a fraction of the half size.
    camera = g.node(unreal.MaterialExpressionCameraPositionWS, 1)
    pixel = g.node(unreal.MaterialExpressionWorldPosition, 1)
    distance = g.op(unreal.MaterialExpressionDistance, 2, camera, pixel)
    width_cm = g.op(mn, 4, g.op(mx, 3, g.op(mul, 2, distance, p['WidthPerCameraCm']), p['MinWidthCm']), p['MaxWidthCm'])
    width = g.op(div, 5, width_cm, p['DecalHalfSizeCm'])

    outer = p['OuterRadius']
    inner = g.op(sub, 6, outer, width)
    soft = g.op(mul, 6, width, g.const(0.2, 5))
    halo = g.op(mul, 6, width, p['HaloWidthFraction'])
    ring = g.band(8, inner, outer, soft, radius)
    halo_band = g.band(8, g.op(sub, 7, inner, halo), g.op(add, 7, outer, halo), soft, radius)

    if isinstance(colour, unreal.LinearColor):
        colour_node = g.node(unreal.MaterialExpressionVectorParameter, 9, parameter_name='RingColor',
                             default_value=colour)
        colour_label = 'RingColor %s' % colour
    else:
        collection, parameter = colour
        colour_node = g.node(unreal.MaterialExpressionCollectionParameter, 9, collection=collection,
                             parameter_name=parameter)
        colour_label = '%s.%s' % (collection.get_name(), parameter)
    ring_alpha = ring if selected else g.op(mul, 10, ring, p['RingOpacity'])
    opacity = g.op(mx, 11, ring_alpha, g.op(mul, 10, halo_band, p['HaloOpacity']))
    coloured_ring = g.op(mul, 10, colour_node, ring)
    if not selected and 'EmissiveBoost' in p:
        MEL.connect_material_property(g.op(mul, 11, coloured_ring, p['EmissiveBoost']), '',
                                      unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    if selected:
        MEL.connect_material_property(g.op(mul, 11, coloured_ring, p['EmissiveBoost']), '',
                                      unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        MEL.connect_material_property(g.const(0.0, 11), '', unreal.MaterialProperty.MP_BASE_COLOR)
    else:
        MEL.connect_material_property(coloured_ring, '', unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(opacity, '', unreal.MaterialProperty.MP_OPACITY)
    MEL.recompile_material(material)
    saved = unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
    log('%s built (colour %s) saved=%s' % (path, colour_label, saved))
    return material


def squad_unit_templates(bp):
    subsys = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    decals, selections = [], []
    for handle in subsys.k2_gather_subobject_data_for_blueprint(bp):
        obj = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(
            unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle))
        if isinstance(obj, unreal.DecalComponent):
            decals.append(obj)
        elif obj is not None and obj.get_class().get_name() == 'SelectionComponent':
            selections.append(obj)
    return decals, selections


def apply_to_base(path, selected, deselected):
    bp = unreal.load_asset(path)
    name = path.split('/')[-1]
    decals, selections = squad_unit_templates(bp)
    log('%s decals=%s selections=%s' % (name, [d.get_name() for d in decals], [s.get_name() for s in selections]))
    if len(decals) != 1 or len(selections) != 1:
        log('ERROR %s: expected one decal and one selection component, skipped' % name)
        return
    decal, selection = decals[0], selections[0]
    decal.set_editor_property('decal_size', unreal.Vector(DECAL_HALF_DEPTH_CM, DECAL_HALF_SIZE_CM, DECAL_HALF_SIZE_CM))
    decal.set_editor_property('fade_screen_size', 0.0)
    decal.set_editor_property('decal_material', selected)
    selection.set_editor_property('selected_material', selected)
    selection.set_editor_property('deselected_material', deselected)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    saved = unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
    log('%s decal size=%s fade=%s selected=%s deselected=%s saved=%s' % (
        name, decal.get_editor_property('decal_size'), decal.get_editor_property('fade_screen_size'),
        selection.get_editor_property('selected_material').get_name(),
        selection.get_editor_property('deselected_material').get_name(), saved))


def report_old_referencers():
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    options = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True,
                                                    include_hard_package_references=True)
    for path in (OLD_SELECTED, OLD_DESELECTED):
        refs = registry.get_referencers(path, options) or []
        log('%s referencers (%d): %s' % (path.split('/')[-1], len(refs), [str(r).split('/')[-1] for r in refs][:40]))


def apply_hostile_to_base(path, hostile):
    bp = unreal.load_asset(path)
    name = path.split('/')[-1]
    selections = squad_unit_templates(bp)[1]
    if len(selections) != 1:
        log('ERROR %s: expected one selection component, skipped' % name)
        return
    selections[0].set_editor_property('hostile_marker_material', hostile)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    saved = unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
    log('%s hostile=%s saved=%s' % (
        name, selections[0].get_editor_property('hostile_marker_material').get_name(), saved))


def main_hostile_only():
    hostile = build_material(HOSTILE_NAME, HOSTILE, HOSTILE_COLOUR, False)
    for path in INFANTRY_BASES:
        apply_hostile_to_base(path, hostile)
    log('done')


def main():
    if os.environ.get('INFSEL_HOSTILE_ONLY') == '1':
        main_hostile_only()
        return
    report_old_referencers()
    old_selected = unreal.load_asset(OLD_SELECTED)
    old_deselected = unreal.load_asset(OLD_DESELECTED)
    if os.environ.get('INFSEL_SKIP_MATERIALS') == '1':
        selected = unreal.load_asset(FOLDER + '/M_Selection_Infantry')
        deselected = unreal.load_asset(FOLDER + '/M_Selection_Infantry_Deselected')
    else:
        selected = build_material('M_Selection_Infantry', SELECTED, find_collection_parameter(old_selected), True)
        deselected = build_material('M_Selection_Infantry_Deselected', DESELECTED,
                                    find_collection_parameter(old_deselected), False)
    for path in INFANTRY_BASES:
        apply_to_base(path, selected, deselected)
    log('done')


try:
    main()
except Exception as error:
    log('ERROR %s' % error)
