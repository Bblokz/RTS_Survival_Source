# Measures the light rig: grey cards, a sphere, a wall and four units over the template map (in memory only), with the moon and without it.
import sys, importlib, copy
P = "D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain"
if P not in sys.path: sys.path.insert(0, P)
import vel_light, vel_pics
for _m in (vel_light, vel_pics): importlib.reload(_m)
OUT = "V:/RR_Velbert/terrain/r0_light/"
unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level("/Game/RTS_Survival/Maps/ToCopy/RTS_ToCopyMap")
_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
Z0 = 30000.0
def _shape(mesh, at, scale, tone, yaw=0.0, rough=None):
    a = _sub.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*at), unreal.Rotator(yaw=yaw))
    a.set_actor_scale3d(unreal.Vector(*scale))
    c = a.static_mesh_component
    c.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/" + mesh))
    m = c.create_dynamic_material_instance(0, unreal.load_asset("/Engine/BasicShapes/BasicShapeMaterial"))
    m.set_vector_parameter_value("Color", unreal.LinearColor(tone[0], tone[1], tone[2], 1.0))
    return a
_g = lambda v: (v, v, v)
_shape("Cube", (0, 0, Z0 - 50), (120, 120, 1), _g(0.06))
for k, v in enumerate((0.02, 0.04, 0.08, 0.18, 0.40)):
    _shape("Cube", (900, -1600 + 800 * k, Z0 + 5), (7, 7, 0.2), _g(v))                 # flat cards
    _shape("Cube", (-300, -1600 + 800 * k, Z0 + 150), (0.2, 7, 3), _g(v))              # upright cards that face the camera (south)
_shape("Sphere", (-1300, -1500, Z0 + 150), (3, 3, 3), _g(0.18))
_shape("Cube", (-1300, -700, Z0 + 200), (4, 4, 4), _g(0.18))
for k, bp in enumerate(("GroundVehicles/TrackBasedVehicle/Ger_Heavy/Tiger/Ger_Vehicle_TigerE", "GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H")):
    _c = unreal.EditorAssetLibrary.load_blueprint_class("/Game/RTS_Survival/Blueprints/" + bp)
    if _c: _sub.spawn_actor_from_class(_c, unreal.Vector(-1500, 400 + 900 * k, Z0 + 20), unreal.Rotator(yaw=30.0 + 60 * k))
_no = copy.deepcopy(vel_light.PLAN); _no["moon"]["intensity_lux"] = 0.0
_cam = vel_pics.orbit(-100, 0, Z0, 5200, 55, 0)
_jobs = [(OUT + "chips_moon.png",) + _cam + (vel_light.apply,), (OUT + "chips_shade.png",) + _cam + (lambda: vel_light.apply(_no),)]
vel_light.apply(); print("faults", vel_light.faults())
_defer = vel_pics.start(_jobs)
