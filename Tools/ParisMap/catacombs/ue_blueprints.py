"""Step 2: the Blueprints of the catacomb package. Commandlet (-nullrhi is fine). Needs ue_import.py and the C++ classes
AParisCatacombEntrance and AParisContainmentStation. Re-applies everything on every run; components that left the layout go away.
Last line: PARIS_CATA RESULT blueprints OK | FAIL"""
import importlib.util
import os
import sys
import traceback

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/catacombs")
import cata_ue_common as c  # noqa: E402
import cover_build as cb  # noqa: E402

SDL = unreal.SubobjectDataBlueprintFunctionLibrary
CRUSH_BASE = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Furniture/Blueprints/BP_BerlinFurniture_Base"
BURST_FX = "/Game/RTS_Survival/ImpactSfxVfx/4SuperHeavyCalibre/Stone/NS_RTSDebrisExplosion_Huge"
BURST_CUE = "/Game/RTS_Survival/Sounds/Explosions/Debris/CityLarge/Cue_RTSDebris_HugeExplosion"
BURST_ATT = "/Game/RTS_Survival/Sounds/Settings/Explosions/Att_Explosion_Tank"
PUMP_LOOP = "/Game/RTS_Survival/Blueprints/Environment/Berlin/ForgeStation/Sounds/S_ForgeStation_PumpLoop"
PUMP_ATT = "/Game/RTS_Survival/Sounds/Settings/Ambience/Att_BerlinSpot"
ENTRANCES = ("Pavilion", "Quarry", "Street")
# half sizes of the walkable obstacle (x, y) and its centre offset in x, part space; same table as cata_layout.BLOCK
BLOCK = dict(silo=(250, 190, 35), tank_v=(185, 185, 0), tank_h=(132, 305, 0), pump=(165, 245, 0), cabinet=(140, 195, 0), mast=(75, 75, 0),
             lamp=(34, 34, 0), drip_rack=(120, 300, 0), condenser=(160, 270, 0))
# lights in part space: (x, y, z, candela, radius, colour)
WARM, PLUM = (1.0, 0.78, 0.46), (0.62, 0.22, 0.75)
LIGHTS = {"lamp": [(-112, 0, 415, 14.0, 850, WARM)], "cabinet": [(-140, 0, 215, 6.0, 420, WARM)], "mast": [(0, 0, 985, 1.2, 900, PLUM)],
          "drip_rack": [(-150, 0, 330, 6.0, 500, (1.0, 0.72, 0.25))]}
CRUSH = "/Game/RTS_Survival/Sounds/Environment/KurskCrush/Cue_KU_Crush_"
FARM = "/Game/RTS_Survival/Blueprints/Environment/CrushableInstancedActor/FarmCrops/Effects/"
DUST = "/Game/RTS_Survival/ImpactSfxVfx/5Artillery/Stone/NS_Artillery_StoneImpact"
CHAR, NONE = "RTS_NavArea_BlockChar", None
# name: mesh, remnant, nav area (None = no navigation), health, damage reduction, cue, tip speed, sink cm, seconds, aim height, running
CRUSHABLES = {
    "Sandbags": ("SM_ParisStation_Sandbags", "SandbagsCrushed", CHAR, 420, 5, "Rock", .10, 95, 1.0, 45, 1),
    "Drums": ("SM_ParisStation_Drums", "DrumsCrushed", CHAR, 180, 0, "ScrapMetal", .16, 180, 1.0, 60, 1),
    "Pipe": ("SM_ParisPipe_Straight", "PipeCrushed", CHAR, 220, 2, "ScrapMetal", .06, 75, .9, 45, 1),
    "PipeValve": ("SM_ParisPipe_Valve", "PipeCrushed", CHAR, 260, 2, "ScrapMetal", .10, 130, 1.0, 45, 1),
    "PipeDive": ("SM_ParisPipe_Dive", "PipeCrushed", CHAR, 260, 2, "ScrapMetal", .06, 85, .9, 40, 1),
    "PipeBlock": ("SM_ParisPipe_Block", "PipeCrushed", CHAR, 320, 4, "Rock", .10, 110, 1.0, 45, 1),
    "Marker": ("SM_ParisPipe_Marker", "MarkerCrushed", NONE, 60, 0, "FenceWood", .85, 12, .8, 80, 1),
}
REMNANTS = {"SandbagsCrushed": ("SM_ParisStation_SandbagsCrushed", DUST, .35, 20), "DrumsCrushed": ("SM_ParisStation_DrumsCrushed", DUST, .25, 25),
            "PipeCrushed": ("SM_ParisPipe_StraightCrushed", DUST, .3, 20), "MarkerCrushed": ("SM_ParisPipe_MarkerCrushed", None, 0, 0)}


def kursk():
    """setup_crush_mesh and build_remnant of the Kursk crushables, on a private copy that writes into our folder"""
    path = c.ROOT + "Source/Tools/SkirmishMaps/Kursk/Destructibles/ku_dest_blueprints.py"
    spec = importlib.util.spec_from_file_location("ku_dest_blueprints", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    module.HOME = c.HOME
    module.mesh = lambda name: c.load(c.MESHES + "/" + name)
    return module


def blueprint(name, parent):
    path = c.HOME + "/" + name
    if c.EAL.does_asset_exist(path):
        return c.load(path)
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", parent)
    return c.TOOLS.create_asset(name, c.HOME, unreal.Blueprint, factory)


def finish(bp):
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    c.save(bp)


def native(name):
    cls = unreal.load_class(None, "/Script/RTS_Survival." + name)
    if cls is None:
        raise RuntimeError("C++ class missing in this DLL: " + name)
    return cls


def entrance(name):
    bp = blueprint("BP_ParisCatacomb_" + name, native("ParisCatacombEntrance"))
    named = cb._named(bp)
    cb._own(bp, named, "EntranceRoot").set_editor_property("mobility", unreal.ComponentMobility.STATIC)
    for part, state in (("SealedMesh", "Sealed"), ("BurstMesh", "Burst")):
        comp = cb._own(bp, named, part)
        comp.set_editor_property("static_mesh", c.load(f"{c.MESHES}/SM_ParisCata_{name}_{state}"))
        comp.set_editor_property("mobility", unreal.ComponentMobility.STATIC)
        comp.set_default_custom_primitive_data_float(c.RUNNING_SLOT, 1.0)
    if name == "Pavilion":                                                  # its corners stand further out than the shared hexagon
        cb._own(bp, named, "NavBlockA").set_editor_property("box_extent", unreal.Vector(660, 660, 200))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    fx = cdo.get_editor_property("burst_effects")
    fx.set_editor_property("effect", c.load(BURST_FX))
    fx.set_editor_property("effect_scale", 1.0)
    fx.set_editor_property("sound", c.load(BURST_CUE))
    fx.set_editor_property("sound_attenuation", c.load(BURST_ATT))
    cdo.set_editor_property("burst_effects", fx)
    finish(bp)


def place(comp, x, y, z, yaw=0.0):
    comp.set_editor_property("relative_location", unreal.Vector(x, y, z))
    comp.set_editor_property("relative_rotation", unreal.Rotator(roll=0, pitch=0, yaw=yaw))


def turned(part, x, y):
    """part space to station space"""
    v = unreal.MathLibrary.rotate_angle_axis(unreal.Vector(x, y, 0), part["yaw"], unreal.Vector(0, 0, 1))
    return part["x"] + v.x, part["y"] + v.y


def station(name, row):
    bp = blueprint("BP_ParisStation_" + name, native("ParisContainmentStation"))
    named = cb._named(bp)
    root = named["StationRoot"][0]
    # static parts only attach to a static root; otherwise they stay near the world's origin
    cb._own(bp, named, "StationRoot").set_editor_property("mobility", unreal.ComponentMobility.STATIC)
    wanted, count = [], {}
    for part in row["parts"]:
        kind = part["part"]
        count[kind] = count.get(kind, 0) + 1
        key = "%s_%d" % (kind.title().replace("_", ""), count[kind])
        wanted.append((key, unreal.StaticMeshComponent, part, None))
        wanted.append(("Nav_" + key, unreal.BoxComponent, part, None))
        for i, light in enumerate(LIGHTS.get(kind, ())):
            wanted.append((f"Light{i}_{key}", unreal.PointLightComponent, part, light))
        if kind == "pump":
            wanted.append(("Sound_" + key, unreal.AudioComponent, part, None))
    names = {w[0] for w in wanted}
    named = cb._named(bp)
    for extra in [n for n in named if not n.startswith("__") and n != "StationRoot" and n not in names]:
        cb.SDS.delete_subobject(named["__actor__"][0], named[extra][0], bp)
    for key, cls, _, _ in wanted:
        if key not in named:
            cb._add_component(bp, root, cls, key)
    named = cb._named(bp)
    for key, cls, part, light in wanted:
        comp = SDL.get_object(named[key][1])
        if cls is unreal.StaticMeshComponent:
            comp.set_editor_property("static_mesh", c.load(c.MESHES + "/" + part["mesh"]))
            comp.set_editor_property("mobility", unreal.ComponentMobility.STATIC)
            comp.set_editor_property("can_ever_affect_navigation", False)
            comp.set_editor_property("receives_decals", False)
            comp.set_default_custom_primitive_data_float(c.RUNNING_SLOT, 1.0)
            place(comp, part["x"], part["y"], 0, part["yaw"])
        elif cls is unreal.BoxComponent:
            hx, hy, ox = BLOCK[part["part"]]
            x, y = turned(part, ox, 0)
            cb.setup_nav_box(comp, dict(cx=x, cy=y, hu=hx, hv=hy, yaw=part["yaw"], z0=-80, z1=180))
        elif cls is unreal.PointLightComponent:
            lx, ly, lz, power, radius, colour = light
            x, y = turned(part, lx, ly)
            place(comp, x, y, lz)
            comp.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
            comp.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
            comp.set_editor_property("intensity", power)
            comp.set_editor_property("attenuation_radius", radius)
            comp.set_editor_property("light_color", unreal.Color(r=int(colour[0] * 255), g=int(colour[1] * 255), b=int(colour[2] * 255), a=255))
            comp.set_editor_property("cast_shadows", False)
            comp.set_editor_property("max_draw_distance", 9000.0)
            comp.set_editor_property("max_distance_fade_range", 1500.0)
        else:
            x, y = turned(part, 0, 0)
            place(comp, x, y, 100)
            comp.set_editor_property("sound", c.load(PUMP_LOOP))
            comp.set_editor_property("attenuation_settings", c.load(PUMP_ATT))
            comp.set_editor_property("volume_multiplier", 0.55)
            comp.set_editor_property("auto_activate", False)
    finish(bp)
    return len(wanted)


def crushable(ku, name, row):
    mesh_name, remnant, area, health, dr, cue, tip, sink, seconds, aim, running = row
    base = c.load(CRUSH_BASE)
    bp = blueprint("BP_ParisCata_" + name, base.generated_class())
    mesh, sound = c.load(c.MESHES + "/" + mesh_name), c.load(CRUSH + cue)
    named = cb._named(bp)
    main = cb._own(bp, named, "MainMesh")
    ku.setup_crush_mesh(main, mesh)
    main.set_default_custom_primitive_data_float(c.RUNNING_SLOT, float(running))
    points = [p for hull in cb.hull_points(mesh) for p in hull]
    lo, hi = ([f(p[i] for p in points) for i in (0, 1)] for f in (min, max))
    box = cb._own(bp, named, "NavBlock")
    cb.setup_nav_box(box, dict(cx=(lo[0] + hi[0]) / 2, cy=(lo[1] + hi[1]) / 2, hu=max(25, (hi[0] - lo[0]) / 2), hv=max(25, (hi[1] - lo[1]) / 2), yaw=0.0, z0=-60.0, z1=125.0),
                     cb.nav_area_class(area or CHAR))
    box.set_editor_property("can_ever_affect_navigation", area is not None)
    holes = cb._own(bp, named, "WallHoleDamage")                             # no shell holes: these pieces are too small to need them
    holes.set_editor_property("WallMeshComponentName", "MainMesh")
    holes.set_editor_property("DamagedMaterials", [])
    holes.set_editor_property("DebrisMeshes", [])
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    for key, value in {"health": float(health), "damage_reduction": float(dr), "aim_offset_points": [unreal.Vector(0.0, 0.0, float(aim))],
                       "CrushDestructionType": unreal.CrushDestructionType.ANY_TANK, "CrushTipSpeedScale": tip, "CrushSinkDeltaZ": float(sink),
                       "CrushSinkTime": seconds, "CrushSound": sound,
                       "vertical_collapse_remnant_class": c.load(c.HOME + "/BP_ParisCata_Remnant_" + remnant).generated_class()}.items():
        cdo.set_editor_property(key, value)
    finish(bp)


ONLY_STATIONS = "D:/UE5Projects/RTS_Survival/Saved/Paris/catacombs/only_stations"


def run():
    problems = []
    try:
        if os.path.exists(ONLY_STATIONS):                                       # quick run after a change of the layout or the lights
            for name, row in c.table("layout.json")["stations"].items():
                c.log(f"BP_ParisStation_{name}: {station(name, row)} components")
            c.log("RESULT blueprints OK (stations only)")
            return
        ku = kursk()
        before = ku.base_snapshot()
        for name in ENTRANCES:
            entrance(name)
        for name, row in c.table("layout.json")["stations"].items():
            c.log(f"BP_ParisStation_{name}: {station(name, row)} components")
        for name, (mesh, puff, scale, z) in REMNANTS.items():
            ku.build_remnant("BP_ParisCata_Remnant_" + name, dict(mesh=mesh, puff=puff, scale=scale, z=float(z)))
        for name, row in CRUSHABLES.items():
            crushable(ku, name, row)
        if ku.base_snapshot() != before:
            problems.append("a Berlin base Blueprint changed in memory (not saved)")
    except Exception as error:  # noqa: BLE001
        c.log(traceback.format_exc())
        problems.append(repr(error))
    c.log("RESULT blueprints " + ("OK" if not problems else "FAIL " + "; ".join(problems)[:1500]))


run()
