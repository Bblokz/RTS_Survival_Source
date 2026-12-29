"""Before and after from one editor run: Coop_Paris is loaded, shot, every kit mesh is swapped in memory for its twin in Haussmann/_Look, shot again.
Nothing is saved. Env: LOOK_TAG, LOOK_VIEWS (names of look_views.py), LOOK_BEFORE=0 skips the first set, LOOK_SWEEP="1.1 1.2" adds sets with lighter stone
(sets named k1.1, views LOOK_SWEEP_VIEWS), LOOK_BERLIN=1 adds four pictures of Berlin houses on their own map,
LOOK_PAN="a1 w1" adds pictures of a camera that creeps sideways (<set>_pan<i>_<view>, for shimmer.py). Out: ruins2/look/pics/<tag>/<before|after>_<view>.png"""
import math
import os
import sys

import unreal

R = 'D:/UE5Projects/RTS_Survival/'
sys.path.insert(0, R + 'Source/Tools/ParisMap/ruinlook')
import look_views  # noqa: E402

OUT = R + 'Saved/Paris/ruins2/look/pics/' + os.environ.get('LOOK_TAG', 'pair') + '/'
KIT = '/Game/RTS_Survival/Blueprints/Environment/Paris/Haussmann/'
TEST = KIT + '_Look/'
MAP = '/Game/RTS_Survival/Maps/COOP/Coop_Paris'
os.makedirs(OUT, exist_ok=True)
S = {'t': 0.0, 'mark': 0.0, 'phase': 'boot', 'set': 'before' if os.environ.get('LOOK_BEFORE', '1') == '1' else 'after', 'views': [], 'sweep': os.environ.get('LOOK_SWEEP', '').split()}
U = unreal


def swap():
    mats = {'MI_ParisRuin_' + n: U.load_asset(TEST + 'MI_Look_' + n) for n in ('Wall', 'Rubble', 'Rubble_Foot', 'Wall_Holes')}
    mats.update({'MI_ParisStone_' + n: U.load_asset(TEST + 'MI_Look_Stone_' + n) for n in ('Wall', 'Rubble', 'Lead', 'Wall_Holes', 'Lead_Holes')})
    mats.update({'MI_ParisLmk_' + n: U.load_asset(TEST + 'MI_Look_Lmk_' + n) for n in ('Stone', 'Stone_Holes', 'Rubble')})
    mats = {k: v for k, v in mats.items() if v}
    done, seen = 0, {}
    for a in U.get_editor_subsystem(U.EditorActorSubsystem).get_all_level_actors():
        for c in a.get_components_by_class(U.StaticMeshComponent):
            m = c.static_mesh
            if m is None:
                continue
            name, path = m.get_name(), m.get_path_name()
            if path.startswith(KIT) and not path.startswith(TEST):
                if name not in seen:
                    p = TEST + 'Meshes/' + name
                    seen[name] = U.load_asset(p) if U.EditorAssetLibrary.does_asset_exist(p) else None
                if seen[name]:
                    over = [c.get_material(i) for i in range(c.get_num_materials())]
                    c.set_static_mesh(seen[name])
                    for i, o in enumerate(over):
                        c.set_material(i, mats.get(o.get_name(), o) if o else None)
                    done += 1
            else:
                for i in range(c.get_num_materials()):
                    o = c.get_material(i)
                    if o and o.get_name() in mats:
                        c.set_material(i, mats[o.get_name()])
                        done += 1
    U.log_warning('RUINLOOK swapped %d components, %d meshes, missing %s' % (done, len(seen), [k for k, v in seen.items() if v is None]))


def house_with_holes():
    """The same five shell holes on one house of the map: material of a shot wall plus the numbers UWallHoleDamageComponent writes (WriteMask)."""
    best = None
    for a in U.get_editor_subsystem(U.EditorActorSubsystem).get_all_level_actors():
        for c in a.get_components_by_class(U.StaticMeshComponent):
            if c.static_mesh and c.static_mesh.get_name() == 'SM_ParisHaus_F3_Facade20' and not isinstance(c, U.InstancedStaticMeshComponent):
                x = c.get_world_location()
                d = (x.x + 13800) ** 2 + (x.y - 19000) ** 2
                if best is None or d < best[0]:
                    best = (d, c)
    if best is None:
        U.log_warning('RUINLOOK HOLES no F3 house on the map')
        return []
    c = S['holed'] = best[1]
    S['whole'] = c.get_material(0)
    c.set_material(0, U.load_asset(TEST + 'MI_Look_Wall_Holes' if S['set'] == 'after' else KIT + 'Materials/MI_ParisRuin_Wall_Holes'))
    x = c.get_world_transform()
    for i, (y, z, r) in enumerate(((-640, 330, 115), (-330, 610, 75), (-60, 250, 95), (420, 560, 120), (700, 300, 85))):
        c.set_custom_primitive_data_vector4(11 + 4 * i, U.Vector4(HOLE_X, y, z, r))
    f, up = x.transform_location(U.Vector(1700, 150, 1150)), x.transform_location(U.Vector(0, 0, 380))
    r = U.MathLibrary.find_look_at_rotation(f, up)
    U.log_warning('RUINLOOK HOLES %s at %s' % (c.get_owner().get_actor_label(), c.get_world_location()))
    return [('h1_holes', f.x, f.y, f.z, r.pitch, r.yaw)]


def heal():
    c = S.pop('holed', None)
    if c:
        c.set_material(0, S['whole'])
        for i in range(6):
            c.set_custom_primitive_data_vector4(11 + 4 * i, U.Vector4(0, 0, 0, 0))


def berlin():
    """Houses of the Berlin kit on their own map, only looked at: four directions at one spot in the middle of them."""
    p = [a.get_actor_location() for a in U.get_editor_subsystem(U.EditorActorSubsystem).get_all_level_actors()
         if any(c.static_mesh and c.static_mesh.get_name().startswith('SM_BerlinRuin_') for c in a.get_components_by_class(U.StaticMeshComponent))]
    U.log_warning('RUINLOOK BERLIN %d houses' % len(p))
    if not p:
        return []
    near = lambda q: sorted((q.x - o.x) ** 2 + (q.y - o.y) ** 2 for o in p)[:12][-1]
    q = min(p, key=near)
    return [look_views.cam('berlin_%d' % yaw, q.x, q.y, 3000, 55, yaw, q.z) for yaw in (0, 90, 180, -90)]


def memory():
    """Texture memory of the old and the new wall set, bytes as the engine counts them."""
    for label, names in (('old', ['T_ParisRuin_' + n for n in ('Face_D', 'Core_D', 'Rubble_D')]),
                         ('new', ['T_ParisRelief_' + n for n in ('Face_D', 'Core_D', 'N', 'S', 'Big', 'Grain_N', 'Rubble_D', 'Rubble_N')])):
        rows = []
        for n in names:
            t = U.load_asset(KIT + 'Materials/' + n)
            rows.append((n, t.blueprint_get_size_x(), str(t.get_editor_property('compression_settings')).split('.')[-1][:22], round(t.blueprint_get_memory_size() / 1048576, 2)) if t else (n, 'missing', '', 0))
        U.log_warning('RUINLOOK MEMORY %s %.1f MB %s' % (label, sum(r[3] for r in rows), rows))


HOLE_X = 140.0                                                  # just inside the front of SM_ParisHaus_F3_Facade20


def calm(on):
    """For measuring only: drifting cloud shadows and dust away, or two pictures of one wall minutes apart differ by a factor of two. In memory, undone after."""
    if on and 'calm' not in S:
        S['calm'] = []
        for a in U.get_editor_subsystem(U.EditorActorSubsystem).get_all_level_actors():
            for c in a.get_components_by_class(U.DirectionalLightComponent):
                U.log_warning('RUINLOOK SUN %s light function %s, cloud shadows %s' % (a.get_actor_label(), c.get_editor_property('light_function_material'), c.get_editor_property('cast_cloud_shadows')))
                S['calm'].append((c, c.get_editor_property('light_function_material'), c.get_editor_property('cast_cloud_shadows')))
                c.set_light_function_material(None)
                c.set_editor_property('cast_cloud_shadows', False)
            for c in a.get_components_by_class(U.NiagaraComponent):
                if c.is_visible():
                    S['calm'].append((c, None, None))
                    c.set_visibility(False)
    elif not on:
        for c, f, k in S.pop('calm', []):
            if isinstance(c, U.NiagaraComponent):
                c.set_visibility(True)
            else:
                c.set_light_function_material(f)
                c.set_editor_property('cast_cloud_shadows', k)


def lighter(k):
    lib = U.MaterialEditingLibrary
    for n in ('Wall', 'Wall_Holes', 'Stone_Wall', 'Lmk_Stone'):
        mi = U.load_asset(TEST + 'MI_Look_' + n)
        for p in ('RuinPlasterColor', 'RuinBrickColor'):
            c = S.setdefault('base', {}).setdefault((n, p), lib.get_material_instance_vector_parameter_value(mi, p))
            lib.set_material_instance_vector_parameter_value(mi, p, U.LinearColor(c.r * k, c.g * k, c.b * k, 1))
        lib.update_material_instance(mi)


def wanted():
    only = os.environ.get('LOOK_SWEEP_VIEWS' if S['set'].startswith('k') else 'LOOK_VIEWS', '').split()
    out = [v for v in look_views.VIEWS if not only or v[0].split('_')[0] in only]
    if not S['set'].startswith('k'):
        for n, x, y, z, p, yaw in look_views.VIEWS:
            if n.split('_')[0] in os.environ.get('LOOK_PAN', '').split():
                a = math.radians(yaw + 90)
                out += [('pan%d_%s' % (i, n), x + 7.0 * i * math.cos(a), y + 7.0 * i * math.sin(a), z, p, yaw) for i in range(8)]
    return out


def tick(delta):
    S['t'] += delta
    if S.get('busy') or S['phase'] == 'done':
        return
    wait = S['t'] - S['mark']

    def go(phase):
        S['phase'], S['mark'] = phase, S['t']
    S['busy'] = True
    try:
        ues = U.get_editor_subsystem(U.UnrealEditorSubsystem)
        if S['phase'] == 'boot' and S['t'] > 10:
            U.get_editor_subsystem(U.LevelEditorSubsystem).load_level(MAP)
            w = ues.get_editor_world()
            for c in ('ShowFlag.Selection 0', 'r.ScreenPercentage 100', 'scalability 3', 'r.Streaming.PoolSize 4000'):
                U.SystemLibrary.execute_console_command(w, c)
            U.get_editor_subsystem(U.LevelEditorSubsystem).editor_set_game_view(True)
            if S['set'] == 'after':
                swap()
            go('settle')
        elif S['phase'] == 'settle' and wait > 40:
            U.AutomationLibrary.finish_loading_before_screenshot()
            heal()
            S['views'] = berlin() if S['set'] == 'berlin' else wanted()
            if S['set'] in ('before', 'after'):
                S['views'] += house_with_holes()
                S['views'] += [('calm_' + n, x, y, z, p, yaw) for n, x, y, z, p, yaw in look_views.VIEWS if n.split('_')[0] in ('a2', 'a3', 'c1', 'c2')]
                if S['set'] == 'after':
                    memory()
            go('aim')
        elif S['phase'] == 'aim' and wait > 1:
            if not S['views']:
                calm(False)
                if S['set'] == 'before':
                    swap()
                    S['set'] = 'after'
                    go('settle')
                elif S['sweep']:
                    k = S['sweep'].pop(0)
                    lighter(float(k))
                    S['set'] = 'k' + k
                    go('settle')
                elif os.environ.get('LOOK_BERLIN') == '1' and S['set'] != 'berlin':
                    S['set'] = 'berlin'
                    U.get_editor_subsystem(U.LevelEditorSubsystem).load_level('/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin')
                    U.get_editor_subsystem(U.LevelEditorSubsystem).editor_set_game_view(True)
                    go('settle')
                else:
                    go('done')
                    U.log_warning('RUINLOOK SHOTS DONE')
                    U.SystemLibrary.quit_editor()
                return
            S['name'], x, y, z, p, yaw = S['views'].pop(0)
            calm(S['name'].startswith('calm_'))
            ues.set_level_viewport_camera_info(U.Vector(x, y, z), U.Rotator(roll=0, pitch=p, yaw=yaw))
            go('warm')
        elif S['phase'] == 'warm' and wait > (0.2 if S['name'][:3] == 'pan' and S['name'][3] != '0' else 5):
            U.AutomationLibrary.finish_loading_before_screenshot()
            go('shoot')
        elif S['phase'] == 'shoot' and wait > (0.1 if S['name'][:3] == 'pan' and S['name'][3] != '0' else 3):
            U.AutomationLibrary.take_high_res_screenshot(1920, 1080, OUT + S['set'] + '_' + S['name'] + '.png')
            go('written')
        elif S['phase'] == 'written' and wait > 2:
            if S['name'] in ('w1_widest', 'a1_street_52m') and S['set'] in ('before', 'after'):
                S['gpu'] = 12
                U.SystemLibrary.execute_console_command(ues.get_editor_world(), 'r.ProfileGPU.ShowUI 0')
                U.log_warning('RUINLOOK GPU %s %s' % (S['set'], S['name']))
                go('gpu')
            else:
                go('aim')
        elif S['phase'] == 'gpu' and wait > 1.2:
            if S['gpu']:
                S['gpu'] -= 1
                U.SystemLibrary.execute_console_command(ues.get_editor_world(), 'ProfileGPU')
                go('gpu')
            else:
                U.log_warning('RUINLOOK GPU end')
                go('aim')
    except Exception as error:  # noqa: BLE001
        U.log_warning('RUINLOOK SHOTS FAILED RuntimeError %r' % error)
        go('done')
        U.SystemLibrary.quit_editor()
    finally:
        S['busy'] = False


U.register_slate_post_tick_callback(tick)
