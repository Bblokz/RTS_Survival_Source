"""Kursk destructible props, step 2 of 3: the Blueprints (run ku_dest_import.py first). Runs INSIDE the editor.

No graph logic is made here; every Blueprint is a graph-less child of a proven base:
  crushable  /Game/RTS_Survival/Blueprints/Environment/Berlin/Furniture/Blueprints/BP_BerlinFurniture_Base
             (MainMesh, NavBlock, WallHoleDamage; crushed = tip over + sink, killed = falls into pieces)
             BP_KU_ChalkBoulder_A/B/C (heavy vehicles), BP_KU_WattleFence (any vehicle)
  obstacle   /Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Blueprints/BP_BerlinRuin_Base
             (shell holes; death = pieces + dust + sink and tilt). Precedent: poi/boulevard/boulevard_column_bp.py
             BP_KU_ConcreteBeltBlock, BP_KU_MonumentStele, BP_KU_WindPump
  remnants   plain Actor with a mesh without collision, plus a one-shot puff for the crushables:
             BP_KU_Remnant_{Concrete,Chalk,Wattle}. ADestructableEnvActor.VerticalCollapseRemnantClass (C++) spawns them
             where the prop stood when the sink of a crush or a concrete death ends.
Inherited components are edited through SubobjectDataBlueprintFunctionLibrary.get_object_for_blueprint: writing on the
inherited template itself would change the Berlin base. The bases are compared before and after.
Every run re-applies the same values. Last line: RESULT ku_dest_blueprints OK | FAIL <why>
"""
import importlib
import json
import os
import sys
import traceback

import unreal

for _folder in ('SkirmishMaps/Kursk/Destructibles', 'BerlinMap/ruinkit'):
    _folder = 'D:/UE5Projects/RTS_Survival/Source/Tools/' + _folder
    if _folder not in sys.path:
        sys.path.insert(0, _folder)
import cover_build as cb  # noqa: E402  (subobject helpers, nav box for the crushables)
import ku_dest_import as src  # noqa: E402  (paths and mesh names)
import ruin_blueprints_build as rb  # noqa: E402  (components, mesh and nav templates of the ruin children)

importlib.reload(src)

EAL = unreal.EditorAssetLibrary
SDL = unreal.SubobjectDataBlueprintFunctionLibrary
HOME = src.ROOT
CRUSH_BASE = '/Game/RTS_Survival/Blueprints/Environment/Berlin/Furniture/Blueprints/BP_BerlinFurniture_Base'
RUIN_BASE = '/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Blueprints/BP_BerlinRuin_Base'
NAV_AREAS = '/Game/RTS_Survival/Blueprints/Nav/SpecificNavTypeBlockers/'
ATTENUATION = '/Game/RTS_Survival/Sounds/Settings/Collapse/Att_Collapse'
CONCURRENCY = '/Game/RTS_Survival/Sounds/Settings/Collapse/SC_Collapse'
STONE_PUFF = '/Game/RTS_Survival/ImpactSfxVfx/5Artillery/Stone/NS_Artillery_StoneImpact'
FENCE_PUFF = '/Game/RTS_Survival/Blueprints/Environment/CrushableInstancedActor/FarmCrops/Effects/NS_FarmCrush_Fence'
REPORT = 'D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Kursk/agents/destructibles/blueprint_report.json'

# sound key -> cues in order of preference: the Kursk cue, then an existing one while it is missing
CUES = {
    'rock': ('/Game/RTS_Survival/Sounds/Environment/KurskCrush/Cue_KU_Crush_Rock',
             '/Game/RTS_Survival/Sounds/DestructionAndCollapse/CollapseSmallStoneObj/Cue_SmallStoneObj_Collapse'),
    'fence': ('/Game/RTS_Survival/Sounds/Environment/KurskCrush/Cue_KU_Crush_FenceWood',
              '/Game/RTS_Survival/Blueprints/Environment/CrushableInstancedActor/FarmCrops/Sounds/Cue_FarmCrush_Wood'),
    'collapse': ('/Game/RTS_Survival/StarterContent/Audio/Collapse_Cue',),
    'tower': ('/Game/RTS_Survival/Sounds/DestructionAndCollapse/CollapsingMetal/TowerCollapse/'
              'Cue_MetalResource_TowerCollase_Main',
              '/Game/RTS_Survival/Sounds/DestructionAndCollapse/CollapsingMetal/MetalObject/Cue_MetalObj_Destruction'),
}
# holes: radius cm per mm calibre, largest and smallest radius, wall area per flung piece, pieces per hit and at death,
#        spacing of the death pieces, their speed. Radii stay well under the thickness of the stele and the mast.
REMNANTS = {
    'BP_KU_Remnant_Concrete': dict(mesh='SM_KU_ConcreteBlock_Remnant', puff=None),
    'BP_KU_Remnant_Chalk': dict(mesh='SM_KU_Chalk_Remnant', puff=STONE_PUFF, scale=0.4, z=25.0),
    'BP_KU_Remnant_Wattle': dict(mesh='SM_KU_WattleFence_Remnant', puff=FENCE_PUFF, scale=1.0, z=30.0),
}
CHALK_HOLES = dict(radius=0.5, max=50.0, min=8.0, area=1500.0, max_hit=3, death=22, spacing=45.0, speed=0.8)
CHALK_DEBRIS = ['SM_KU_Debris_Chalk_0', 'SM_KU_Debris_Chalk_1']
CRUSHABLES = {
    'BP_KU_ChalkBoulder_A': dict(mesh='SM_KU_Chalk_A', health=700, dr=8, sink=150, holes=CHALK_HOLES),
    'BP_KU_ChalkBoulder_B': dict(mesh='SM_KU_Chalk_B', health=500, dr=8, sink=130, holes=CHALK_HOLES),
    'BP_KU_ChalkBoulder_C': dict(mesh='SM_KU_Chalk_C', health=900, dr=8, sink=155, holes=CHALK_HOLES),
    'BP_KU_WattleFence': dict(mesh='SM_KU_WattleFence', health=130, dr=0, sink=25,
                              holes=dict(radius=0.45, max=45.0, min=9.0, area=900.0, max_hit=3, death=16, spacing=38.0,
                                         speed=0.8)),
}
for _name, _row in CRUSHABLES.items():
    if 'Chalk' in _name:
        # leans while the ground swallows it
        _row.update(rule='HEAVY_TANK', area='RTS_NavArea_BlockCharLightMedium', tip=0.12, time=1.3, cue='rock',
                    debris=CHALK_DEBRIS, remnant='BP_KU_Remnant_Chalk', nav=None, aim=45.0)
    else:
        # falls flat away from the vehicle, then the broken panel lies there
        _row.update(rule='ANY_TANK', area='RTS_NavArea_BlockChar', tip=0.85, time=1.1, cue='fence',
                    debris=['SM_KU_Debris_Wattle_0', 'SM_KU_Debris_Wattle_1'], remnant='BP_KU_Remnant_Wattle',
                    nav=(0.0, 0.0, 150.0, 25.0), aim=60.0)
# nav = (centre x, centre y, half x, half y) of the hard block. tilt about 92: the graph splits it over pitch and roll in
# a random direction, so the shaft ends 79 to 92 degrees from upright. More would bury a fall along an axis, less would
# leave a diagonal one hanging (Previews/toppled.png).
OBSTACLES = {
    'BP_KU_ConcreteBeltBlock': dict(
        mesh='SM_KU_ConcreteBlock', health=1800, dr=15, nav=(0.0, 0.0, 180.0, 55.0), nav_top=125.0,
        aims=[(-80, 0, 60), (60, 0, 55)], debris=['SM_KU_Debris_Concrete_0', 'SM_KU_Debris_Concrete_1'],
        holes=dict(radius=0.5, max=60.0, min=10.0, area=2500.0, max_hit=4, death=40, spacing=60.0, speed=0.8),
        leave=False, remnant='BP_KU_Remnant_Concrete', sink=95.0, time=1.5, tilt=(4.0, 8.0), yaw=(2.0, 6.0),
        dust=0.6, pulse=0.9, spread=(140.0, 50.0), vfx_z=50.0, color=(0.30, 0.27, 0.23, 1.0), cue='collapse'),
    'BP_KU_MonumentStele': dict(
        mesh='SM_KU_MonumentStele', health=2600, dr=15, nav=(0.0, 0.0, 120.0, 134.0), nav_top=300.0,
        aims=[(0, 0, 150), (0, 0, 380)], debris=['SM_KU_Debris_Stone_0', 'SM_KU_Debris_Stone_1'],
        holes=dict(radius=0.38, max=42.0, min=10.0, area=2500.0, max_hit=4, death=40, spacing=80.0, speed=0.9),
        leave=True, remnant=None, sink=5.0, time=1.9, tilt=(91.0, 92.0), yaw=(0.0, 0.0),
        dust=0.8, pulse=0.6, spread=(320.0, 320.0), vfx_z=60.0, color=(0.34, 0.31, 0.26, 1.0), cue='collapse'),
    'BP_KU_WindPump': dict(
        mesh='SM_KU_WindPump', health=700, dr=5, nav=(0.0, 0.0, 145.0, 145.0), nav_top=300.0,
        aims=[(2, -7, 140), (5, -15, 300)], debris=['SM_KU_Debris_Steel_0', 'SM_KU_Debris_Steel_1'],
        holes=dict(radius=0.3, max=30.0, min=8.0, area=1200.0, max_hit=3, death=26, spacing=90.0, speed=0.9),
        leave=True, remnant=None, sink=10.0, time=1.7, tilt=(91.0, 92.0), yaw=(0.0, 0.0),
        dust=0.5, pulse=0.8, spread=(300.0, 300.0), vfx_z=40.0, color=(0.22, 0.18, 0.13, 1.0), cue='tower'),
}


def bp_path(name):
    return HOME + '/' + name


def load(path):
    asset = unreal.load_asset(path)
    if asset is None:
        raise RuntimeError('missing asset ' + path)
    return asset


def mesh(name):
    return load(src.mesh_path(name))


def cue(key):
    for path in CUES[key]:
        if EAL.does_asset_exist(path):
            return load(path)
    raise RuntimeError('no cue for ' + key)


def get_or_create(name, parent_class):
    path = bp_path(name)
    if EAL.does_asset_exist(path):
        bp = load(path)
        if not unreal.MathLibrary.class_is_child_of(bp.generated_class(), parent_class):
            raise RuntimeError(f'{name} exists with another parent class')
        return bp
    factory = unreal.BlueprintFactory()
    factory.set_editor_property('parent_class', parent_class)
    bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, HOME, unreal.Blueprint, factory)
    if bp is None:
        raise RuntimeError('could not create ' + path)
    return bp


def compile_and_save(bp):
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    if not EAL.save_loaded_asset(bp, False):
        raise RuntimeError('save failed ' + bp.get_name())


def setup_holes(comp, mesh_component, row, death_cue):
    h = row['holes']
    comp.set_editor_property('WallMeshComponentName', mesh_component)
    comp.set_editor_property('DamagedMaterials', [load(src.HOLES_INSTANCE)])
    comp.set_editor_property('DebrisMeshes', [mesh(n) for n in row['debris']])
    hole = comp.get_editor_property('HoleSettings')
    hole.set_editor_property('hole_radius_per_calibre_mm', h['radius'])
    hole.set_editor_property('max_hole_radius', h['max'])
    comp.set_editor_property('HoleSettings', hole)
    grid = comp.get_editor_property('GridSettings')
    grid.set_editor_property('grid_axis', unreal.WallHoleGridAxis.NO_GRID)
    grid.set_editor_property('hole_centre_outset_share', 0.0)
    grid.set_editor_property('min_hole_radius', h['min'])
    grid.set_editor_property('area_per_debris_piece', h['area'])
    grid.set_editor_property('max_pieces_per_hit', h['max_hit'])
    grid.set_editor_property('max_collapse_pieces', h['death'])
    grid.set_editor_property('collapse_piece_spacing', h['spacing'])
    comp.set_editor_property('GridSettings', grid)
    collapse = comp.get_editor_property('CollapseSettings')
    collapse.set_editor_property('collapse_into_chunks_on_death', False)     # the base graphs decide the death
    collapse.set_editor_property('destroy_owner_delay_seconds', 3.0)
    collapse.set_editor_property('death_speed_scale', h['speed'])
    collapse.set_editor_property('collapse_sound', death_cue)
    collapse.set_editor_property('collapse_attenuation', load(ATTENUATION))
    collapse.set_editor_property('collapse_concurrency', load(CONCURRENCY))
    comp.set_editor_property('CollapseSettings', collapse)


def setup_crush_mesh(comp, static_mesh):
    """MainMesh of the crush base: blocks shots, overlaps vehicles (furniture_blueprints_build.setup_mesh_template)."""
    comp.set_editor_property('static_mesh', static_mesh)
    comp.set_editor_property('override_materials', [])
    comp.set_editor_property('mobility', unreal.ComponentMobility.MOVABLE)
    comp.set_editor_property('can_ever_affect_navigation', False)
    comp.set_editor_property('receives_decals', False)
    comp.set_editor_property('generate_overlap_events', True)
    comp.set_collision_enabled(unreal.CollisionEnabled.QUERY_AND_PHYSICS)
    comp.set_collision_object_type(unreal.CollisionChannel.ECC_DESTRUCTIBLE)
    comp.set_collision_response_to_all_channels(unreal.CollisionResponseType.ECR_IGNORE)
    ch = unreal.CollisionChannel
    for overlapped in (ch.ECC_BUILDING_PLACEMENT, ch.ECC_PLAYER_OBJ, ch.ECC_ENEMY_OBJ):
        comp.set_collision_response_to_channel(overlapped, unreal.CollisionResponseType.ECR_OVERLAP)
    for blocked in (ch.ECC_VISIBILITY, ch.ECC_PROJECTILE, ch.ECC_ENEMY, ch.ECC_PLAYER):
        comp.set_collision_response_to_channel(blocked, unreal.CollisionResponseType.ECR_BLOCK)


def build_remnant(name, row):
    bp = get_or_create(name, unreal.Actor)
    named = cb._named(bp)
    root = named.get('__root__', named['__actor__'])[0]
    if 'StaticMesh' not in named:
        cb._add_component(bp, root, unreal.StaticMeshComponent, 'StaticMesh')
    if row['puff'] and 'Puff' not in named:
        cb._add_component(bp, root, unreal.NiagaraComponent, 'Puff')
    named = cb._named(bp)
    comp = SDL.get_object(named['StaticMesh'][1])
    comp.set_editor_property('static_mesh', mesh(row['mesh']))
    comp.set_editor_property('mobility', unreal.ComponentMobility.MOVABLE)
    comp.set_editor_property('can_ever_affect_navigation', False)
    comp.set_editor_property('receives_decals', False)
    comp.set_editor_property('generate_overlap_events', False)
    comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    if row['puff']:
        puff = SDL.get_object(named['Puff'][1])
        puff.set_editor_property('asset', load(row['puff']))
        puff.set_editor_property('relative_location', unreal.Vector(0.0, 0.0, row['z']))
        puff.set_editor_property('relative_scale3d', unreal.Vector(row['scale'], row['scale'], row['scale']))
        puff.set_editor_property('auto_activate', True)
        puff.set_editor_property('can_ever_affect_navigation', False)
    compile_and_save(bp)
    return bp


def crush_nav(row):
    """Nav box over the piece: the table's, or the footprint of its UCX hulls."""
    if row['nav']:
        cx, cy, hu, hv = row['nav']
    else:
        points = [p for hull in cb.hull_points(mesh(row['mesh'])) for p in hull]
        lo, hi = ([f(p[i] for p in points) for i in (0, 1)] for f in (min, max))
        cx, cy, hu, hv = (lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (hi[0] - lo[0]) / 2, (hi[1] - lo[1]) / 2
    return dict(cx=cx, cy=cy, hu=hu, hv=hv, yaw=0.0, z0=0.0, z1=125.0)


def build_crushable(name, row, base):
    bp = get_or_create(name, base.generated_class())
    named = cb._named(bp)
    sound = cue(row['cue'])
    setup_crush_mesh(cb._own(bp, named, 'MainMesh'), mesh(row['mesh']))
    cb.setup_nav_box(cb._own(bp, named, 'NavBlock'), crush_nav(row), cb.nav_area_class(row['area']))
    setup_holes(cb._own(bp, named, 'WallHoleDamage'), 'MainMesh', row, sound)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property('health', float(row['health']))
    cdo.set_editor_property('damage_reduction', float(row['dr']))
    cdo.set_editor_property('aim_offset_points', [unreal.Vector(0.0, 0.0, row['aim'])])
    cdo.set_editor_property('CrushDestructionType', getattr(unreal.CrushDestructionType, row['rule']))
    cdo.set_editor_property('CrushTipSpeedScale', row['tip'])
    cdo.set_editor_property('CrushSinkDeltaZ', float(row['sink']))
    cdo.set_editor_property('CrushSinkTime', row['time'])
    cdo.set_editor_property('CrushSound', sound)
    cdo.set_editor_property('vertical_collapse_remnant_class', load(bp_path(row['remnant'])).generated_class())
    compile_and_save(bp)
    return sound.get_name()


def build_obstacle(name, row, base):
    bp = get_or_create(name, base.generated_class())
    named = rb.ensure_components(bp, 1)
    sound = cue(row['cue'])
    # rb._named gives the templates of the child's own components: these three were added to this Blueprint
    rb.setup_mesh_template(named['StaticMesh'][1], mesh(row['mesh']))
    setup_holes(named['WallHoleDamage'][1], 'StaticMesh', row, sound)
    cx, cy, hu, hv = row['nav']
    rb.setup_nav_box(named['NavBlock_00'][1], (cx - hu, cy - hv, -20.0, cx + hu, cy + hv, row['nav_top']), row['leave'])
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property('health', float(row['health']))
    cdo.set_editor_property('damage_reduction', float(row['dr']))
    cdo.set_editor_property('aim_offset_points', [unreal.Vector(*(float(v) for v in p)) for p in row['aims']])
    for key, value in death_values(row, sound).items():
        cdo.set_editor_property(key, value)
    if row['remnant']:
        cdo.set_editor_property('vertical_collapse_remnant_class', load(bp_path(row['remnant'])).generated_class())
    compile_and_save(bp)
    return sound.get_name()


def death_values(row, sound):
    """The variables the death graph of BP_BerlinRuin_Base reads (ruin_death_graph_uecp.json). No brick heaps."""
    scale = unreal.Vector(row['dust'], row['dust'], row['dust'])
    return {
        'SinkOnDeath': True, 'LeaveRemnant': row['leave'], 'SinkDeltaZ': row['sink'], 'SinkTime': row['time'],
        'SinkMinTilt': row['tilt'][0], 'SinkMaxTilt': row['tilt'][1],
        'SinkMinYaw': row['yaw'][0], 'SinkMaxYaw': row['yaw'][1],
        'HeapDustDelay': 0.4, 'HeapDustLead': 0.35, 'DustPulseInterval': row['pulse'],
        'DustSpreadX': row['spread'][0], 'DustSpreadY': row['spread'][1],
        'DeathVfxOffset': unreal.Vector(0.0, 0.0, row['vfx_z']), 'DeathDustScale': scale, 'DeathHeapDustScale': scale,
        'DeathDustColor': unreal.LinearColor(*row['color']), 'DeathDustSpeed': 0.6, 'DeathDustVfx': load(STONE_PUFF),
        'DeathSound': sound, 'DeathHeapsSmall': [], 'DeathHeapsLarge': [],
    }


def base_snapshot():
    """What the Berlin bases hold; must be the same after this script."""
    out = {}
    for path in (CRUSH_BASE, RUIN_BASE):
        bp = load(path)
        cdo = unreal.get_default_object(bp.generated_class())
        row = {'health': cdo.get_editor_property('health'), 'dr': cdo.get_editor_property('damage_reduction')}
        for name, (_, data) in cb._named(bp).items():
            template = SDL.get_object(data)
            if name.startswith('__') or template is None:
                continue
            if isinstance(template, unreal.StaticMeshComponent):
                row[name] = str(template.get_editor_property('static_mesh'))
            elif isinstance(template, unreal.BoxComponent):
                row[name] = str(template.get_editor_property('box_extent')) + str(template.get_editor_property('area_class_override'))
            elif isinstance(template, unreal.WallHoleDamageComponent):
                row[name] = str(list(template.get_editor_property('DamagedMaterials')))
        out[path] = row
    return out


def dirty_packages():
    return {p.get_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()}


def run():
    report, problems = {}, []
    try:
        crush, ruin = load(CRUSH_BASE), load(RUIN_BASE)
        if not rb.base_death_ready(ruin):
            raise RuntimeError('BP_BerlinRuin_Base has no death graph variables')
        dirty, before = dirty_packages(), base_snapshot()
        for name, row in REMNANTS.items():
            build_remnant(name, row)
        for name, row in CRUSHABLES.items():
            report[name] = build_crushable(name, row, crush)
        for name, row in OBSTACLES.items():
            report[name] = build_obstacle(name, row, ruin)
        if base_snapshot() != before:
            problems.append('A BERLIN BASE BLUEPRINT CHANGED IN MEMORY: do not save it, restart the editor')
        new_dirty = sorted(p for p in dirty_packages() - dirty)
        if new_dirty:
            problems.append('unsaved packages left by this run: ' + ', '.join(new_dirty))
    except Exception as error:  # noqa: BLE001
        print(traceback.format_exc())
        problems.append(repr(error))
    os.makedirs(os.path.dirname(REPORT), exist_ok=True)
    json.dump({'cue_used': report, 'problems': problems}, open(REPORT, 'w'), indent=1, default=str)
    print('ku_dest_blueprints: %d remnants, cues %s' % (len(REMNANTS), report))
    print('RESULT ku_dest_blueprints ' + ('OK' if not problems else 'FAIL ' + '; '.join(problems)[:1500]))
    return not problems


if __name__ != 'ku_dest_blueprints':      # run when exec'd; not when ku_dest_check.py imports the tables
    run()
