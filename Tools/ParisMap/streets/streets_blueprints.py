"""Paris street set, step 2: Blueprints without graphs (run streets_import.py first).
  light props  children of BP_BerlinFurniture_Base  (crush = tip over + sink, then a remnant; killed = pieces)
  cover        children of BP_BerlinCover_Base      (natural cover with sockets, crushable, 1945 wrecks and barricades)
  remnants     plain Actor, one mesh without collision, one puff
  station      child of the C++ class AParisMetroStation
The two Berlin bases are compared before and after. Last line: RESULT streets_blueprints OK | FAIL <why>"""
import json
import os
import sys
import traceback

import unreal

sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/streets/')
import streets_import as si  # noqa: E402
import streets_table as tab  # noqa: E402

kb = si.private_copy('ku_dest_blueprints')
kb.src, kb.HOME = si.b, tab.ROOT
cb, EAL, SDL = kb.cb, kb.EAL, kb.SDL
_CRUSH = '/Game/RTS_Survival/Sounds/Environment/KurskCrush/Cue_KU_Crush_'
_FARM = '/Game/RTS_Survival/Blueprints/Environment/CrushableInstancedActor/FarmCrops/'
_FALL = '/Game/RTS_Survival/Sounds/DestructionAndCollapse/'
kb.CUES = dict(wood=(_CRUSH + 'FenceWood', _FARM + 'Sounds/Cue_FarmCrush_Wood'), stump=(_CRUSH + 'Stump', _FARM + 'Sounds/Cue_FarmCrush_Wood'),
               rock=(_CRUSH + 'Rock', _FALL + 'CollapseSmallStoneObj/Cue_SmallStoneObj_Collapse'),
               metal=(_CRUSH + 'ScrapMetal', _FALL + 'CollapsingMetal/MetalObject/Cue_MetalObj_Destruction'))
REMNANTS = dict(Iron=(kb.STONE_PUFF, .3, 25.0), Wood=(kb.FENCE_PUFF, 1.1, 30.0), Tree=(kb.FENCE_PUFF, 1.5, 40.0), Car=(kb.STONE_PUFF, .4, 30.0),
                Stones=(kb.STONE_PUFF, .6, 35.0))
COVER_BASE = '/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Cover/BP_BerlinCover_Base'
NAV_BOTTOM, NAV_MIN_HALF = -40.0, 25.0


def full(name):
    return 'SM_Paris_' + name


def holes_of(row, area, death):
    metal = row['debris'] == 'Iron'
    return dict(radius=.35 if metal else .45, max=32.0 if metal else 45.0, min=8.0, area=area, max_hit=3, death=death, spacing=48.0, speed=.8)


def nav_boxes(name, mode):
    hulls = [h for h in cb.hull_points(kb.mesh(full(name))) if min(p[2] for p in h) < 100]
    if mode == 'none':
        return []
    if mode == 'post':
        return [dict(cx=0.0, cy=0.0, hu=NAV_MIN_HALF, hv=NAV_MIN_HALF, yaw=0.0, z0=NAV_BOTTOM, z1=125.0)]
    out = []
    for pts in (hulls if mode == 'hulls' else [[p for h in hulls for p in h]]):
        cx, cy, hu, hv, a = cb.min_area_rect(pts)
        out.append(dict(cx=cx, cy=cy, hu=max(hu, NAV_MIN_HALF), hv=max(hv, NAV_MIN_HALF), yaw=a * 57.29578, z0=NAV_BOTTOM, z1=125.0))
    return out


def remnant_bp(kind):
    return 'BP_Paris_Remnant_' + kind


def build_prop(name, row, base):
    bp = kb.get_or_create('BP_Paris_' + name, base.generated_class())
    boxes, area = nav_boxes(name, row['nav']), cb.nav_area_class(tab.NAV_AREA[row['rule']])
    names = ['NavBlock'] + ['NavBlock_%02d' % i for i in range(1, len(boxes))]
    named = cb._named(bp)
    for extra in sorted(n for n in named if n.startswith('NavBlock_') and n not in names):
        cb.SDS.delete_subobject(named['__actor__'][0], named[extra][0], bp)
    for extra in names:
        if extra not in named:
            cb._add_component(bp, named['__root__'][0], unreal.BoxComponent, extra)
    named = cb._named(bp)
    kb.setup_crush_mesh(cb._own(bp, named, 'MainMesh'), kb.mesh(full(name)))
    for part, box in zip(names, boxes or [dict(cx=0.0, cy=0.0, hu=5.0, hv=5.0, yaw=0.0, z0=0.0, z1=10.0)]):
        comp = cb._own(bp, named, part)
        cb.setup_nav_box(comp, box, area)
        comp.set_editor_property('can_ever_affect_navigation', bool(boxes))
    sound = kb.cue(row['cue'])
    row = dict(row, holes=holes_of(row, 1100.0, 18), debris=[full('Debris_%s_%d' % (row['debris'], i)) for i in (0, 1)])
    kb.setup_holes(cb._own(bp, named, 'WallHoleDamage'), 'MainMesh', row, sound)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    for k, v in {'health': float(row['health']), 'damage_reduction': float(row['dr']),
                 'aim_offset_points': [unreal.Vector(*map(float, p)) for p in row['aim']],
                 'CrushDestructionType': getattr(unreal.CrushDestructionType, row['rule']), 'CrushTipSpeedScale': row['tip'],
                 'CrushSinkDeltaZ': float(row['sink']), 'CrushSinkTime': row['time'], 'CrushSound': sound,
                 'vertical_collapse_remnant_class': kb.load(kb.bp_path(remnant_bp(row['remnant']))).generated_class()}.items():
        cdo.set_editor_property(k, v)
    kb.compile_and_save(bp)
    return dict(rule=row['rule'], nav=[[round(q[k]) for k in ('cx', 'cy', 'hu', 'hv', 'yaw')] for q in boxes])


def build_cover(name, row, base, problems):
    bp = kb.get_or_create('BP_Paris_' + name, base.generated_class())
    mesh = kb.mesh(full(name))
    hulls = cb.hull_points(mesh)
    boxes = cb.nav_boxes(hulls)
    boxes = [q for q in boxes if q['z0'] < 45]
    named = cb._named(bp)
    if 'WallHoleDamage' not in named:
        cb._add_component(bp, named['__actor__'][0], unreal.WallHoleDamageComponent, 'WallHoleDamage')
    have = sorted(n for n in named if n.startswith('NavBlock_'))
    for extra in have[len(boxes):]:
        cb.SDS.delete_subobject(named['__actor__'][0], named[extra][0], bp)
    for i in range(len(have), len(boxes)):
        cb._add_component(bp, named['__root__'][0], unreal.BoxComponent, 'NavBlock_%02d' % i)
    named = cb._named(bp)
    cb.setup_mesh_template(cb._own(bp, named, 'MainMesh'), mesh)
    cb.setup_health_template(cb._own(bp, named, 'HealthComp'), row['health'], row['dr'])
    sound = kb.cue(row['cue'])
    kb.setup_holes(cb._own(bp, named, 'WallHoleDamage'), 'MainMesh',
                   dict(holes=holes_of(row, 1800.0, 34), debris=[full('Debris_%s_%d' % (row['debris'], i)) for i in (0, 1)]), sound)
    for i, box in enumerate(boxes):
        cb.setup_nav_box(cb._own(bp, named, 'NavBlock_%02d' % i), box, cb.nav_area_class(tab.NAV_AREA[row['rule']]))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    box = mesh.get_bounding_box()
    cdo.set_editor_property('aim_offset_points', [unreal.Vector(x, (box.min.y + box.max.y) / 2, 60.0) for x in (-60.0, 60.0)])
    cdo.set_editor_property('health', float(row['health']))
    cdo.set_editor_property('vertical_collapse_remnant_class', kb.load(kb.bp_path(remnant_bp(row['remnant']))).generated_class())
    sink = cb.setup_crush_defaults(cdo, row['rule'], mesh)
    kb.compile_and_save(bp)
    socks, bad = cb.check_sockets(mesh, hulls, boxes)
    if bad or len(socks) != len(row['sockets']):
        problems.append(f'{name}: sockets {bad} {[s for s in socks if s["name"] in bad]}')
    return dict(rule=row['rule'], sink=sink, sockets=[(s['name'], s['hull_hit_cm'], s['nav_box_clear_cm']) for s in socks], boxes=len(boxes))


# Unreal axes, centimetres from the station centre on the river bed. Nav boxes: (x0, x1, y0, y1, z top, area or None = nobody)
STATION_NAV = {
    'NavCarriageAndWest': (-700, -20, -742, -30, 300, None), 'NavWestFront': (-20, 690, -742, -338, 200, None),
    'NavFallenVault': (100, 470, -338, -78, 120, None), 'NavEast': (-700, 690, 338, 742, 200, None),
    'NavBackWall': (-760, -684, -742, 742, 300, None), 'NavOpenedBarricade': (-684, -345, 236, 338, 200, None),
    'NavNoVehicles': (-684, 700, -338, 338, 60, 'RTS_NavArea_BlockAllTanks')}


def build_station():
    """BP_ParisMetroStation: meshes, boxes, lamp and the opened pose on the C++ class."""
    cls = unreal.load_class(None, '/Script/RTS_Survival.ParisMetroStation')
    if cls is None:
        raise RuntimeError('AParisMetroStation is not in the game DLL: build first')
    bp = kb.get_or_create('BP_ParisMetroStation', cls)
    named = cb._named(bp)
    own = lambda n: cb._own(bp, named, n)  # noqa: E731
    for comp, mesh in (('StationMesh', 'MetroStation'), ('BarricadeMesh', 'MetroStation_Barricade'), ('SignalLampMesh', 'MetroStation_Signal')):
        own(comp).set_editor_property('static_mesh', kb.mesh(full(mesh)))
    own('StationMesh').set_editor_property('mobility', unreal.ComponentMobility.STATIC)
    own('BarricadeMesh').set_editor_property('relative_location', unreal.Vector(-330, 325, 0))
    own('SignalLampMesh').set_editor_property('relative_location', unreal.Vector(-62, 384, 88))
    light = own('SignalLight')
    for k, v in dict(relative_location=unreal.Vector(6, -30, 246), intensity=2600.0, attenuation_radius=650.0, light_color=unreal.Color(r=255, g=150, b=60, a=255),
                     cast_shadows=False, source_radius=8.0, max_draw_distance=9000.0, max_distance_fade_range=1500.0,
                     volumetric_scattering_intensity=0.0).items():
        light.set_editor_property(k, v)
    block = own('BarricadeNavBlock')
    block.set_editor_property('relative_location', unreal.Vector(-330, 153, 60))
    block.set_editor_property('box_extent', unreal.Vector(48, 186, 80))
    own('RescueExit').set_editor_property('relative_location', unreal.Vector(1050, 60, 0))
    own('RescueInside').set_editor_property('relative_location', unreal.Vector(-520, 100, 0))
    for name in STATION_NAV:
        if name not in named:
            cb._add_component(bp, named['__root__'][0], unreal.BoxComponent, name)
    named = cb._named(bp)
    for name, (x0, x1, y0, y1, top, area) in STATION_NAV.items():
        cb.setup_nav_box(cb._own(bp, named, name), dict(cx=(x0 + x1) / 2, cy=(y0 + y1) / 2, hu=(x1 - x0) / 2, hv=(y1 - y0) / 2, yaw=0.0, z0=-60.0, z1=float(top)),
                         cb.nav_area_class(area) if area else None)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    look = cdo.get_editor_property('opened_look')
    look.set_editor_property('barricade_offset', unreal.Transform(location=unreal.Vector(-6, -4, 0), rotation=unreal.Rotator(roll=0, pitch=0, yaw=-84), scale=unreal.Vector(1, 1, 1)))
    look.set_editor_property('lamp_material', kb.load(si.b.MATERIALS + '/MI_ParisSignal_Opened'))
    look.set_editor_property('move_sound', kb.cue('metal'))
    look.set_editor_property('sound_attenuation', kb.load(kb.ATTENUATION))
    look.set_editor_property('sound_concurrency', kb.load(kb.CONCURRENCY))
    cdo.set_editor_property('opened_look', look)
    kb.compile_and_save(bp)
    return sorted(n for n in named if not n.startswith('__'))


def snapshot():
    snap = kb.base_snapshot()
    snap['cover'] = {n: str(SDL.get_object(d).get_editor_property('static_mesh')) for n, (_, d) in cb._named(kb.load(COVER_BASE)).items()
                     if not n.startswith('__') and isinstance(SDL.get_object(d), unreal.StaticMeshComponent)}
    snap['natural'] = cb.parent_snapshot()
    return snap


def run():
    report, problems = {}, []
    try:
        dirty, before = kb.dirty_packages(), snapshot()
        for kind, (puff, scale, z) in REMNANTS.items():
            kb.build_remnant(remnant_bp(kind), dict(mesh=full('Remnant_' + kind), puff=puff, scale=scale, z=z))
        crush, cover = kb.load(kb.CRUSH_BASE), kb.load(COVER_BASE)
        for name, row in tab.PROPS.items():
            report[name] = build_prop(name, row, crush)
        for name, row in tab.COVER.items():
            report[name] = build_cover(name, row, cover, problems)
        report['station'] = build_station()
        if snapshot() != before:
            problems.append('A BERLIN BASE CHANGED IN MEMORY (not saved)')
        left = sorted(kb.dirty_packages() - dirty)
        report['touched_in_memory_only'] = [x for x in left if not x.startswith(tab.ROOT)]   # Niagara marks old effects dirty on load
        mine = [x for x in left if x.startswith(tab.ROOT)]
        if mine:
            problems.append('unsaved packages: ' + ', '.join(mine))
    except Exception as error:  # noqa: BLE001
        print(traceback.format_exc())
        problems.append(repr(error))
    json.dump(dict(report=report, problems=problems), open(tab.SAVED + 'blueprint_report.json', 'w'), indent=1, default=str)
    print('RESULT streets_blueprints ' + ('OK' if not problems else 'FAIL ' + '; '.join(problems)[:1800]))


if __name__ != 'streets_blueprints':
    run()
