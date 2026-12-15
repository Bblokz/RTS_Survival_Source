"""Preview candidate assets: spawn each in the (unsaved) template map on a grid and shoot it at a 3/4 view.
Writes Saved/TramMap/preview/<tag>/<n>_<name>.png and bounds.json. Never saves anything.
Env: FO_PREVIEW_LIST = path of a text file, one asset path per line; FO_PREVIEW_TAG = output folder name."""
import json
import math
import os
from pathlib import Path

import unreal as u

ROOT = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
TAG = os.environ.get('FO_PREVIEW_TAG', 'a')
OUT = ROOT/'Saved/TramMap/preview'/TAG
OUT.mkdir(parents=True, exist_ok=True)
paths = [p.strip() for p in Path(os.environ['FO_PREVIEW_LIST']).read_text().splitlines() if p.strip()]
u.EditorLoadingAndSavingUtils.load_map('/Game/RTS_Survival/Maps/GerMissions/Ger_FrankfurtOder')
sub = u.get_editor_subsystem(u.EditorActorSubsystem)
editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
jobs, info = [], {}
for k, path in enumerate(paths):
    asset = u.load_asset(path)
    if asset is None:
        u.log_warning('FO_PREVIEW missing %s' % path)
        continue
    x, y = -30000 + (k % 6)*12000, 110000 + (k//6)*12000
    if isinstance(asset, u.StaticMesh):
        a = sub.spawn_actor_from_class(u.StaticMeshActor, u.Vector(x, y, 20000))
        a.static_mesh_component.set_static_mesh(asset)
    else:
        cls = u.EditorAssetLibrary.load_blueprint_class(path)
        a = sub.spawn_actor_from_class(cls, u.Vector(x, y, 20000))
    origin, ext = a.get_actor_bounds(False)
    size = max(ext.x, ext.y, ext.z)*2
    name = path.rsplit('/', 1)[1]
    info[name] = dict(path=path, ext=[round(ext.x*2), round(ext.y*2), round(ext.z*2)],
                      z0=round(origin.z-ext.z-20000))
    d = max(size*1.25, 500)
    cam = u.Vector(origin.x - d*0.75, origin.y - d*0.55, origin.z + d*0.62)
    jobs.append(('%02d_%s' % (k, name), cam, origin))
(OUT/'bounds.json').write_text(json.dumps(info, indent=1))
camera = sub.spawn_actor_from_class(u.CameraActor, u.Vector(0, 0, 6000))
state = dict(i=0, n=0)


def tick(dt):
    try:
        if state['i'] >= len(jobs):
            u.unregister_slate_post_tick_callback(state['handle'])
            u.log_warning('FO_PREVIEW done %d' % len(jobs))
            u.EditorPythonScripting.set_keep_python_script_alive(False)
            u.SystemLibrary.quit_editor()
            return
        name, pos, look = jobs[state['i']]
        target = OUT/(name+'.png')
        if state['n'] == 0:
            rot = u.MathLibrary.find_look_at_rotation(pos, look)
            camera.set_actor_location_and_rotation(pos, rot, False, False)
            editor.set_level_viewport_camera_info(pos, rot)
        if state['n'] == 30:
            u.AutomationLibrary.finish_loading_before_screenshot()
        if state['n'] == 70:
            u.AutomationLibrary.take_high_res_screenshot(960, 540, str(target), camera)
        state['n'] += 1
        if state['n'] > 72 and (target.exists() or state['n'] > 600):
            state.update(i=state['i']+1, n=0)
    except Exception:
        u.unregister_slate_post_tick_callback(state['handle'])
        u.EditorPythonScripting.set_keep_python_script_alive(False)
        raise


u.EditorPythonScripting.set_keep_python_script_alive(True)
state['handle'] = u.register_slate_post_tick_callback(tick)
