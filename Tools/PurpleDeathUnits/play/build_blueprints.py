"""Makes the Blueprints of the Crawlers, the Ram and the Quill Walker and enters them in the async spawner. Can be run again.
Run with run_py.sh. PDP_STEPS (default all): sounds,crawler,ram,quill,spawner. "spawner" is only for run_spawner.sh, which takes the
lock of that shared Blueprint.

Everything that decides something is C++ (Source/RTS_Survival/Units/PurpleDeath/Play); these only name meshes, sounds and effects.
They are copies of the root Blueprints of all units with another parent class: the copies bring the selection, health bar and
AI setup, and nothing of a particular tank or soldier.
Where Models has not delivered a mesh yet a stand-in is used and named in the log; run this again when the mesh is there."""
import os
import sys
import time

import unreal

sys.dont_write_bytecode = True
HOME = "/Game/RTS_Survival/Units/PurpleDeath"
BP = "/Game/RTS_Survival/Blueprints"
SOUNDS = "/Game/RTS_Survival/Environment/PurpleDeathGrowth/Sounds/"
MESHES = "/Game/RTS_Survival/Environment/PurpleDeathGrowth/Meshes/"
IMPACT = "/Game/RTS_Survival/ImpactSfxVfx/2MediumCalibre/"
SURFACE = "/Game/RTS_Survival/PhysicalMaterials/"
SPAWNER = BP + "/Player/RTS_BP_RTSAsyncSpawner"
STEPS = os.environ.get("PDP_STEPS", "sounds,crawler,ram,quill").split(",")
LUCHS = BP + "/GroundVehicles/TrackBasedVehicle/Ger_Light/PanzerII_Luchs/Ger_Vehicle_PanzerII_Luchs"
STAND_IN = dict(Crawler=BP + "/Squads/SquadUnits/Skeletons/SK_InfantryMaster", QuillWalker_Quill=BP + "/Squads/SquadUnits/Skeletons/SK_InfantryMaster")

eal = unreal.EditorAssetLibrary
bel = unreal.BlueprintEditorLibrary
sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
BFL = unreal.SubobjectDataBlueprintFunctionLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
fails = []


def check(ok, what):
    if not ok:
        fails.append(what)
        print("PDPLAY FAIL", what)
    return ok


def load(path):
    asset = unreal.load_asset(path)
    check(asset, "load " + path)
    return asset


def member(enum_type, name):
    """Member of an enum by its C++ name."""
    wanted = name.replace("_", "").lower()
    return next(getattr(enum_type, a) for a in dir(enum_type) if a.replace("_", "").lower() == wanted)


def save(path, tries=10):
    """Saves and looks on the disk whether it arrived; another program can hold the file."""
    disk = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + path[len("/Game/"):] + ".uasset"
    stamp = lambda: os.path.getmtime(disk) if os.path.exists(disk) else 0.0
    for _ in range(tries):
        before = stamp()
        if eal.save_asset(path, only_if_is_dirty=False) and stamp() > before:
            print("PDPLAY saved", path)
            return
        time.sleep(1)
    check(False, "save " + path)


def parts(bp):
    for handle in sds.k2_gather_subobject_data_for_blueprint(bp):
        obj = BFL.get_object_for_blueprint(BFL.get_data(handle), bp)
        if obj is not None:
            yield handle, obj


def part(bp, name, needed=True):
    found = next((o for _, o in parts(bp) if o.get_name() in (name, name + "_GEN_VARIABLE")), None)
    if needed:
        check(found, "%s has no component %s" % (bp.get_name(), name))
    return found


def values(target, **pairs):
    for key, value in pairs.items():
        target.set_editor_property(key, value)


def copy_with_parent(source, path, native, drop=()):
    """A copy of a root Blueprint with a class of ours as parent."""
    if eal.does_asset_exist(path):
        return load(path)
    check(eal.duplicate_asset(source, path), "copy " + path)
    bp = load(path)
    for graph in drop:
        bel.remove_function_graph(bp, graph)
    bel.reparent_blueprint(bp, native.static_class())
    bel.compile_blueprint(bp)
    return bp


def child_of(native, path):
    if eal.does_asset_exist(path):
        return load(path)
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", native.static_class())
    return tools.create_asset(path.split("/")[-1], path.rsplit("/", 1)[0], unreal.Blueprint, factory)


def child_of_blueprint(parent, path):
    if eal.does_asset_exist(path):
        return load(path)
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", load(parent).generated_class())
    return tools.create_asset(path.split("/")[-1], path.rsplit("/", 1)[0], unreal.Blueprint, factory)


def finish(bp, path, native, then=None):
    """Compiles, sets class values after it (a compile makes a new default object), checks the parent and saves."""
    bel.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    check(isinstance(cdo, native), "%s is no %s" % (path, native.__name__))
    if then:
        then(cdo)
    save(path)
    return bp.generated_class()


def mesh_of(unit, folder=None):
    real = "%s/%s/SK_PD_%s" % (HOME, folder or unit, unit)
    if eal.does_asset_exist(real):
        return load(real)
    print("PDPLAY STAND-IN mesh for", unit)
    if unit in STAND_IN:
        return load(STAND_IN[unit])
    return part(load(LUCHS), "TrackMesh").get_editor_property("skeletal_mesh_asset")


# ---------------------------------------------------------------------------------------------------- sounds
def cue(name, wave, volume):
    path = "%s/Shared/%s" % (HOME, name)
    if eal.does_asset_exist(path):
        return load(path)
    waves = [load(p) for p in (SOUNDS + wave + tail for tail in ("", "_T2", "_T3")) if eal.does_asset_exist(p)]
    factory = unreal.SoundCueFactoryNew()
    factory.set_editor_property("initial_sound_waves", waves)
    made = tools.create_asset(name, HOME + "/Shared", unreal.SoundCue, factory)
    values(made, volume_multiplier=volume, sound_class_object=waves[0].get_editor_property("sound_class_object"))
    save(path)
    return made


def effects(sound, impacts=None):
    vfx = unreal.WeaponVFX()
    single, limit = load(SOUNDS + "Att_PD_Single"), load(SOUNDS + "SC_PurpleDeath_Single")
    values(vfx, launch_sound=sound, launch_attenuation=single, launch_concurrency=limit, impact_attenuation=single, impact_concurrency=limit)
    if impacts:
        values(vfx, surface_impact_effects=impacts)
    return vfx


def impact(effect, sound=None):
    data = unreal.RTSSurfaceImpactData()
    values(data, impact_effect=load(IMPACT + effect), impact_sound=load(IMPACT + sound) if sound else None)
    return data


def quiet_impacts():
    """The stab itself is heard; what it hits shows nothing. Without entries the weapon code reports an error per hit."""
    kind = unreal.RTSSurfaceType
    return {surface: unreal.RTSSurfaceImpactData() for surface in (kind.METAL, kind.FLESH, kind.SAND, kind.STONE, kind.AIR)}


def hard_impacts():
    kind = unreal.RTSSurfaceType
    return {kind.METAL: impact("Air_Default/NS_MediumCaliber_ImpactDefault", "Metal/Variations/Cue_MediumCaliber_MetalImpact_Punch_Concussion"),
            kind.FLESH: impact("Flesh/NS_MediumCaliber_ImpactFlesh"),
            kind.SAND: impact("Sand/NS_MediumCaliber_SandImpact", "Sand/Variations/Cue_MediumCaliber_SandImpact_Bite_Shockwave"),
            kind.STONE: impact("Stone/NS_MediumCaliber_StoneHit", "Stone/Variations/Cue_MediumCaliber_StoneImpact_Aftermath_Concussion"),
            kind.AIR: impact("Air_Default/NS_MediumCaliber_ImpactDefault")}


# ---------------------------------------------------------------------------------------------------- units
def crawler():
    folder = HOME + "/Crawler/"
    sting_bp = child_of(unreal.PDStingWeapon, folder + "BP_PD_CrawlerSting")
    sting = finish(sting_bp, folder + "BP_PD_CrawlerSting", unreal.PDStingWeapon,
                   lambda cdo: values(cdo, stab_vfx=effects(cue("Cue_PD_CrawlerStab", "S_PD_Lancet_Strike", .55), quiet_impacts())))
    bp = copy_with_parent(BP + "/Squads/SquadUnits/RTS_BP_SquadUnit", folder + "BP_PD_Crawler", unreal.PDCrawler)
    body = part(bp, "CharacterMesh0")
    # Soldiers look along +Y of their mesh, the creatures along +X.
    values(body, skeletal_mesh_asset=mesh_of("Crawler"), anim_class=unreal.PDSquadLegsAnimInstance.static_class(),
           relative_rotation=unreal.Rotator(0, 0, 0), relative_location=unreal.Vector(0, 0, -96))
    # The slot keeps a copy of the weapon with the values it had when it was put there. Emptying it first makes a new copy.
    values(part(bp, "Weapon"), child_actor_class=None)
    values(part(bp, "Weapon"), child_actor_class=sting, relative_location=unreal.Vector(0, 0, 0), relative_rotation=unreal.Rotator(0, 0, 0))
    # Hits on flesh show blood; its shell chips like stone.
    unit = finish(bp, folder + "BP_PD_Crawler", unreal.PDCrawler, lambda cdo: values(cdo, physical_material_override=load(SURFACE + "PM_Stone")))
    pack = copy_with_parent(BP + "/Squads/BP_SquadController", folder + "Squad_PD_Crawlers", unreal.PDCrawlerSquad)

    def set_pack(cdo):
        cdo.set_editor_property("Squad Subtype", member(unreal.SquadSubtype, "Squad_PD_Crawlers"))
        cdo.set_editor_property("SquadUnitClasses", [unit] * 6)
    finish(pack, folder + "Squad_PD_Crawlers", unreal.PDCrawlerSquad, set_pack)


def vehicle(name, native, box, radius):
    """@param box Size of the selection area in cm. @param radius Room it takes in a formation."""
    folder = "%s/%s/" % (HOME, name)
    bp = copy_with_parent(BP + "/GroundVehicles/TrackBasedVehicle/RTS_BP_TrackedTankMaster", folder + "BP_PD_" + name, native, ["SetupModules"])
    body = part(bp, "TrackMesh")
    values(body, skeletal_mesh_asset=mesh_of(name), anim_class=unreal.PDVehicleLegsAnimInstance.static_class())
    values(part(bp, "NS_TrackSmokes"), asset=None)
    # Its box is 64 cm at scale 1.
    values(part(bp, "Selectionarea"), relative_scale3d=unreal.Vector(*[side / 64.0 for side in box]), relative_location=unreal.Vector(0, 0, box[2] / 2))
    values(part(bp, "SelectedDecal"), relative_scale3d=unreal.Vector(10, box[1] / 64.0, box[0] / 64.0), relative_location=unreal.Vector(0, 0, 0))
    values(part(bp, "RTS"), formation_unit_inner_radius=radius, unit_voice_line_type=member(unreal.RTSVoiceLineUnitType, "None"))
    values(part(bp, "Health"), relative_widget_offset=unreal.Vector(0, 0, box[2] + 120))
    return bp, folder + "BP_PD_" + name


def set_voice(cdo, loop, death):
    values(cdo, creature_loop=load(SOUNDS + loop) if loop else None, death_sound=load(SOUNDS + death), creature_attenuation=load(SOUNDS + "Att_PD_Single"),
           hit_surface=load(SURFACE + "PM_Stone"))


def ram():
    bp, path = vehicle("Ram", unreal.PDRam, (520, 330, 180), 230.0)
    hull = part(bp, "RamHull", needed=False)
    if hull is None:
        root = next(h for h, _ in parts(bp))
        handle, why = sds.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=root, new_class=unreal.SpikedHullComponent, blueprint_context=bp))
        check(why.is_empty(), "add RamHull %s" % why)
        sds.rename_subobject(handle, unreal.Text("RamHull"))
        hull = BFL.get_object_for_blueprint(BFL.get_data(handle), bp)
    # Only its way through walls, houses and wire. The damage is the drill's.
    for key, value in dict(bM_RamBreaksHeavyWalls=True, bM_RamBreaksHouses=True, M_bClearsObstacles=True, M_ContactDamagePerSecond=0.0, M_RamDamage=0.0).items():
        hull.set_editor_property(key, value)
    values(part(bp, "Drill"), drill_vfx=effects(cue("Cue_PD_RamDrill", "S_PD_Tusk_Strike", .8), hard_impacts()))
    finish(bp, path, unreal.PDRam, lambda cdo: set_voice(cdo, None, "S_PD_Tusk_Death"))


def quill():
    folder = HOME + "/QuillWalker/"
    gun = child_of(unreal.PDQuillTurret, folder + "BP_PD_QuillTurret")
    values(part(gun, "QuillMesh"), skeletal_mesh_asset=mesh_of("QuillWalker_Quill", "QuillWalker"))
    turret = finish(gun, folder + "BP_PD_QuillTurret", unreal.PDQuillTurret,
                    lambda cdo: values(cdo, flying_quill=load(MESHES + "SM_PD_Needle"), quill_vfx=effects(cue("Cue_PD_QuillShot", "S_PD_Quill_Strike", 1.0), hard_impacts())))
    bp, path = vehicle("QuillWalker", unreal.PDQuillWalker, (560, 560, 520), 280.0)

    # A tank steers through a bend unless its next point is near; this one has legs and turns where it stands.
    control = child_of_blueprint(BP + "/GroundVehicles/TrackBasedVehicle/RTS_BP_TrackedAI_Controller", folder + "BP_PD_QuillWalkerControl")
    values(part(control, "PathFollowingComponent"), dead_zone_distance=100000.0, dead_zone_angle=35.0, dead_zone_exit_angle_offset=20.0)
    controller = finish(control, folder + "BP_PD_QuillWalkerControl", unreal.AITrackTank)

    def set_walker(cdo):
        values(cdo, ai_controller_class=controller)
        set_voice(cdo, None, "S_PD_Quill_Death")
        values(cdo, quill_turret_class=turret)
    finish(bp, path, unreal.PDQuillWalker, set_walker)


# ---------------------------------------------------------------------------------------------------- spawner
def spawner():
    """Adds or corrects only our three rows."""
    bp = load(SPAWNER)
    cdo = unreal.get_default_object(bp.generated_class())
    rows = [("SetupGerSquads", unreal.SquadTrainingOptionSetup, "squad_subtype", member(unreal.SquadSubtype, "Squad_PD_Crawlers"), "Crawler/Squad_PD_Crawlers"),
            ("SetupMediumGerVehicles", unreal.TankTrainingOptionSetup, "tank_subtype", member(unreal.TankSubtype, "Tank_PD_Ram"), "Ram/BP_PD_Ram"),
            ("SetupMediumGerVehicles", unreal.TankTrainingOptionSetup, "tank_subtype", member(unreal.TankSubtype, "Tank_PD_QuillWalker"), "QuillWalker/BP_PD_QuillWalker")]
    changed = False
    for array, row_type, key, subtype, asset in rows:
        have = list(cdo.get_editor_property(array))
        unit = load(HOME + "/" + asset).generated_class()
        ours = [r for r in have if r.get_editor_property(key) == subtype]
        if len(ours) == 1 and ours[0].get_editor_property("unit_class") == unit:
            continue
        row = row_type()
        values(row, **{key: subtype, "unit_class": unit})
        if not changed:
            bp.modify()
        changed = True
        cdo.set_editor_property(array, [r for r in have if r.get_editor_property(key) != subtype] + [row])
        print("PDPLAY spawner", array, len(have), "->", len(cdo.get_editor_property(array)))
    if changed:
        save(SPAWNER)


for name, step in dict(crawler=crawler, ram=ram, quill=quill, spawner=spawner).items():
    if name in STEPS:
        try:
            step()
        except Exception as error:                                                 # the other units are still made
            check(False, "%s: %s %s" % (name, type(error).__name__, error))
print("PDPLAY_DONE step=%s errors=%d" % ("+".join(STEPS), len(fails)))
