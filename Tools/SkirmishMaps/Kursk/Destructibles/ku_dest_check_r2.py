"""Kursk destructible props, second set, step 3 of 3: reads back everything the first two steps made. Changes and saves nothing.
Runs INSIDE the editor. Checks textures, materials, meshes (bounds, hulls, LODs), Blueprint parents, class defaults, components,
navigation boxes (count, area, free door of the log frame), remnants, and which crush cue each Blueprint got; also that the first
set still uses its own material. Last line: RESULT ku_dest_check_r2 OK | FAIL <why>
"""
import importlib
import sys
import traceback

import unreal

_folder = 'D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps/Kursk/Destructibles'
if _folder not in sys.path:
    sys.path.insert(0, _folder)
import ku_dest_blueprints_r2 as b2  # noqa: E402

importlib.reload(b2)
kb, cb, src = b2.kb, b2.cb, b2.kb.src


def name_of(asset):
    return asset.get_name() if asset else None


def same(got, want):
    if isinstance(want, (bool, int, float)):
        return abs(float(got) - float(want)) < 0.01
    if isinstance(want, list):
        got = list(got)
        return len(got) == len(want) and all(abs(a.x - b.x) + abs(a.y - b.y) + abs(a.z - b.z) < 0.1 for a, b in zip(got, want))
    return got == want


def check_material(bad):
    for texture, (is_srgb, compression) in src.TEXTURE_SETUP.items():
        tex = kb.load(src.TEXTURES + '/' + texture)
        if bool(tex.get_editor_property('srgb')) != is_srgb or tex.get_editor_property('compression_settings') != compression:
            bad.append(texture + ': sRGB flag or compression')
    used = {t.get_name() for t in unreal.MaterialEditingLibrary.get_used_textures(kb.load(src.MASTER))}
    if not set(src.TEXTURE_SETUP) <= used:
        bad.append(f'{name_of(kb.load(src.MASTER))} uses {sorted(used)}')
    parent = kb.load(src.HOLES_INSTANCE).get_editor_property('parent')
    if name_of(parent) != 'M_' + b2.r2.NAME + '_WallHoles' or parent.get_editor_property('blend_mode') != unreal.BlendMode.BLEND_MASKED:
        bad.append('hole material: parent ' + str(name_of(parent)))
    first = unreal.load_asset(src.MESHES + '/SM_KU_WattleFence')
    if first and name_of(first.get_material(0)) != 'MI_KU_Destructible':
        bad.append('the first set lost its material: ' + str(name_of(first.get_material(0))))


def check_remnant(name, row, bad):
    if not kb.EAL.does_asset_exist(kb.bp_path(name)):
        bad.append(name + ': missing')
        return
    named = cb._named(kb.load(kb.bp_path(name)))
    comp = kb.SDL.get_object(named['StaticMesh'][1])
    if name_of(comp.get_editor_property('static_mesh')) != src.asset_name(row['mesh']):
        bad.append(name + ': mesh')
    if comp.get_collision_enabled() != unreal.CollisionEnabled.NO_COLLISION or comp.get_editor_property('can_ever_affect_navigation'):
        bad.append(name + ': must not collide or block navigation')
    if 'Puff' not in named or name_of(kb.SDL.get_object(named['Puff'][1]).get_editor_property('asset')) != row['puff'].rsplit('/', 1)[1]:
        bad.append(name + ': puff')


def check_nav(name, row, bp, named, bad):
    boxes = b2.nav_boxes(row, kb.mesh(row['mesh']))
    want, have = b2.nav_names(len(boxes)), sorted(n for n in named if n.startswith('NavBlock'))
    if have != sorted(want):
        bad.append(f'{name}: nav boxes {have}, expected {want}')
        return []
    rects = []
    for part, box in zip(want, boxes):
        comp = cb._own(bp, named, part)
        if name_of(comp.get_editor_property('area_class_override')) != row['area'] + '_C':
            bad.append(f'{name}.{part}: nav area {name_of(comp.get_editor_property("area_class_override"))}')
        if not comp.get_editor_property('dynamic_obstacle') or comp.get_collision_enabled() != unreal.CollisionEnabled.NO_COLLISION:
            bad.append(f'{name}.{part}: must be a dynamic obstacle without collision')
        at, half = comp.get_editor_property('relative_location'), comp.get_editor_property('box_extent')
        if abs(at.x - box['cx']) + abs(at.y - box['cy']) + abs(half.x - box['hu']) + abs(half.y - box['hv']) > 0.5:
            bad.append(f'{name}.{part}: box at {at}, extent {half}, expected {box}')
        rects.append((at.x, at.y, half.x, half.y))
    if row.get('walls'):
        # 60 cm = character radius plus a nav cell: the middle of the door, the way in and a ring round the stove must be free
        for x, y in [(372, 0), (430, 0), (280, 0)] + [(sx * 210, sy * 170) for sx in (-1, 0, 1) for sy in (-1, 1)] + [(-230, 0), (230, 0)]:
            near = [r for r in rects if abs(x - r[0]) < r[2] + 60 and abs(y - r[1]) < r[3] + 60]
            if near:
                bad.append(f'{name}: ({x}, {y}) is blocked by {near}')
    return rects


def check_prop(name, row, bad):
    if not kb.EAL.does_asset_exist(kb.bp_path(name)):
        bad.append(name + ': missing')
        return
    bp, parent = kb.load(kb.bp_path(name)), kb.load(kb.CRUSH_BASE)
    if not unreal.MathLibrary.class_is_child_of(bp.generated_class(), parent.generated_class()):
        bad.append(name + ': wrong parent')
    try:
        status = str(bp.get_editor_property('status'))
    except Exception:  # noqa: BLE001
        status = 'not readable from Python: look for "LogBlueprint: Error" in the log'
    if 'ERROR' in status.upper() and 'READABLE' not in status.upper():
        bad.append(f'{name}: compile status {status}')
    named = cb._named(bp)
    for part in ('MainMesh', 'NavBlock', 'WallHoleDamage'):
        if part not in named:
            bad.append(f'{name}: component {part} missing')
            return
    comp, wounds = cb._own(bp, named, 'MainMesh'), cb._own(bp, named, 'WallHoleDamage')
    if name_of(comp.get_editor_property('static_mesh')) != src.asset_name(row['mesh']):
        bad.append(f'{name}: mesh {name_of(comp.get_editor_property("static_mesh"))}')
    ch, answer = unreal.CollisionChannel, unreal.CollisionResponseType
    if comp.get_collision_response_to_channel(ch.ECC_PROJECTILE) != answer.ECR_BLOCK:
        bad.append(name + ': does not block projectiles')
    if any(comp.get_collision_response_to_channel(c) != answer.ECR_OVERLAP for c in (ch.ECC_PLAYER_OBJ, ch.ECC_ENEMY_OBJ)) or \
            not comp.get_editor_property('generate_overlap_events'):
        bad.append(name + ': does not overlap vehicles, cannot be crushed')
    if comp.get_editor_property('can_ever_affect_navigation'):
        bad.append(name + ': the mesh itself blocks navigation')
    if [name_of(m) for m in wounds.get_editor_property('DamagedMaterials')] != [src.HOLES_INSTANCE.rsplit('/', 1)[1]]:
        bad.append(name + ': DamagedMaterials')
    if [name_of(m) for m in wounds.get_editor_property('DebrisMeshes')] != [src.asset_name(n) for n in row['debris']]:
        bad.append(name + ': DebrisMeshes')
    if str(wounds.get_editor_property('WallMeshComponentName')) != 'MainMesh':
        bad.append(name + ': WallMeshComponentName')
    if wounds.get_editor_property('CollapseSettings').get_editor_property('collapse_into_chunks_on_death'):
        bad.append(name + ': collapse_into_chunks_on_death must be off')
    rects = check_nav(name, row, bp, named, bad)
    cdo, sound = unreal.get_default_object(bp.generated_class()), kb.cue(row['cue'])
    for key, want in b2.class_defaults(row, sound).items():
        got = cdo.get_editor_property(key)
        if not same(got, want):
            bad.append(f'{name}: {key} is {got}, expected {want}')
    first = kb.CUES[row['cue']][0].rsplit('/', 1)[1]
    print('  %-22s %s, %d nav boxes %s, cue %s%s, status %s' % (name, row['rule'], len(rects), row['area'], sound.get_name(),
          '' if sound.get_name() == first else ' (FALLBACK, wanted %s)' % first, status))


def run():
    bad = []
    try:
        check_material(bad)
        for name, row in src.pieces().items():
            if not kb.EAL.does_asset_exist(src.mesh_path(name)):
                bad.append(name + ': mesh missing')
                continue
            problems, info = src.check_mesh(row, kb.load(src.mesh_path(name)))
            bad += [f'{name}: {p}' for p in problems]
            print('  %-34s LOD triangles %s, hulls %s' % (name, info['triangles'], info['hulls']))
        for name, row in b2.REMNANTS.items():
            check_remnant(name, row, bad)
        for name, row in b2.PROPS.items():
            check_prop(name, row, bad)
    except Exception as error:  # noqa: BLE001
        print(traceback.format_exc())
        bad.append(repr(error))
    print('RESULT ku_dest_check_r2 ' + ('OK' if not bad else 'FAIL ' + '; '.join(bad)[:2000]))
    return not bad


run()
