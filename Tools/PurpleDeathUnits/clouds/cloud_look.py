"""Pictures of the three clouds, the Husk Squad and the loaded Carrier from the game camera, by day (small map) and at dusk (Coop_Paris). Runs in cloud_look.sh; no map or asset is saved.
Stage, sunny place, film and GPU profile come from PurpleDeathGrowth/glass/glass_look.py, which is only read. SP_SHOTS=paris_swarms,... limits the scenes, SP_TAG names the pictures, SP_DRY=1 = no graphics card."""
SOURCE = "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/glass/glass_look.py"
_code = open(SOURCE, encoding="utf-8").read().replace("\r\n", "\n")
_a, _b = _code.index("SCENES = ["), _code.index("SCENES.sort(")
OWN_SCENES = r'''
OUT = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/units/clouds/look/"
os.makedirs(OUT, exist_ok=True)
import json, sys
U = "/Game/RTS_Survival/Units/PurpleDeath/"
MODELS = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/units/models/"
CLOUDS = dict(P="PurpleSwarm", R="RustSwarm", F="SporeFog")
sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)


def cloud(kind, x, y, seed=0, ground_map=None, **own):
    a = spawn(unreal.StaticMeshActor, V(x, y, ground(x, y)))
    c = a.static_mesh_component
    c.set_mobility(unreal.ComponentMobility.MOVABLE)
    c.set_static_mesh(unreal.load_asset(U + "%s/SM_PD_%s" % (CLOUDS[kind], CLOUDS[kind])))
    if kind == "F":
        c.set_translucent_sort_priority(seed)
    for i in range(c.get_num_materials()):
        m = c.create_dynamic_material_instance(i, c.get_material(i))
        for key, value in dict(own, Seed=seed).items():
            m.set_vector_parameter_value(key, unreal.LinearColor(*value, 0)) if isinstance(value, tuple) else m.set_scalar_parameter_value(key, value)
        if ground_map:
            m.set_texture_parameter_value("GroundMap", ground_map)
    return c


def panzer(x, y, yaw=20):
    spawn(unreal.EditorAssetLibrary.load_blueprint_class(PANZER), V(x, y, ground(x, y) + 5), yaw)


def wall_map():
    """What Play would write, as a picture: cells of 1 m, 32 round, 255 = 10 m. The wall stands at x 300 of the small map."""
    if "wall_map" not in S:
        task = unreal.AssetImportTask()
        for key, value in dict(filename="D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/units/clouds/wall_map.png", destination_path=U + "Shared", destination_name="TMP_CloudWallMap", automated=True, replace_existing=True, save=False).items():
            task.set_editor_property(key, value)
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        t = unreal.load_asset(U + "Shared/TMP_CloudWallMap")
        for key, value in dict(srgb=False, compression_settings=unreal.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP, mip_gen_settings=unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS, never_stream=True, filter=unreal.TextureFilter.TF_NEAREST).items():
            t.set_editor_property(key, value)
        S["wall_map"] = t
    return S["wall_map"]


def swarms(cx, cy):
    cloud("P", cx + 50, cy - 800, 1)
    cloud("R", cx + 50, cy + 800, 2)
    men(cx - 420, cy - 120, 3)
    panzer(cx + 350, cy + 40)


def moving(cx, cy):
    cloud("P", cx + 50, cy - 700, 1, Velocity=(0.0, 450.0, 0.0))
    cloud("R", cx + 50, cy + 900, 2, Velocity=(0.0, 450.0, 0.0))
    men(cx - 420, cy - 120, 3)


def diving(cx, cy):
    men(cx - 250, cy - 500, 2)
    z = ground(cx - 250, cy - 500)
    cloud("P", cx + 250, cy - 950, 1, Dive=.62, DiveTarget=(cx - 250.0, cy - 440.0, z))
    panzer(cx, cy + 800, 60)
    cloud("R", cx, cy + 800, 2, Dive=1.0, DiveTarget=(float(cx), cy + 800.0, ground(cx - 700, cy + 800)))


def hurt(cx, cy):
    for n, own in enumerate((dict(Health=.55), dict(Health=.2), dict(Burn=.45), dict(Burn=1.0))):
        for side, kind in ((1, "P"), (-1, "R")):
            cloud(kind, cx + side * 520, cy + (n - 1.5) * 1150, n, **own)


def over_wall(cx, cy):
    cube = unreal.load_asset("/Engine/BasicShapes/Cube")
    a = spawn(unreal.StaticMeshActor, V(300, 0, ground(-300, 0) + 200))
    a.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    a.static_mesh_component.set_static_mesh(cube)
    a.set_actor_scale3d(V(.5, 40, 4))
    base = dict(GroundKnown=1.0, GroundCells=32.0, GroundCellCm=100.0, GroundBase=ground(-300, 0), GroundRange=1000.0, ground_map=wall_map())
    cloud("P", 200, -900, 1, Velocity=(250.0, 0.0, 0.0), **base)
    cloud("R", 200, 900, 2, Velocity=(250.0, 0.0, 0.0), **base)
    men(-500, -120, 2)


def bank(cx, cy):
    cloud("F", cx, cy, 1)
    men(cx - 150, cy - 350, 3)
    panzer(cx + 150, cy + 420)
    men(cx - 900, cy + 1300, 2)


def banks(cx, cy):
    """Three that overlap; the tank stands where all three meet."""
    for n, (x, y) in enumerate(((0, -650), (350, 550), (-600, 250))):
        cloud("F", cx + x, cy + y, n + 1)
    panzer(cx - 100, cy + 50)
    men(cx - 650, cy - 250, 3)


def veils(cx, cy):
    """Veil .35, .55 (own player) and .9 (enemy)."""
    for n, v in enumerate((.35, .55, .9)):
        cloud("F", cx, cy + (n - 1) * 2700, n + 1, Veil=v)
        men(cx - 150, cy + (n - 1) * 2700 - 150, 3)


def family(cx, cy):
    """All three together, and a Crawler for the measure of the red."""
    bank(cx + 500, cy)
    cloud("P", cx - 300, cy - 1500, 1)
    cloud("R", cx - 300, cy + 1500, 2)
    a = spawn(unreal.SkeletalMeshActor, V(cx - 500, cy - 650, ground(cx - 500, cy - 650)), 160)
    a.skeletal_mesh_component.set_skeletal_mesh_asset(unreal.load_asset(U + "Crawler/SK_PD_Crawler"))


def host(form, clip, x, y, yaw, worn=True, start=0.0):
    a = spawn(unreal.Actor, V(x, y, ground(x, y)))
    top = sds.k2_gather_subobject_data_for_instance(a)[0]
    parts = []
    for _ in range(2 if form else 1):
        handle, _why = sds.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=top, new_class=unreal.SkeletalMeshComponent))
        parts.append(unreal.SubobjectDataBlueprintFunctionLibrary.get_object(unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle)))
    man = parts[0]
    if "soldier" not in S:
        S["soldier"] = unreal.load_asset(json.load(open(MODELS + "Meshes/HuskSquad_A.json"))["leader"])
        S["clips"] = {str(q.asset_name): q for q in unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_path("/Game/RTS_Survival/Blueprints/Squads", True) if str(q.asset_class_path.asset_name) == "AnimSequence" and "TeamWeaponAnims" not in str(q.package_name)}
    man.set_skinned_asset_and_update(S["soldier"])
    man.set_update_animation_in_editor(True)
    man.override_animation_data(S["clips"][clip].get_asset(), True, True, start, 1.0)
    if form:
        parts[1].set_skinned_asset_and_update(unreal.load_asset(U + "HuskSquad/SK_PD_HuskSquad_" + form))
        parts[1].set_leader_pose_component(man, True)
        if worn:
            man.set_material(0, unreal.load_asset(U + "HuskSquad/MI_PD_HuskSquad_Uniform"))
    a.set_actor_location_and_rotation(V(x, y, ground(x, y)), unreal.Rotator(roll=0, pitch=0, yaw=yaw - 90), False, True)


def husks(cx, cy):
    """Upper row: three husks jogging, middle: firing standing and lying, right: two living ones."""
    for n, (form, clip, x, y, yaw) in enumerate((("A", "Anim_SquadUnit_Jog", 130, -330, 200), ("B", "Anim_SquadUnit_Jog", 160, -120, 170), ("C", "Anim_SquadUnit_Jog", 130, 90, 185),
                                                 ("B", "Base_Fire_Rifle_Ironsights", -120, -280, 150), ("C", "Base_Fire_Rifle_Ironsights", -140, -40, 210), ("A", "Prone_Fire_1", -170, 180, 160))):
        host(form, clip, cx + x, cy + y, yaw, start=.17 * n)
    host(None, "Anim_SquadUnit_Jog", cx + 120, cy + 340, 190)
    host(None, "Base_Fire_Rifle_Ironsights", cx - 120, cy + 400, 170)


def carrier(cx, cy):
    a = spawn(unreal.SkeletalMeshActor, V(cx, cy, ground(cx, cy) + 350), 200)
    c = a.skeletal_mesh_component
    c.set_skeletal_mesh_asset(unreal.load_asset(U + "Carrier/SK_PD_Carrier"))
    for n in range(1, 7):
        t = c.get_socket_transform("Cargo_%02d" % n, unreal.RelativeTransformSpace.RTS_WORLD)
        b = spawn(unreal.SkeletalMeshActor, t.translation)
        b.skeletal_mesh_component.set_skeletal_mesh_asset(unreal.load_asset(U + "Crawler/SK_PD_Crawler"))
        b.set_actor_transform(unreal.Transform(t.translation, t.rotation.rotator(), V(1, 1, 1)), False, True)
    men(cx - 650, cy - 500, 3)


def dozen(kind):
    def build(cx, cy):
        step = 1500 if kind == "F" else 1050
        for n in range(12):
            cloud(kind, cx + (n // 4 - 1) * step, cy + (n % 4 - 1.5) * step, n)
    return build


SCENES = [("day_swarms", swarms, 3000, 80), ("day_swarms_near", swarms, 1700, 80), ("day_dive", diving, 2700, 60), ("day_hurt", hurt, 3800, 80), ("day_wall", over_wall, 3300, 150), ("day_bank", bank, 3400, 60), ("day_banks", banks, 3800, 60),
          ("day_husks", husks, 1300, 80), ("day_carrier", carrier, 2900, 600), ("day_family", family, 4200, 60),
          ("cost_none", nothing, 4200, 60), ("cost_purple", dozen("P"), 4200, 60), ("cost_rust", dozen("R"), 4200, 60), ("cost_fog", dozen("F"), 4600, 60),
          ("paris_swarms", swarms, 3000, 80), ("paris_swarms_near", swarms, 1700, 80), ("paris_moving", moving, 3000, 80), ("paris_dive", diving, 2700, 60), ("paris_bank", bank, 3400, 60), ("paris_bank_near", bank, 1900, 60), ("paris_banks", banks, 3800, 60),
          ("paris_veils", veils, 5200, 60), ("paris_husks", husks, 1300, 80), ("paris_husks_far", husks, 3000, 80), ("paris_carrier", carrier, 2900, 600), ("paris_family", family, 4200, 60), ("paris_orbit_clouds", family, 3600, 60)]
'''
_code = _code[:_a] + OWN_SCENES + _code[_b:]
_code = _code.replace('OUT = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/glass_test/look/"\nos.makedirs(OUT, exist_ok=True)\n', "", 1)
exec(compile(_code, "cloud_look", "exec"), globals())
