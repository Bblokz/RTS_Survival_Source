"""Offscreen editor review of a saved level. Never saves the review camera."""
import unreal as u
from pathlib import Path

root = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
out = root/'Saved/TramMap'
path = '/Game/RTS_Survival/Maps/GerMissions/Ger_FrankfurtOder'
if not (root/'Content/RTS_Survival/Maps/GerMissions/Ger_FrankfurtOder.umap').exists():
    import runpy
    runpy.run_path(str(root/'Source/Tools/TramMap/create_level.py'))
u.EditorLoadingAndSavingUtils.load_map(path)
editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
world = editor.get_editor_world()
assert world.get_path_name().split('.')[0]==path
jobs = [
    ('town',(-11900,-4300,8000),(-2100,2500,0)),
    ('bridge',(1200,26600,6200),(8800,33600,0)),
    ('depot',(-21100,-21000,7600),(-12300,-14000,0)),
    ('hill',(-11400,-31000,7600),(-3700,-23000,500)),
    ('field',(-21500,14500,8200),(-15300,23000,0)),
    ('station',(-7800,-36200,8700),(1900,-34400,1800)),
    ('overview',(-1100,0,46500),(0,0,0))]
s = dict(i=0,n=0)
camera = u.get_editor_subsystem(u.EditorActorSubsystem).spawn_actor_from_class(u.CameraActor,u.Vector(0,0,6000))

def tick(dt):
    try:
        if s['i']>=len(jobs):
            u.unregister_slate_post_tick_callback(s['handle'])
            u.EditorPythonScripting.set_keep_python_script_alive(False)
            return
        name,src,dst = jobs[s['i']]
        if s['n']==0:
            pos = u.Vector(*src)
            rot = u.MathLibrary.find_look_at_rotation(pos,u.Vector(*dst))
            camera.set_actor_location_and_rotation(pos,rot,False,False)
            editor.set_level_viewport_camera_info(pos,rot)
        if s['n']==35:
            u.AutomationLibrary.finish_loading_before_screenshot()
        if s['n']==75:
            u.AutomationLibrary.take_high_res_screenshot(1440,810,str(out/(name+'.png')),camera)
        s['n']+=1
        if s['n']>110:
            s.update(i=s['i']+1,n=0)
    except Exception:
        u.unregister_slate_post_tick_callback(s['handle'])
        u.EditorPythonScripting.set_keep_python_script_alive(False)
        raise

u.EditorPythonScripting.set_keep_python_script_alive(True)
s['handle'] = u.register_slate_post_tick_callback(tick)
