"""Director of Shield banners on Ger_Berlin, headless (no GPU):

    UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript
        -script="<this file> [--dry|--verify]" -nullrhi -unattended -DisablePlugins=Fab,BpGeneratorUltimate

Default: load Ger_Berlin, refuse if a landscape bakes WPO into collision (commandlet PreSave crash), RebuildNavigation,
portico path checks per nav data, place the banners (ue_reichstag_banners_place.place), ground/prop checks,
RebuildNavigation + path checks again, save. --dry: everything but the save. --verify: fresh load, count the RT_Banner
actors, rebuild nav, path checks; no save.
Writes Saved/BerlinReichstagBanners/fit/commandlet_report.json and RTB lines in the log. Back up the umap first.
"""
import json
import math
import os
import sys
import traceback

import unreal

MAP = '/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin'
HERE = 'D:/UE5Projects/RTS_Survival/Source/Tools/ReichstagRuin'
REPORT = 'D:/UE5Projects/RTS_Survival/Saved/BerlinReichstagBanners/fit/commandlet_report%s.json' % (
    '_verify' if '--verify' in sys.argv else '')
DRY = '--dry' in sys.argv
R = {'steps': []}


def log(*a):
    s = ' '.join(str(x) for x in a)
    R['steps'].append(s)
    unreal.log('RTB ' + s)


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def eas():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def ruin_frame():
    ruin = [a for a in eas().get_all_level_actors() if a.get_actor_label() == 'POI_ReichstagRuin'][0]
    return ruin.get_actor_transform()


def bl_to_world(T, x, y, z=0.0):
    """Kit Assembly frame (Blender metres) -> world cm."""
    return T.transform_location(unreal.Vector(x * 100.0, -y * 100.0, z * 100.0))


def rebuild_nav():
    unreal.SystemLibrary.execute_console_command(world(), 'RebuildNavigation')
    building = unreal.NavigationSystemV1.get_navigation_system(world()).is_navigation_being_built(world())
    log('RebuildNavigation done, still building:', building)
    return building


def nav_datas():
    return [a for a in eas().get_all_level_actors() if isinstance(a, unreal.RecastNavMesh)]


def portico_paths(tag):
    """Paths from the square in front of the portico into the courtyard, through the 8 m gate, for every nav data."""
    T = ruin_frame()
    nav = unreal.NavigationSystemV1
    w = world()
    out = {}
    a = bl_to_world(T, 0.0, -60.0)
    b = bl_to_world(T, 0.0, -27.0)
    gate = bl_to_world(T, 0.0, -38.0)
    for nd in nav_datas():
        rec = {}
        qa = nav.project_point_to_navigation(w, a, nd, None, unreal.Vector(400, 400, 3000))
        qb = nav.project_point_to_navigation(w, b, nd, None, unreal.Vector(400, 400, 3000))
        rec['a_on_nav'], rec['b_on_nav'] = qa is not None, qb is not None
        if qa is not None and qb is not None:
            path = nav.find_path_to_location_synchronously(w, qa, qb, nd)
            if path and path.is_valid():
                pts = path.get_editor_property('path_points')
                rec['partial'] = bool(path.is_partial())
                rec['path_m'] = round(sum(math.hypot(p2.x - p1.x, p2.y - p1.y) for p1, p2 in zip(pts, pts[1:])) / 100, 1)
                rec['straight_m'] = round(math.hypot(qa.x - qb.x, qa.y - qb.y) / 100, 1)
                # closest approach to the gate centre (path through the portico gate stays within ~4 m)
                best = 1e9
                for p1, p2 in zip(pts, pts[1:]):
                    for k in range(11):
                        t = k / 10
                        best = min(best, math.hypot(p1.x + (p2.x - p1.x) * t - gate.x, p1.y + (p2.y - p1.y) * t - gate.y))
                rec['gate_dist_m'] = round(best / 100, 2)
            else:
                rec['path'] = None
        out[nd.get_actor_label()] = rec
    log('portico paths', tag, json.dumps(out))
    return out


def landscape_z(x, y, ignore):
    hits = unreal.SystemLibrary.line_trace_multi(world(), unreal.Vector(x, y, 20000), unreal.Vector(x, y, -20000),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, ignore,
                                                 unreal.DrawDebugTrace.NONE, True)
    for h in hits or []:
        t = h.to_tuple()
        if t[9] is not None and isinstance(t[9], unreal.LandscapeProxy):
            return t[4].z
    return None


def checks(placed):
    """Hem height above the landscape and other actors inside each banner's volume."""
    all_actors = eas().get_all_level_actors()
    T = ruin_frame()
    c = T.translation
    near = [a for a in all_actors if not isinstance(a, unreal.LandscapeProxy)
            and math.hypot(a.get_actor_location().x - c.x, a.get_actor_location().y - c.y) < 9000]
    out = {}
    for label, act in placed.items():
        o, e = act.get_actor_bounds(False)
        oo, ee = (o.x, o.y, o.z), (e.x, e.y, e.z)
        hem_z = o.z - e.z
        gz = landscape_z(o.x, o.y, near)
        others = []
        for a in near:
            l = a.get_actor_label()
            if l.startswith('RT_Banner') or l == 'POI_ReichstagRuin':
                continue
            ao, ae = a.get_actor_bounds(False)
            ao, ae = (ao.x, ao.y, ao.z), (ae.x, ae.y, ae.z)
            if ae[0] <= 0 and ae[1] <= 0 and ae[2] <= 0:
                continue
            if all(abs(ao[i] - oo[i]) <= ae[i] + ee[i] + 30 for i in range(3)):
                others.append((l, a.get_class().get_name()))
        out[label] = {'hem_z': round(hem_z), 'landscape_z': None if gz is None else round(gz),
                      'hem_above_ground_m': None if gz is None else round((hem_z - gz) / 100, 2), 'overlapping_actors': others}
        log('check', label, json.dumps(out[label]))
    return out


def props_check():
    """Visible primitive-component bounds of other actors against each banner/bracket component's bounds
    (actor bounds of the BER_/DET_ destructibles include an empty GeometryCollection at the world origin)."""
    T = ruin_frame()
    c0 = T.translation
    mine, others = [], []
    for a in eas().get_all_level_actors():
        if isinstance(a, unreal.LandscapeProxy):
            continue
        l = a.get_actor_label()
        if l == 'POI_ReichstagRuin':
            continue
        loc = a.get_actor_location()
        if math.hypot(loc.x - c0.x, loc.y - c0.y) > 9000:
            continue
        for c in a.get_components_by_class(unreal.PrimitiveComponent):
            if not c.is_visible():
                continue
            o, e, _r = unreal.SystemLibrary.get_component_bounds(c)
            if e.x <= 1 and e.y <= 1 and e.z <= 1:
                continue
            (mine if l.startswith('RT_Banner') else others).append((l, c.get_class().get_name(), (o.x, o.y, o.z), (e.x, e.y, e.z)))
    hits = {}
    for l, _c, o, e in mine:
        for l2, c2, o2, e2 in others:
            if all(abs(o[i] - o2[i]) <= e[i] + e2[i] for i in range(3)):
                hits.setdefault(l, []).append((l2, c2))
    log('props (component bounds)', json.dumps(hits))
    return hits


def main():
    unreal.EditorLoadingAndSavingUtils.load_map(MAP)
    lands = [a for a in eas().get_all_level_actors() if isinstance(a, unreal.LandscapeProxy)]
    bakes = [l.get_editor_property('bake_material_position_offset_into_collision') for l in lands]
    log('landscape proxies', len(lands), 'bake flags', bakes)
    if any(bakes):
        raise RuntimeError('a landscape bakes WPO into collision: a commandlet save would crash')
    if '--verify' in sys.argv:
        labels = sorted(a.get_actor_label() for a in eas().get_all_level_actors() if a.get_actor_label().startswith('RT_Banner'))
        R['banner_actors'] = labels
        log('RT_Banner actors in saved map', len(labels), labels)
        for a in eas().get_all_level_actors():
            if a.get_actor_label().startswith('RT_Banner_'):
                c = a.static_mesh_component
                p = a.get_actor_location()
                log('saved', a.get_actor_label(), [round(p.x), round(p.y), round(p.z)], round(a.get_actor_rotation().yaw, 2),
                    round(a.get_actor_scale3d().x, 3), str(a.get_folder_path()), c.get_collision_enabled(),
                    c.get_editor_property('can_ever_affect_navigation'), c.get_editor_property('receives_decals'),
                    c.get_material(0).get_name(), c.get_material(1).get_name())
        R['props_verify'] = props_check()
        rebuild_nav()
        R['paths_verify'] = portico_paths('verify')
        return
    rebuild_nav()
    R['paths_before'] = portico_paths('before')
    ns = {'NO_AUTORUN': True, '__name__': 'ue_reichstag_banners_place'}
    exec(compile(open(os.path.join(HERE, 'ue_reichstag_banners_place.py')).read(), 'place', 'exec'), ns)
    placed = ns['place'](log=log)
    R['checks'] = checks(placed)
    building = rebuild_nav()
    R['paths_after'] = portico_paths('after')
    if DRY:
        log('dry run: not saved')
        return
    if building:
        raise RuntimeError('navigation still building: not saving')
    for k, v in R['paths_after'].items():
        before = R['paths_before'].get(k, {})
        if before.get('path_m') is not None and (v.get('path_m') is None or v.get('partial') != before.get('partial')
                                                  or abs(v['path_m'] - before['path_m']) > 2.0):
            raise RuntimeError('portico path changed for %s: %s -> %s' % (k, before, v))
    ok = unreal.EditorLoadingAndSavingUtils.save_map(world(), MAP)
    R['saved'] = bool(ok)
    log('saved', ok)


try:
    main()
except Exception:
    log('FAIL', traceback.format_exc())
finally:
    with open(REPORT, 'w') as h:
        json.dump(R, h, indent=1, default=str)
    log('DONE')
