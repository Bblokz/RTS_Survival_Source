"""Kursk destructible props, step 3 of 3: reads back everything the first two steps made. Changes and saves nothing.
Runs INSIDE the editor. Checks textures, materials, meshes (bounds, hulls, LODs), Blueprint parents, class defaults,
components, references, and which crush cue each Blueprint got.
Last line: RESULT ku_dest_check OK | FAIL <why>
"""
import importlib
import sys
import traceback

import unreal

_folder = 'D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps/Kursk/Destructibles'
if _folder not in sys.path:
    sys.path.insert(0, _folder)
import ku_dest_blueprints as kb  # noqa: E402

importlib.reload(kb)
src, cb = kb.src, kb.cb


def close(a, b):
    return abs(float(a) - float(b)) < 0.01


def name_of(asset):
    return asset.get_name() if asset else None


def check_values(name, cdo, wanted, bad):
    for key, want in wanted.items():
        got = cdo.get_editor_property(key)
        if isinstance(want, (bool, int, float)):
            same = close(got, want)
        elif isinstance(want, list):
            same = len(list(got)) == len(want)
        elif isinstance(want, unreal.Vector):
            same = close(got.x, want.x) and close(got.y, want.y) and close(got.z, want.z)
        elif isinstance(want, unreal.LinearColor):
            same = close(got.r, want.r) and close(got.g, want.g) and close(got.b, want.b)
        else:
            same = got == want
        if not same:
            bad.append(f'{name}: {key} is {got}, expected {want}')


def check_holes(name, comp, row, mesh_component, bad):
    if [name_of(m) for m in comp.get_editor_property('DamagedMaterials')] != [src.HOLES_INSTANCE.rsplit('/', 1)[1]]:
        bad.append(name + ': DamagedMaterials')
    if [name_of(m) for m in comp.get_editor_property('DebrisMeshes')] != [src.asset_name(n) for n in row['debris']]:
        bad.append(name + ': DebrisMeshes')
    if str(comp.get_editor_property('WallMeshComponentName')) != mesh_component:
        bad.append(name + ': WallMeshComponentName')
    if comp.get_editor_property('CollapseSettings').get_editor_property('collapse_into_chunks_on_death'):
        bad.append(name + ': collapse_into_chunks_on_death must be off')


def check_blueprint(name, row, base_path, bad):
    path = kb.bp_path(name)
    if not kb.EAL.does_asset_exist(path):
        bad.append(name + ': missing')
        return
    bp, base = kb.load(path), kb.load(base_path)
    if not unreal.MathLibrary.class_is_child_of(bp.generated_class(), base.generated_class()):
        bad.append(name + ': wrong parent')
    try:
        status = str(bp.get_editor_property('status'))
    except Exception:  # noqa: BLE001
        status = 'not readable from Python: look for "LogBlueprint: Error" in the log'
    if 'ERROR' in status.upper() and 'READABLE' not in status.upper():
        bad.append(f'{name}: compile status {status}')
    cdo, named = unreal.get_default_object(bp.generated_class()), cb._named(bp)
    crush = base_path == kb.CRUSH_BASE
    mesh_name = 'MainMesh' if crush else 'StaticMesh'
    nav_name = 'NavBlock' if crush else 'NavBlock_00'
    for part in (mesh_name, nav_name, 'WallHoleDamage'):
        if part not in named:
            bad.append(f'{name}: component {part} missing')
            return
    # inherited components: the child's own override (it exists, step 2 made it), as furniture current_state reads it
    comp, nav, holes = (cb._own(bp, named, part) if crush else kb.SDL.get_object(named[part][1])
                        for part in (mesh_name, nav_name, 'WallHoleDamage'))
    if name_of(comp.get_editor_property('static_mesh')) != src.asset_name(row['mesh']):
        bad.append(f'{name}: mesh {name_of(comp.get_editor_property("static_mesh"))}')
    channel, response = unreal.CollisionChannel, unreal.CollisionResponseType
    if comp.get_collision_response_to_channel(channel.ECC_PROJECTILE) != response.ECR_BLOCK:
        bad.append(name + ': does not block projectiles')
    if crush and comp.get_collision_response_to_channel(channel.ECC_PLAYER_OBJ) != response.ECR_OVERLAP:
        bad.append(name + ': does not overlap player vehicles, cannot be crushed')
    area = nav.get_editor_property('area_class_override')
    want_area = row['area'] + '_C' if crush else 'NavArea_Null'
    if name_of(area) != want_area:
        bad.append(f'{name}: nav area {name_of(area)}, expected {want_area}')
    check_holes(name, holes, row, mesh_name, bad)
    sound = kb.cue(row['cue'])
    wanted = dict(health=row['health'], damage_reduction=row['dr'])
    if crush:
        wanted.update(CrushTipSpeedScale=row['tip'], CrushSinkDeltaZ=row['sink'], CrushSinkTime=row['time'],
                      CrushSound=sound, CrushDestructionType=getattr(unreal.CrushDestructionType, row['rule']))
    else:
        wanted.update(kb.death_values(row, sound))
        tags = [str(t) for t in nav.get_editor_property('component_tags')]
        if ('RemnantNav' in tags) != row['leave']:
            bad.append(f'{name}: nav tags {tags}')
    check_values(name, cdo, wanted, bad)
    remnant = cdo.get_editor_property('vertical_collapse_remnant_class')
    want_remnant = row['remnant'] + '_C' if row['remnant'] else None
    if name_of(remnant) != want_remnant:
        bad.append(f'{name}: remnant class {name_of(remnant)}, expected {want_remnant}')
    first = kb.CUES[row['cue']][0].rsplit('/', 1)[1]
    print('  %-26s %s, cue %s%s, status %s' % (name, base_path.rsplit('/', 1)[1], sound.get_name(),
                                               '' if sound.get_name() == first else ' (FALLBACK, wanted %s)' % first, status))


def run():
    bad = []
    try:
        for texture, (is_srgb, _) in src.TEXTURE_SETUP.items():
            tex = kb.load(src.TEXTURES + '/' + texture)
            if bool(tex.get_editor_property('srgb')) != is_srgb:
                bad.append(texture + ': sRGB flag')
        holes = kb.load(src.HOLES_INSTANCE)
        parent = holes.get_editor_property('parent')
        if name_of(parent) != 'M_KU_Destructible_WallHoles' or \
                parent.get_editor_property('blend_mode') != unreal.BlendMode.BLEND_MASKED:
            bad.append('hole material: parent ' + str(name_of(parent)))
        table = src.pieces()
        for name, row in table.items():
            if not kb.EAL.does_asset_exist(src.mesh_path(name)):
                bad.append(name + ': mesh missing')
                continue
            problems, info = src.check_mesh(row, kb.load(src.mesh_path(name)))
            bad += [f'{name}: {p}' for p in problems]
            print('  %-30s LOD triangles %s, hulls %s' % (name, info['triangles'], info['hulls']))
        for name, row in kb.REMNANTS.items():
            if not kb.EAL.does_asset_exist(kb.bp_path(name)):
                bad.append(name + ': missing')
                continue
            named = cb._named(kb.load(kb.bp_path(name)))
            comp = kb.SDL.get_object(named['StaticMesh'][1])
            if name_of(comp.get_editor_property('static_mesh')) != src.asset_name(row['mesh']):
                bad.append(name + ': mesh')
            if row['puff'] and ('Puff' not in named or name_of(kb.SDL.get_object(named['Puff'][1]).get_editor_property(
                    'asset')) != row['puff'].rsplit('/', 1)[1]):
                bad.append(name + ': puff')
        for name, row in kb.CRUSHABLES.items():
            check_blueprint(name, row, kb.CRUSH_BASE, bad)
        for name, row in kb.OBSTACLES.items():
            check_blueprint(name, row, kb.RUIN_BASE, bad)
    except Exception as error:  # noqa: BLE001
        print(traceback.format_exc())
        bad.append(repr(error))
    print('RESULT ku_dest_check ' + ('OK' if not bad else 'FAIL ' + '; '.join(bad)[:2000]))
    return not bad


run()
