"""Can infantry get up every climbable ruin at every angle? All six at 24 angles on a flat slab high over a throwaway copy of Ger_Berlin,
with that map's own navigation settings. The test level only has them straight ahead, and a turned stairs comes out narrower in the navmesh.

    CLIMB_PY=<this file> sh Source/Tools/BerlinMap/ruinkit/run_climbable_swap_apply.sh sp trial       result: finish_sp_trial.json"""
import os

import unreal

SLAB_Z = 1500.0
YAWS = [int(os.environ.get("CLIMB_YAW", "0")) + a for a in range(0, 360, 15)]
CODE = open('D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/ruinkit/climbable_swap_apply.py', encoding='utf-8').read()
exec(CODE.split("if STAGE == 'place':")[0])


def swap():
    editor = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    slab = editor.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, SLAB_Z - 25))
    slab.static_mesh_component.set_static_mesh(unreal.EditorAssetLibrary.load_asset('/Engine/BasicShapes/Cube'))
    slab.set_actor_scale3d(unreal.Vector(300, 760, 0.5))
    for col, (cid, row) in enumerate(sorted(json.load(open(TABLE)).items())):
        blueprint = unreal.EditorAssetLibrary.load_blueprint_class(KIT + row['piece'])
        for line, yaw in enumerate(YAWS):
            at = unreal.Vector((col - 2.5) * 3700, (line - 11.5) * 3000, SLAB_Z)
            new = editor.spawn_actor_from_class(blueprint, at, unreal.Rotator(0, 0, 0))
            new.set_actor_rotation(unreal.Rotator(pitch=0, yaw=yaw, roll=0), False)
            new.set_actor_label('ANGLE_%s_%03d' % (cid, yaw))


def find_swapped():
    for actor in actors():
        name = actor.get_actor_label()
        if name.startswith('ANGLE_'):
            report['swapped'].append({'new': actor.get_name(), 'label': name, 'id': name.split('_')[1]})


def nav_problems():
    return []


exec("if STAGE == 'place':" + CODE.split("if STAGE == 'place':")[1])
