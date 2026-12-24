"""Kursk destructible props, second set, step 2 of 3: the Blueprints (run ku_dest_import_r2.py first). Runs INSIDE the editor.

Nine graph-less children of BP_BerlinFurniture_Base, set up like BP_KU_WattleFence and BP_KU_ChalkBoulder_* (component settings,
shell holes and remnants come from ku_dest_blueprints.py, on a private copy of that module), and nine BP_KU_Remnant_*.
  medium and heavy vehicles crush   StoveChimney, BurntLogFrame, OreTub       nav area RTS_NavArea_BlockCharLight
  every vehicle crushes             the other six                             nav area RTS_NavArea_BlockChar
Navigation: only the hidden NavBlock boxes count, never the mesh. BurntLogFrame has one box per wall hull (the inherited NavBlock
and its own NavBlock_01..06), so its door, the burnt gap and the inside stay free for infantry.
The Berlin base is compared before and after. Every run re-applies the same values.
Last line: RESULT ku_dest_blueprints_r2 OK | FAIL <why>
"""
import importlib
import json
import os
import sys
import traceback

import unreal

_folder = 'D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps/Kursk/Destructibles'
if _folder not in sys.path:
    sys.path.insert(0, _folder)
import ku_dest_import_r2 as r2  # noqa: E402

importlib.reload(r2)
kb = r2.private_copy('ku_dest_blueprints')
kb.src = r2.base                     # names of the second set for every helper below
cb = kb.cb
REPORT = 'D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Kursk/agents/props_r2/blueprint_report.json'

_CRUSH = '/Game/RTS_Survival/Sounds/Environment/KurskCrush/Cue_KU_Crush_'
_FARM = '/Game/RTS_Survival/Blueprints/Environment/CrushableInstancedActor/FarmCrops/'
kb.CUES = {                          # the Kursk cue, then an existing one while it is missing
    'fence': (_CRUSH + 'FenceWood', _FARM + 'Sounds/Cue_FarmCrush_Wood'),
    'stump': (_CRUSH + 'Stump', _FARM + 'Sounds/Cue_FarmCrush_Wood'),
    'rock': (_CRUSH + 'Rock', '/Game/RTS_Survival/Sounds/DestructionAndCollapse/CollapseSmallStoneObj/Cue_SmallStoneObj_Collapse'),
    'wheat': (_CRUSH + 'Wheat', _FARM + 'Sounds/Cue_FarmCrush_Vine'),
    'metal': (_CRUSH + 'ScrapMetal', '/Game/RTS_Survival/Sounds/DestructionAndCollapse/CollapsingMetal/MetalObject/Cue_MetalObj_Destruction'),
}
ASH, STRAW = _FARM + 'Effects/NS_FarmCrush_Ash', _FARM + 'Effects/NS_FarmCrush_Wheat'
WOOD, DUST = kb.FENCE_PUFF, kb.STONE_PUFF


def remnant(prop, puff, scale, z):
    return dict(mesh='SM_KU_%s_Remnant' % prop, puff=puff, scale=scale, z=z)


REMNANTS = {
    'BP_KU_Remnant_StoveChimney': remnant('StoveChimney', DUST, 0.55, 40.0),
    'BP_KU_Remnant_BurntLogFrame': remnant('BurntLogFrame', ASH, 2.0, 30.0),
    'BP_KU_Remnant_Telega': remnant('Telega', WOOD, 1.2, 35.0),
    'BP_KU_Remnant_WoodPile': remnant('WoodPile', WOOD, 1.2, 35.0),
    'BP_KU_Remnant_HayStack': remnant('HayStack', STRAW, 1.8, 40.0),
    'BP_KU_Remnant_BeeHives': remnant('BeeHives', WOOD, 1.1, 35.0),
    'BP_KU_Remnant_Outhouse': remnant('Outhouse', WOOD, 1.3, 45.0),
    'BP_KU_Remnant_OreTub': remnant('OreTub', DUST, 0.25, 30.0),
    'BP_KU_Remnant_ShoringFrame': remnant('ShoringFrame', WOOD, 1.3, 35.0),
}


def holes(radius, largest, death, spacing, smallest=9.0, area=1100.0, speed=0.8):
    return dict(radius=radius, max=largest, min=smallest, area=area, max_hit=3, death=death, spacing=spacing, speed=speed)


def debris(*names):
    return ['SM_KU_DebrisR2_' + n for n in names]


PLANKS, MEDIUM, ANY = debris('Plank_0', 'Plank_1'), 'MEDIUM_OR_HEAVY_TANK', 'ANY_TANK'
# tip: 90 degrees take 0.85 / tip seconds, starting slowly; the prop is swapped for its remnant after time, so a wide, low prop
# with a small tip only rocks a few degrees while it goes down. sink = cm it goes down meanwhile.
# aim = points for the gunners in mesh space, Unreal axes. walls = one nav box per hull instead of one over all of them.
PROPS = {
    'BP_KU_StoveChimney': dict(rule=MEDIUM, health=900, dr=8, tip=0.62, sink=110, time=1.35, cue='rock', debris=debris('Brick_0', 'Brick_1'),
                               holes=holes(0.5, 48.0, 34, 60.0, area=1500.0), aim=[(0, 0, 100), (-52, 22, 300)]),
    'BP_KU_BurntLogFrame': dict(rule=MEDIUM, health=600, dr=5, tip=0.1, sink=130, time=1.1, cue='stump', debris=debris('Char_0', 'Char_1'),
                                holes=holes(0.4, 36.0, 34, 70.0), walls=True,
                                aim=[(-372, 0, 40), (372, 176, 40), (372, -176, 40), (0, -272, 40), (-232, 272, 40), (248, 272, 40)]),
    'BP_KU_Telega': dict(rule=ANY, health=180, dr=0, tip=0.14, sink=115, time=1.1, cue='fence', debris=PLANKS,
                         holes=holes(0.45, 40.0, 16, 42.0), aim=[(-66, 0, 60)]),
    'BP_KU_WoodPile': dict(rule=ANY, health=350, dr=3, tip=0.2, sink=130, time=1.2, cue='fence', debris=debris('Billet_0', 'Plank_1'),
                           holes=holes(0.5, 45.0, 22, 36.0), aim=[(-25, 0, 50)]),
    'BP_KU_HayStack': dict(rule=ANY, health=220, dr=0, tip=0.12, sink=285, time=1.4, cue='wheat', debris=debris('Straw_0', 'Straw_1'),
                           holes=holes(0.6, 60.0, 26, 55.0), aim=[(0, 0, 90)]),
    'BP_KU_BeeHives': dict(rule=ANY, health=130, dr=0, tip=0.5, sink=120, time=1.1, cue='fence', debris=debris('Paint_0', 'Paint_1', 'Plank_1'),
                           holes=holes(0.45, 34.0, 16, 38.0), aim=[(-40, 4, 55)]),
    'BP_KU_Outhouse': dict(rule=ANY, health=180, dr=0, tip=0.85, sink=95, time=1.05, cue='fence', debris=PLANKS,
                           holes=holes(0.45, 42.0, 18, 45.0), aim=[(0, 0, 110)]),
    'BP_KU_OreTub': dict(rule=MEDIUM, health=600, dr=8, tip=0.15, sink=140, time=1.2, cue='metal', debris=debris('Steel_0', 'Steel_1'),
                         holes=holes(0.35, 30.0, 16, 45.0), aim=[(-22, 0, 80)]),
    'BP_KU_ShoringFrame': dict(rule=ANY, health=260, dr=2, tip=0.85, sink=25, time=1.05, cue='fence', debris=PLANKS,
                               holes=holes(0.45, 45.0, 20, 48.0), aim=[(-72, 0, 80), (125, 0, 80)]),
}
for _name, _row in PROPS.items():
    _row['mesh'] = _name.replace('BP_', 'SM_')
    _row['remnant'] = _name.replace('BP_KU_', 'BP_KU_Remnant_')
    _row['area'] = 'RTS_NavArea_BlockCharLight' if _row['rule'] == MEDIUM else 'RTS_NavArea_BlockChar'
NAV_BOTTOM, NAV_TOP, NAV_MIN_HALF = -60.0, 125.0, 25.0      # deep: the ground under an 8 m frame is not flat


def nav_boxes(row, mesh):
    """Hard blocks in mesh space: one per hull, or one over the footprint of all hulls."""
    hulls = cb.hull_points(mesh)
    if not hulls:
        raise RuntimeError(row['mesh'] + ': no hulls to build the navigation from')
    groups = hulls if row.get('walls') else [[p for h in hulls for p in h]]
    out = []
    for points in groups:
        cx, cy, hu, hv, angle = cb.min_area_rect(points)
        out.append(dict(cx=cx, cy=cy, hu=max(hu, NAV_MIN_HALF), hv=max(hv, NAV_MIN_HALF), yaw=angle * 57.29578, z0=NAV_BOTTOM, z1=NAV_TOP))
    return out


def nav_names(count):
    return ['NavBlock'] + ['NavBlock_%02d' % i for i in range(1, count)]


def build_crushable(name, row, parent):
    bp = kb.get_or_create(name, parent.generated_class())
    mesh, sound, area = kb.mesh(row['mesh']), kb.cue(row['cue']), cb.nav_area_class(row['area'])
    boxes = nav_boxes(row, mesh)
    named = cb._named(bp)
    for extra in sorted(n for n in named if n.startswith('NavBlock_') and n not in nav_names(len(boxes))):
        cb.SDS.delete_subobject(named['__actor__'][0], named[extra][0], bp)
    for extra in nav_names(len(boxes)):
        if extra not in named:
            cb._add_component(bp, named['__root__'][0], unreal.BoxComponent, extra)
    named = cb._named(bp)
    kb.setup_crush_mesh(cb._own(bp, named, 'MainMesh'), mesh)
    for part, box in zip(nav_names(len(boxes)), boxes):
        cb.setup_nav_box(cb._own(bp, named, part), box, area)
    kb.setup_holes(cb._own(bp, named, 'WallHoleDamage'), 'MainMesh', row, sound)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    for key, value in class_defaults(row, sound).items():
        cdo.set_editor_property(key, value)
    kb.compile_and_save(bp)
    return dict(cue=sound.get_name(), rule=row['rule'], health=row['health'],
                nav=[[round(b[k]) for k in ('cx', 'cy', 'hu', 'hv', 'yaw')] for b in boxes])


def class_defaults(row, sound):
    return {
        'health': float(row['health']), 'damage_reduction': float(row['dr']),
        'aim_offset_points': [unreal.Vector(*(float(v) for v in p)) for p in row['aim']],
        'CrushDestructionType': getattr(unreal.CrushDestructionType, row['rule']),
        'CrushTipSpeedScale': row['tip'], 'CrushSinkDeltaZ': float(row['sink']), 'CrushSinkTime': row['time'], 'CrushSound': sound,
        'vertical_collapse_remnant_class': kb.load(kb.bp_path(row['remnant'])).generated_class(),
    }


def run():
    report, problems = {}, []
    try:
        parent = kb.load(kb.CRUSH_BASE)
        dirty, before = kb.dirty_packages(), kb.base_snapshot()
        for name, row in REMNANTS.items():
            kb.build_remnant(name, row)
        for name, row in PROPS.items():
            report[name] = build_crushable(name, row, parent)
        if kb.base_snapshot() != before:
            problems.append('A BERLIN BASE BLUEPRINT CHANGED IN MEMORY: do not save it, restart the editor')
        new_dirty = sorted(kb.dirty_packages() - dirty)
        if new_dirty:
            problems.append('unsaved packages left by this run: ' + ', '.join(new_dirty))
    except Exception as error:  # noqa: BLE001
        print(traceback.format_exc())
        problems.append(repr(error))
    os.makedirs(os.path.dirname(REPORT), exist_ok=True)
    json.dump({'props': report, 'problems': problems}, open(REPORT, 'w'), indent=1, default=str)
    for name, row in report.items():
        print('  %-22s %s' % (name, row))
    print('RESULT ku_dest_blueprints_r2 ' + ('OK' if not problems else 'FAIL ' + '; '.join(problems)[:1500]))
    return not problems


if __name__ != 'ku_dest_blueprints_r2':      # run when exec'd; not when ku_dest_check_r2.py imports the tables
    run()
