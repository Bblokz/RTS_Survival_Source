"""Test map of the Warsaw death: a copy of the growth's test map (read only) with the fixed pieces on its empty north-west quarter.
Headless: sh run_assets.sh build_test_map.py testmap"""
import unreal
ROOT = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/Death"
MAP = ROOT + "/Tests/DEA_TestMap"
L = unreal.EditorLoadingAndSavingUtils
SUB = lambda: unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def spawn(name, x, y, yaw=0.0, z=0.0, **props):
    cls = unreal.load_object(None, "%s/%s.%s_C" % (ROOT, name, name))
    a = SUB().spawn_actor_from_class(cls, unreal.Vector(x, y, z), unreal.Rotator(0, 0, yaw))
    a.set_actor_label("DEA_" + name)
    for k, v in props.items():
        a.set_editor_property(k, v)
    return a


def box(x, y, z, sx, sy, sz, yaw=0.0):
    a = SUB().spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(x, y, z), unreal.Rotator(0, 0, yaw))
    a.static_mesh_component.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Cube"))
    a.set_actor_scale3d(unreal.Vector(sx / 100, sy / 100, sz / 100))
    a.static_mesh_component.set_material(0, unreal.load_asset("/Game/StarterContent/Materials/M_Concrete_Tiles"))
    a.static_mesh_component.set_collision_profile_name("BlockAll")


L.load_map("/Game/RTS_Survival/Environment/PurpleDeathGrowth/Tests/PD_TestMap")
spawn("BP_WAR_DEA_FirstTruck", -12000, 15500, 25)
spawn("BP_WAR_DEA_BargeGrain", -17000, 6000, 10)
box(-17000, 6000, 110, 2500, 450, 230, 10)                                    # stands in for hull 6
spawn("BP_WAR_DEA_TrialWheat", -5000, 8800, 20, rectangle_cm=[2200, 1600])     # a plain list, as placement.json gives it
for n, blight in enumerate((0.0, .2, .4, .6, .8, 1.0)):
    spawn("BP_WAR_DEA_TestBed", 1500 + (n % 3) * 480, 13000 + (n // 3) * 260, 0, blight_per_state=[blight])
unreal.log("WARDEA test map saved %s" % L.save_map(unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world(), MAP))
