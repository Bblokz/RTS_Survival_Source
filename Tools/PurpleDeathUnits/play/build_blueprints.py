"""Makes the Blueprints of the units of the Purple Death and enters them in the async spawner. Can be run again.
Run with run_py.sh. PDP_STEPS (default all but spawner): crawler,ram,quill,latcher,burster,bloom,husk,carrier,clouds,husksquad,spawner. "spawner" is only for run_spawner.sh, which takes the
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
STEPS = os.environ.get("PDP_STEPS", "crawler,ram,quill,latcher,burster,bloom,husk,carrier,clouds,husksquad").split(",")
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
def corpse_time(mesh, seconds):
    """How long a dead Crawler is there; it sinks away in the last 1.6 s. The other values of the legs stay as they are."""
    data = [d for d in mesh.get_editor_property("asset_user_data") if d is not None]
    legs = next((d for d in data if isinstance(d, unreal.PDLegsData)), None)
    if legs is None:
        legs = unreal.new_object(unreal.PDLegsData, mesh)
        mesh.set_editor_property("asset_user_data", data + [legs])
    tuning = legs.get_editor_property("tuning")
    if abs(tuning.get_editor_property("death_seconds") - seconds) < 0.01:
        return
    values(tuning, death_seconds=seconds)
    legs.set_editor_property("tuning", tuning)
    save(mesh.get_path_name().split(".")[0])


def crawler():
    folder = HOME + "/Crawler/"
    if eal.does_asset_exist(folder + "SK_PD_Crawler"):
        corpse_time(load(folder + "SK_PD_Crawler"), 8.0)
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
    values(part(bp, "ContactWeapon"), contact_vfx=effects(cue("Cue_PD_RamDrill", "S_PD_Tusk_Strike", .8), hard_impacts()))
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
        values(cdo, turret_class=turret)
    finish(bp, path, unreal.PDQuillWalker, set_walker)


def turns_on_the_spot(folder, name):
    """A tank steers through a bend unless its next point is near; a creature on legs turns where it stands."""
    control = child_of_blueprint(BP + "/GroundVehicles/TrackBasedVehicle/RTS_BP_TrackedAI_Controller", folder + name)
    values(part(control, "PathFollowingComponent"), dead_zone_distance=100000.0, dead_zone_angle=35.0, dead_zone_exit_angle_offset=20.0)
    return finish(control, folder + name, unreal.AITrackTank)


def latcher():
    bp, path = vehicle("Latcher", unreal.PDLatcher, (480, 480, 300), 230.0)
    values(part(bp, "ContactWeapon"), contact_vfx=effects(cue("Cue_PD_LatcherSting", "S_PD_Lancet_Strike", .8), quiet_impacts()))
    controller = turns_on_the_spot(HOME + "/Latcher/", "BP_PD_LatcherControl")

    def set_latcher(cdo):
        set_voice(cdo, None, "S_PD_Lancet_BreakOut")
        # Only named here, so that a packaged game contains it: the legs load it by its path.
        values(cdo, ai_controller_class=controller, grab_shapes=load(HOME + "/Legs/DA_PD_GrabShapes"))
    finish(bp, path, unreal.PDLatcher, set_latcher)


def burster():
    bp, path = vehicle("Burster", unreal.PDBurster, (400, 250, 170), 170.0)
    controller = turns_on_the_spot(HOME + "/Burster/", "BP_PD_BursterControl")
    # The effects of the heavy mine whose charge it carries. As text: Python may not set the fields of this struct one by one.
    vfx = load(IMPACT + "Air_Default/NS_MediumCaliber_HighExplosive_DefaultImpact")
    sfx = load("/Game/RTS_Survival/Sounds/WeaponSounds/Mines/MediumExpl/Cue_MediumMine_Explode")
    burst = unreal.CollapseFX()
    burst.import_text('(CollapseVfx="%s",VfxScale=(X=2,Y=2,Z=2),CollapseSfx="%s",SfxAttenuation="%s")'
                      % (vfx.get_path_name(), sfx.get_path_name(), load(SOUNDS + "Att_PD_Single").get_path_name()))
    check(burst.collapse_vfx == vfx and burst.collapse_sfx == sfx, "effects of the burst")

    def set_burster(cdo):
        set_voice(cdo, None, "S_PurpleDeath_NestBurst")
        values(cdo, ai_controller_class=controller, burst_fx=burst, swell_sound=load(SOUNDS + "S_PD_Tusk_Warning"))
    finish(bp, path, unreal.PDBurster, set_burster)


def pod_mark():
    """The circle where a pod lands: the ring this game already shows where a rocket or a heavy shell comes down."""
    path = HOME + "/MortarBloom/MI_PD_PodMark"
    if eal.does_asset_exist(path):
        look = load(path)
    else:
        look = tools.create_asset("MI_PD_PodMark", HOME + "/MortarBloom", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    unreal.MaterialEditingLibrary.set_material_instance_parent(look, load("/Game/RTS_Survival/Materials/AimMaterials/TargetAreas/M_TargetArea_V2Rocket"))
    save(path)
    return look


def bloom():
    folder = HOME + "/MortarBloom/"
    tube = child_of(unreal.PDPodTube, folder + "BP_PD_PodTube")
    values(part(tube, "TubeMesh"), skeletal_mesh_asset=load(folder + "SK_PD_MortarBloom_Tube"), anim_class=unreal.PDThrowTubeAnimInstance.static_class())
    mark = pod_mark()
    burst = {kind: impact("Air_Default/NS_MediumCaliber_HighExplosive_DefaultImpact", "Sand/Variations/Cue_MediumCaliber_SandImpact_Bite_Shockwave")
             for kind in (unreal.RTSSurfaceType.METAL, unreal.RTSSurfaceType.FLESH, unreal.RTSSurfaceType.SAND, unreal.RTSSurfaceType.STONE, unreal.RTSSurfaceType.AIR)}
    turret = finish(tube, folder + "BP_PD_PodTube", unreal.PDPodTube,
                    lambda cdo: values(cdo, flying_pod=load(folder + "SM_PD_SporePod"), mark_material=mark, descent_sound=load(SOUNDS + "S_PD_Scythe_WindUp"),
                                       pod_vfx=effects(cue("Cue_PD_PodThrow", "S_PD_Scythe_Strike", 1.0), burst)))
    bp, path = vehicle("MortarBloom", unreal.PDMortarBloom, (600, 600, 420), 300.0)
    controller = turns_on_the_spot(folder, "BP_PD_MortarBloomControl")

    def set_bloom(cdo):
        set_voice(cdo, None, "S_PD_Scythe_Death")
        values(cdo, ai_controller_class=controller, turret_class=turret)
    finish(bp, path, unreal.PDMortarBloom, set_bloom)


def husk():
    folder = HOME + "/HuskTank/"
    path = folder + "BP_PD_HuskTank"
    bp = child_of_blueprint(BP + "/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Rus_Vehicle_T3485", path)
    growth = part(bp, "HuskGrowth", needed=False)
    if growth is None:
        root = next(h for h, _ in parts(bp))
        handle, why = sds.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=root, new_class=unreal.PDHuskGrowthComponent, blueprint_context=bp))
        check(why.is_empty(), "add HuskGrowth %s" % why)
        sds.rename_subobject(handle, unreal.Text("HuskGrowth"))
        growth = BFL.get_object_for_blueprint(BFL.get_data(handle), bp)
    values(growth, hull_growth=load(folder + "SK_PD_HuskTank_Hull"), turret_growth=load(folder + "SK_PD_HuskTank_Turret"),
           husk_armor=load(folder + "MI_PD_HuskTank_Armour"))
    unit = part(bp, "RTS")
    unit.set_editor_property("M_TankSubtypeVersion", member(unreal.TankSubtype, "Tank_PD_HuskTank"))
    values(unit, unit_voice_line_type=member(unreal.RTSVoiceLineUnitType, "None"))

    def set_husk(cdo):
        # Nobody lives in there: nobody climbs out and no bodies are thrown.
        cdo.set_editor_property("bM_OverrideCrewEscapeSizeClass", True)
        cdo.set_editor_property("M_CrewEscapeSizeClassOverride", member(unreal.CrewEscapeSizeClass, "None"))
    finish(bp, path, unreal.TrackedTankMaster, set_husk)


def carrier():
    bp, path = vehicle("Carrier", unreal.PDCarrier, (620, 620, 1000), 300.0)
    values(part(bp, "TrackMesh"), anim_class=unreal.PDCarrierAnimInstance.static_class())
    # The bar of a half-track: it also shows how many hang on it.
    bar = load(BP + "/GameUI/InLevelAttachmentWidgets/GarrisonHealthBars/W_Bp_GarrisonHpBar").generated_class()
    values(part(bp, "Health"), health_bar_widget_class=bar)
    finish(bp, path, unreal.PDCarrier, lambda cdo: set_voice(cdo, None, "S_PD_Scythe_Death"))


def cloud(name, native, box, death):
    """@param box Size of the selection area in cm."""
    bp, path = vehicle(name, native, box, min(box[0], 600) / 2.0)
    # The ball that weapons aim at; the class hides it. Its anim class does nothing, but every tank is asked for one.
    values(part(bp, "TrackMesh"), skeletal_mesh_asset=load(HOME + "/Shared/SK_PD_CloudBody"),
           anim_class=unreal.load_class(None, "/Script/RTS_Survival.ChassisAnimInstance"))
    values(part(bp, "Cloud"), static_mesh=load("%s/%s/SM_PD_%s" % (HOME, name, name)))
    # One glass or iron fly is not worth a chip of stone: what flies through it hits nothing.
    finish(bp, path, native, lambda cdo: (set_voice(cdo, None, death), values(cdo, hit_surface=None)))


def clouds():
    cloud("PurpleSwarm", unreal.PDPurpleSwarm, (800, 800, 380), "S_PD_Needle_Death" if eal.does_asset_exist(SOUNDS + "S_PD_Needle_Death") else "S_PD_Lancet_BreakOut")
    cloud("RustSwarm", unreal.PDRustSwarm, (850, 850, 400), "S_PD_Lancet_BreakOut")
    cloud("SporeFog", unreal.PDSporeFog, (1400, 1400, 420), "S_PurpleDeath_NestBurst")


def husk_squad():
    """The soldiers of the Mosin squad with a growth on them: same mesh, clips and rifle, read from their own Blueprint."""
    folder = HOME + "/HuskSquad/"
    soldier = load(BP + "/Squads/SquadUnits/Rus/RusBasic/Rus_Inf_Mosin")
    was_body, was_weapon = part(soldier, "CharacterMesh0"), part(soldier, "Weapon")
    rifle = was_weapon.get_editor_property("child_actor_class")
    check(rifle, "rifle of the Mosin soldier")
    body_mesh = was_body.get_editor_property("skeletal_mesh_asset")
    vfx = load("/Game/RTS_Survival/SpecialEffects/Realistic_Starter_VFX_Pack/Particles/Blood/P_Blood_Splat_3d_Converted")
    sfx = cue("Cue_PD_HeadBurst", "S_PurpleDeath_NestBurst", 1.0)
    burst = unreal.CollapseFX()
    burst.import_text('(CollapseVfx="%s",VfxScale=(X=1,Y=1,Z=1),CollapseSfx="%s",SfxAttenuation="%s")'
                      % (vfx.get_path_name(), sfx.get_path_name(), load(SOUNDS + "Att_PD_Single").get_path_name()))
    check(burst.collapse_vfx == vfx and burst.collapse_sfx == sfx, "effects of the bursting head")
    # Which bone the glass head hangs on and where its middle is, measured on the three meshes.
    heads = dict(A=("spine_03", (7.29, -56.12, 195.70)), B=("head", (-10.58, -34.16, 217.30)), C=("spine_02", (-35.93, -65.75, 165.31)))
    units = []
    for letter, (bone, middle) in heads.items():
        path = folder + "BP_PD_Husk_" + letter
        bp = copy_with_parent(BP + "/Squads/SquadUnits/RTS_BP_SquadUnit", path, unreal.PDHuskSoldier)
        values(part(bp, "CharacterMesh0"), skeletal_mesh_asset=body_mesh, anim_class=was_body.get_editor_property("anim_class"),
               override_materials=[load(folder + "MI_PD_HuskSquad_Uniform")])
        weapon = part(bp, "Weapon")
        # The slot keeps a copy of the weapon with the values it had when it was put there. Emptying it first makes a new copy.
        values(weapon, child_actor_class=None)
        values(weapon, child_actor_class=rifle, relative_location=was_weapon.get_editor_property("relative_location"),
               relative_rotation=was_weapon.get_editor_property("relative_rotation"))
        values(part(bp, "RTS"), unit_voice_line_type=member(unreal.RTSVoiceLineUnitType, "None"))

        def set_soldier(cdo, letter=letter, bone=bone, middle=middle):
            values(cdo, growth=load(folder + "SK_PD_HuskSquad_" + letter), head_bone=bone, head_center=unreal.Vector(*middle),
                   head_burst=burst, physical_material_override=load(SURFACE + "PM_Flesh"))
        units.append(finish(bp, path, unreal.PDHuskSoldier, set_soldier))
    mosin = unreal.get_default_object(load(BP + "/Squads/Rus/Rus_Squad_Mosin").generated_class())
    size = len(mosin.get_editor_property("SquadUnitClasses"))
    print("PDPLAY men in the Mosin squad", size)
    squad = copy_with_parent(BP + "/Squads/BP_SquadController", folder + "Squad_PD_HuskSquad", unreal.PDHuskSquad)

    def set_squad(cdo):
        cdo.set_editor_property("Squad Subtype", member(unreal.SquadSubtype, "Squad_PD_HuskSquad"))
        cdo.set_editor_property("SquadUnitClasses", [units[i % len(units)] for i in range(size)])
    finish(squad, folder + "Squad_PD_HuskSquad", unreal.PDHuskSquad, set_squad)


# ---------------------------------------------------------------------------------------------------- spawner
def spawner():
    """Adds or corrects only our own rows."""
    bp = load(SPAWNER)
    cdo = unreal.get_default_object(bp.generated_class())
    rows = [("SetupGerSquads", unreal.SquadTrainingOptionSetup, "squad_subtype", member(unreal.SquadSubtype, "Squad_PD_" + name), "%s/Squad_PD_%s" % (folder, name))
            for folder, name in (("Crawler", "Crawlers"), ("HuskSquad", "HuskSquad"))]
    rows += [("SetupMediumGerVehicles", unreal.TankTrainingOptionSetup, "tank_subtype", member(unreal.TankSubtype, "Tank_PD_" + name), "%s/BP_PD_%s" % (name, name))
             for name in ("Ram", "QuillWalker", "Latcher", "Burster", "MortarBloom", "HuskTank", "Carrier", "PurpleSwarm", "RustSwarm", "SporeFog")]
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


for name, step in dict(crawler=crawler, ram=ram, quill=quill, latcher=latcher, burster=burster, bloom=bloom, husk=husk, carrier=carrier, clouds=clouds, husksquad=husk_squad, spawner=spawner).items():
    if name in STEPS:
        try:
            step()
        except Exception as error:                                                 # the other units are still made
            check(False, "%s: %s %s" % (name, type(error).__name__, error))
print("PDPLAY_DONE step=%s errors=%d" % ("+".join(STEPS), len(fails)))
