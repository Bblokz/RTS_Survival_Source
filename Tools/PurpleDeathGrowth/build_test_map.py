"""Makes the small test map of the growth: a street square 420 m wide with three shafts, walls with gates and rubble.
Coop_Paris is only read for its game mode and light. Headless: run_assets.sh build_test_map.py testmap"""
import math, random
import unreal
HOME = "/Game/RTS_Survival/Environment/PurpleDeathGrowth"
MAP = HOME + "/Tests/PD_TestMap"
SUB = lambda: unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
L = unreal.EditorLoadingAndSavingUtils
WORLD = lambda: unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def log(t):
    unreal.log("PDASSETS testmap " + str(t))


def spawn(cls, x, y, z, yaw=0.0, label=None):
    a = SUB().spawn_actor_from_class(cls, unreal.Vector(x, y, z), unreal.Rotator(0, 0, yaw))
    if a and label:
        a.set_actor_label(label)
    return a


CUBE = unreal.load_asset("/Engine/BasicShapes/Cube")


def box(x, y, z, sx, sy, sz, material, yaw=0.0, label=None):
    """Centre and full size in cm."""
    a = spawn(unreal.StaticMeshActor, x, y, z, yaw, label)
    c = a.static_mesh_component
    c.set_static_mesh(CUBE)
    c.set_material(0, material)
    a.set_actor_scale3d(unreal.Vector(sx / 100.0, sy / 100.0, sz / 100.0))
    c.set_collision_profile_name("BlockAll")
    return a


L.load_map("/Game/RTS_Survival/Maps/COOP/Coop_Paris")
mode = WORLD().get_world_settings().get_editor_property("default_game_mode")
found = {}
for actor in SUB().get_all_level_actors():
    name = actor.get_class().get_name()
    if name in ("BP_FogOfWar_Manager_C", "RTS_PLayerStart_C"):
        found.setdefault(name, actor.get_class().get_path_name())
log("game mode %s, helpers %s" % (mode.get_path_name() if mode else None, found))
mode_path = mode.get_path_name() if mode else None

L.new_blank_map(False)
if mode_path:
    WORLD().get_world_settings().set_editor_property("default_game_mode", unreal.load_class(None, mode_path))
stone = unreal.load_asset("/Game/StarterContent/Materials/M_CobbleStone_Smooth") or unreal.load_asset("/Engine/BasicShapes/BasicShapeMaterial")
wall = unreal.load_asset("/Game/StarterContent/Materials/M_Concrete_Tiles") or unreal.load_asset("/Engine/BasicShapes/BasicShapeMaterial")

# Floor of 10 m slabs with a 10 m hole of 6 m depth under each nest.
SHAFTS = [(-9000, -9000), (9000, -9000), (9000, 9000)]
SLAB, HALF = 3000, 21000
for gx in range(-HALF // SLAB, HALF // SLAB):
    for gy in range(-HALF // SLAB, HALF // SLAB):
        cx, cy = (gx + .5) * SLAB, (gy + .5) * SLAB
        shaft = next((s for s in SHAFTS if abs(s[0] - cx) <= SLAB / 2 and abs(s[1] - cy) <= SLAB / 2 and (gx, gy) == (math.floor(s[0] / SLAB), math.floor(s[1] / SLAB))), None)
        if shaft is None:
            box(cx, cy, -350, SLAB, SLAB, 700, stone, label="Floor")
            continue
        sx, sy = shaft
        x0, y0, x1, y1, r = gx * SLAB, gy * SLAB, (gx + 1) * SLAB, (gy + 1) * SLAB, 500
        for ax, ay, bx, by in ((x0, y0, x1, sy - r), (x0, sy + r, x1, y1), (x0, sy - r, sx - r, sy + r), (sx + r, sy - r, x1, sy + r)):
            if bx - ax > 1 and by - ay > 1:
                box((ax + bx) / 2, (ay + by) / 2, -350, bx - ax, by - ay, 700, stone, label="Floor")
        box(sx, sy, -650, 1200, 1200, 100, wall, label="ShaftFloor")

rng = random.Random(1976)
# A court with two gates around the second nest, house fronts, low ruin walls and rubble heaps.
nx, ny = SHAFTS[1]
for side in range(4):
    a = side * math.pi / 2
    ox, oy = math.cos(a) * 2600, math.sin(a) * 2600
    along = (abs(math.sin(a)), abs(math.cos(a)))
    pieces = [(-1650, 1900), (1650, 1900)] if side % 2 == 0 else [(0, 5200)]
    for shift, length in pieces:
        box(nx + ox + along[0] * shift, ny + oy + along[1] * shift, 300, length if along[0] > .5 else 80, length if along[1] > .5 else 80, 600, wall, label="CourtWall")
for x, y, sx, sy, h in ((-9000, -4500, 4200, 1400, 1100), (-3200, -9200, 1300, 4600, 1300), (5200, 5200, 2600, 1500, 900), (0, 4200, 3600, 1200, 1200), (-5200, 3000, 1500, 3000, 1000)):
    box(x, y, h / 2 - 5, sx, sy, h, wall, label="House")
for i in range(70):
    a, r = rng.random() * 6.28, rng.uniform(1300, 6500)
    s = SHAFTS[i % 3]
    sz = rng.uniform(40, 150)
    box(s[0] + math.cos(a) * r, s[1] + math.sin(a) * r, sz * .3, rng.uniform(120, 420), rng.uniform(80, 260), sz, rng.choice((stone, wall)), rng.uniform(0, 180), "Rubble")

sun = spawn(unreal.DirectionalLight, 0, 0, 4000, label="Sun")
sun.set_actor_rotation(unreal.Rotator(0, -34, -120), False)
c = sun.light_component
c.set_mobility(unreal.ComponentMobility.MOVABLE); c.set_intensity(5.4); c.set_light_color(unreal.LinearColor(1.0, .95, .87, 1))
sky = spawn(unreal.SkyLight, 0, 0, 4000, label="Sky")
c = sky.light_component
c.set_mobility(unreal.ComponentMobility.MOVABLE)
c.set_editor_property("source_type", unreal.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP)
c.set_editor_property("cubemap", unreal.load_asset("/Engine/MapTemplates/Sky/DaylightAmbientCubemap"))
c.set_intensity(1.35)
pp = spawn(unreal.PostProcessVolume, 0, 0, 0, label="Post")
pp.set_editor_property("unbound", True)
s = pp.settings
for k, v in (("color_saturation", unreal.Vector4(.86, .86, .86, 1)), ("white_temp", 6700.0), ("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL), ("auto_exposure_bias", 10.5)):
    if k.startswith("auto"):
        continue
    s.set_editor_property("override_" + k, True); s.set_editor_property(k, v)
pp.set_editor_property("settings", s)
nav = spawn(unreal.NavMeshBoundsVolume, 0, 0, 0, label="Nav")
nav.set_actor_scale3d(unreal.Vector(210, 210, 12))
for name, path in found.items():
    cls = unreal.load_class(None, path)
    log("%s %s" % (name, spawn(cls, -15000, -15000 if "Start" in name else 0, 150)))
if "RTS_PLayerStart_C" not in found:
    spawn(unreal.PlayerStart, -15000, -15000, 150)
log("saved %s, actors %d" % (L.save_map(WORLD(), MAP), len(SUB().get_all_level_actors())))
