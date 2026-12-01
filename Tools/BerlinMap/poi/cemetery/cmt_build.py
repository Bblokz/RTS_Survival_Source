"""Ger_Berlin cemetery POI: import the 10 SM_CMT_* cover meshes and build one natural-cover Blueprint per piece.

Headless (never in the owner's editor):
  UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file> -unattended -nosplash -nullrhi
      -DisablePlugins=Fab,BpGeneratorUltimate
Reuses the Berlin rubble-cover builder (Source/Tools/BerlinMap/ruinkit/cover_build.py) helper by helper: legacy FBX
import with UCX, kit materials, sockets, nav boxes from the hulls, BP children of BP_BerlinCover_Base (which carries the
crush graph: Crushable / CrushDestructionType / sink), hole component with the kit debris. Idempotent; never deletes a
Blueprint; never touches BP_BerlinCover_Base or BP_NaturalCover (checked).

Source: D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinCemetery/Model (gen_cemetery.py).
Meshes:     /Game/RTS_Survival/Blueprints/Environment/Berlin/Cemetery/Meshes/SM_CMT_<NN>_<Name>
Blueprints: /Game/RTS_Survival/Blueprints/Environment/Berlin/Cemetery/BP_CMT_<NN>_<Name>
Report:     Saved/BerlinPOI/cemetery/build_report.json
"""
import importlib
import json
import os
import sys

import unreal

sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/ruinkit')
import cover_build as cb  # noqa: E402

importlib.reload(cb)

MODEL = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinCemetery/Model/'
HOME = '/Game/RTS_Survival/Blueprints/Environment/Berlin/Cemetery'
MESHES = HOME + '/Meshes'
BASE = '/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Cover/BP_BerlinCover_Base'
REPORT = 'D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/cemetery/build_report.json'
PREFIX = 'SM_CMT_'
NAV_BOX_FLOOR = -30.0

# suffix -> (health, damage reduction, crush rule or None). Headstones go under any vehicle, family stones under
# medium / heavy, the obelisk and the collapsed mausoleum only under heavy tanks; buildings are not crushable.
PIECES = {
    '01_HeadstoneRow': (500, 5, 'ANY_TANK'), '02_HeadstonePair': (450, 5, 'ANY_TANK'),
    '03_FamilyStele': (900, 8, 'MEDIUM_OR_HEAVY_TANK'), '04_WalledPlot': (1300, 8, 'MEDIUM_OR_HEAVY_TANK'),
    '05_ToppledStones': (500, 5, 'ANY_TANK'), '06_Obelisk': (2200, 10, 'HEAVY_TANK'),
    '07_MausoleumGable': (4500, 15, None), '08_MausoleumFlat': (3800, 15, None),
    '09_MausoleumRuin': (2500, 10, 'HEAVY_TANK'), '10_Chapel': (9000, 15, None),
}


def import_mesh(name):
    cb.MODEL = MODEL
    cb.MESHES = MESHES
    cb.import_mesh(name)


def finish_mesh(name, sockets):
    cb.MESHES = MESHES
    return cb.finish_mesh(name, sockets)


def get_or_create_blueprint(name, base):
    path = f'{HOME}/{name}'
    if cb.EAL.does_asset_exist(path):
        bp = unreal.load_asset(path)
        if not unreal.MathLibrary.class_is_child_of(bp.generated_class(), base.generated_class()):
            raise RuntimeError(f'{name} exists but is not a child of BP_BerlinCover_Base')
        return bp, False
    factory = unreal.BlueprintFactory()
    factory.set_editor_property('parent_class', base.generated_class())
    bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, HOME, unreal.Blueprint, factory)
    if bp is None:
        raise RuntimeError('could not create ' + path)
    return bp, True


def build_one(suffix, mesh, hulls, boxes, pieces, base):
    """cover_build.build_one with the cemetery names, table and folder."""
    name = 'BP_CMT_' + suffix
    health, reduction, rule = PIECES[suffix]
    bp, created = get_or_create_blueprint(name, base)
    named = cb._named(bp)
    if 'MainMesh' not in named or 'HealthComp' not in named or '__root__' not in named:
        raise RuntimeError(f'{name}: inherited MainMesh / HealthComp / root missing: {list(named)}')
    if 'WallHoleDamage' not in named:
        cb._add_component(bp, named['__actor__'][0], unreal.WallHoleDamageComponent, 'WallHoleDamage')
    existing = sorted(n for n in named if n.startswith('NavBlock_'))
    for extra in existing[len(boxes):]:
        cb.SDS.delete_subobject(named['__actor__'][0], named[extra][0], bp)
    for index in range(len(existing), len(boxes)):
        cb._add_component(bp, named['__root__'][0], unreal.BoxComponent, 'NavBlock_%02d' % index)
    named = cb._named(bp)
    cb.setup_mesh_template(cb._own(bp, named, 'MainMesh'), mesh)
    cb.setup_health_template(cb._own(bp, named, 'HealthComp'), health, reduction)
    if not cb.base_has_crush_graph(base):
        raise RuntimeError('BP_BerlinCover_Base lost its crush variables')
    area = cb.nav_area_class(cb.CRUSH_NAV_AREA[rule]) if rule else None
    cb.setup_holes_template(cb._own(bp, named, 'WallHoleDamage'), pieces, collapse_on_death=rule is None)
    for index, box in enumerate(boxes):
        cb.setup_nav_box(cb._own(bp, named, 'NavBlock_%02d' % index), box, area)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    aims = cb.aim_points(hulls)
    cdo.set_editor_property('aim_offset_points', aims)
    cdo.set_editor_property('health', float(health))
    sink = cb.setup_crush_defaults(cdo, rule, mesh)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    saved = cb.EAL.save_loaded_asset(bp, False)
    return dict(blueprint=bp.get_path_name(), created=created, saved=bool(saved), health=health, crush=rule,
                crush_nav_area=cb.CRUSH_NAV_AREA[rule] if rule else 'NavArea_Null', crush_sink_cm=sink,
                damage_reduction=reduction,
                nav_boxes=[[round(b['cx']), round(b['cy']), round(b['hu']), round(b['hv']), round(b['yaw'], 1),
                            round(b['z0']), round(b['z1'])] for b in boxes], aims=[[a.x, a.y, a.z] for a in aims])


def run(only=None, import_meshes=True):
    sockets_by_mesh = json.load(open(MODEL + 'cmt_sockets.json'))
    report = {'pieces': {}, 'errors': []}
    before = cb.parent_snapshot()
    base = unreal.load_asset(BASE)
    base_before = cb.base_has_crush_graph(base)
    pieces = cb.debris_meshes()
    names = [n for n in sockets_by_mesh if not only or n[len(PREFIX):] in only]
    if import_meshes:
        unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
        try:
            for name in names:
                import_mesh(name)
        finally:
            unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
    for name in names:
        suffix = name[len(PREFIX):]
        try:
            mesh = finish_mesh(name, sockets_by_mesh[name]) if import_meshes else unreal.load_asset(MESHES + '/' + name)
            mesh.set_editor_property('light_map_coordinate_index', 1)
            hulls = cb.hull_points(mesh)
            boxes = cb.nav_boxes(hulls)
            for nb in boxes:       # a box that starts up on a plinth floats over the navmesh: reach down to the ground
                nb['z0'] = min(nb['z0'], NAV_BOX_FLOOR)
            socks, bad = cb.check_sockets(mesh, hulls, boxes)
            box = mesh.get_bounding_box()
            info = dict(mesh=mesh.get_path_name(), hulls=len(hulls), sockets=socks, bad_sockets=bad,
                        bounds=[round(v) for v in (box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z)],
                        materials=[mesh.get_material(i).get_name() for i in range(mesh.get_num_sections(0) and 2)])
            if bad:
                report['errors'].append(f'{suffix}: bad sockets {bad}')
            info.update(build_one(suffix, mesh, hulls, boxes, pieces, base))
            report['pieces'][suffix] = info
            cb.log(f'CMT {suffix}: hulls {len(hulls)} boxes {len(boxes)} bad {bad} saved {info["saved"]}')
        except Exception as error:  # noqa: BLE001
            report['errors'].append(f'{suffix}: {error!r}')
            cb.log(f'CMT {suffix}: ERROR {error!r}')
    after = cb.parent_snapshot()
    report['natural_cover_master_unchanged'] = before == after
    report['base_crush_graph_kept'] = base_before and cb.base_has_crush_graph(base)
    os.makedirs(os.path.dirname(REPORT), exist_ok=True)
    with open(REPORT, 'w') as handle:
        json.dump(report, handle, indent=1)
    cb.log(f'CMT done: {len(report["pieces"])} pieces, errors {report["errors"]}')
    return report


if __name__ == '__main__':
    run(import_meshes=os.environ.get('CMT_IMPORT', '1') != '0')
