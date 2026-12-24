"""Raised German Pak 40 pit concepts: lay out each design in a throwaway editor and take viewport pictures.

Nothing is saved. Run (rendering editor, not -nullrhi):
  UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject -ini:...EditorStartupMap=<map> -ExecCmds="py <this file>"
     -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -log=PR_render.log
Reads Saved/GerPakRaised/scenes/<id>.json (written by the Blender generator wp_concepts.py) and imports
Saved/GerPakRaised/scenes/<id>.fbx into /Game/_BPConcepts (in memory only). Pictures go to
Saved/GerPakRaised/shots/<id>_<camera>.png. Env PR_ONLY=A,B limits the designs.
"""
import json
import math
import os

import unreal

SAVED = os.path.join(unreal.Paths.project_saved_dir(), "RusBoforsPit").replace("\\", "/")
SCENES = SAVED + "/scenes/"
SHOTS = SAVED + "/shots/"
os.makedirs(SHOTS, exist_ok=True)
ONLY = [s for s in os.environ.get("PR_ONLY", "").split(",") if s]
_ORIGIN_ENV = os.environ.get("PR_ORIGIN", "0,0,0")
ORIGIN = [0.0, 0.0, 0.0] if _ORIGIN_ENV.startswith("start") else [float(v) for v in _ORIGIN_ENV.split(",")]
RES = [int(v) for v in os.environ.get("PR_RES", "1920,1080").split(",")]

B_ = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/"
MATERIALS = {
    "BP_Conc": B_ + "RusBunkers/Materials/MI_Rus_BunkerConcrete_05", "BP_ConcDark": B_ + "RusBunkers/Materials/M_RusBunker_Concrete",
    "BP_Steel": "/Game/RTS_Survival/Blueprints/Environment/Trenches/TrenchPositions/Materials/M_TrenchPosition_Steel",
    "BP_Brass": "/Game/RTS_Survival/Meshes/Props/Ammo/Materials/M_messingAmmo",
    "BP_Wood": "/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/GerBuildingAtlassing/M_GerCamoConcretePalet_Atlas",
    "BP_Bag": "/Game/SandBagPack/Materials/MI_Rus_SandBag_01", "BP_Net": B_ + "RusBunkers/Materials/M_Rus_CamoNet",
}
PAINT = {"BP_Red": (.62, .025, .015), "BP_White": (.95, .88, .72), "BP_Tip": (.10, .11, .09)}


def make_paint():
    """In-memory paints: colour x the bunker concrete texture, so the stars look weathered."""
    mel = unreal.MaterialEditingLibrary
    for n, c in PAINT.items():
        m = unreal.AssetToolsHelpers.get_asset_tools().create_asset(n, "/Game/_BPConcepts", unreal.Material, unreal.MaterialFactoryNew())
        t = mel.create_material_expression(m, unreal.MaterialExpressionTextureSample)
        t.set_editor_property("texture", unreal.load_asset(B_ + "RusBunkers/Materials/T_concrete2_bc"))
        k = mel.create_material_expression(m, unreal.MaterialExpressionConstant3Vector); k.set_editor_property("constant", unreal.LinearColor(c[0] * 2, c[1] * 2, c[2] * 2, 1))
        x = mel.create_material_expression(m, unreal.MaterialExpressionMultiply)
        mel.connect_material_expressions(t, "RGB", x, "A"); mel.connect_material_expressions(k, "", x, "B")
        r = mel.create_material_expression(m, unreal.MaterialExpressionConstant); r.set_editor_property("r", .75)
        mel.connect_material_property(x, "", unreal.MaterialProperty.MP_BASE_COLOR); mel.connect_material_property(r, "", unreal.MaterialProperty.MP_ROUGHNESS)
        mel.recompile_material(m); MATERIALS[n] = "/Game/_BPConcepts/" + n


GUN_FALLBACK_MATERIAL = "/Game/RTS_Survival/Blueprints/Turrets/Russian/HullWeapons/Meshes/M_IS2"
WALL_MESH = "/Game/RTS_Survival/Meshes/RustedRefinery/SM_RustedRefinery_WalkableWall"
WALL_BP = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Wall/Rus_Building_Wall_Soviet"
LOG = []

eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)


def log(msg):
    print("PR_RENDER " + msg)
    LOG.append(msg)


YAW = float(os.environ.get("PR_YAW", "0"))
CUR = {"yaw": YAW}


def W(p):
    """Design point (cm) -> world point: rotated by PR_YAW about the design origin, then moved to ORIGIN."""
    c, s_ = math.cos(math.radians(CUR["yaw"])), math.sin(math.radians(CUR["yaw"]))
    return [p[0] * c - p[1] * s_ + ORIGIN[0], p[0] * s_ + p[1] * c + ORIGIN[1], p[2] + ORIGIN[2]]


def V(p):
    return unreal.Vector(*W(p))


def R(r):
    r = r or (0, 0, 0)
    return unreal.Rotator(roll=r[2], pitch=r[0], yaw=r[1] + CUR["yaw"])


def import_fbx(design):
    path = SCENES + design + ".fbx"
    if not os.path.exists(path):
        return None
    task = unreal.AssetImportTask()
    task.filename = path
    task.destination_path = "/Game/_BPConcepts"
    task.destination_name = "SM_PR_" + design
    task.automated = True
    task.save = False
    task.replace_existing = True
    opts = unreal.FbxImportUI()
    opts.import_mesh = True
    opts.import_materials = False
    opts.import_textures = False
    opts.import_as_skeletal = False
    opts.static_mesh_import_data.combine_meshes = True
    opts.static_mesh_import_data.generate_lightmap_u_vs = False
    opts.static_mesh_import_data.auto_generate_collision = False
    opts.static_mesh_import_data.convert_scene_unit = False
    opts.static_mesh_import_data.vertex_color_import_option = unreal.VertexColorImportOption.REPLACE
    task.options = opts
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    mesh = unreal.load_asset("/Game/_BPConcepts/SM_PR_" + design)
    if mesh is None:
        log("import failed " + design)
        return None
    for i, slot in enumerate(mesh.get_editor_property("static_materials")):
        name = str(slot.material_slot_name)
        base = name.split(".")[0]
        if base in MATERIALS:
            mesh.set_material(i, unreal.load_asset(MATERIALS[base]))
        else:
            log("unknown slot %s on %s" % (name, design))
    return mesh


SPAWNED = []
PROPS = []


def hang_props():
    """The clip in each man's hands, from the animation's Team Weapon Crew Prop notify."""
    for a, seq, t in PROPS:
        for e in unreal.AnimationLibrary.get_animation_notify_events(seq):
            n = e.get_editor_property("notify_state_class")
            if n is None or not hasattr(n, "prop_mesh"):
                continue
            c = a.skeletal_mesh_component
            log("prop %s on %s bone %s at %s" % (n.prop_mesh.get_name(), seq.get_name(), n.attach_bone, c.get_socket_location(n.attach_bone)))
            b = eas.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector())
            b.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
            b.static_mesh_component.set_static_mesh(n.prop_mesh)
            b.set_actor_transform(n.relative_transform.multiply(c.get_socket_transform(n.attach_bone)), False, False)
            SPAWNED.append(b)
            break
    PROPS.clear()


def spawn_sm(mesh, loc, rot, scale=(1, 1, 1), materials=None):
    a = eas.spawn_actor_from_class(unreal.StaticMeshActor, V(loc), R(rot))
    c = a.static_mesh_component
    c.set_mobility(unreal.ComponentMobility.MOVABLE)
    c.set_static_mesh(mesh)
    a.set_actor_scale3d(unreal.Vector(*scale))
    for i, m in (materials or {}).items():
        c.set_material(int(i), unreal.load_asset(MATERIALS.get(m, m)))
    SPAWNED.append(a)
    return a


def spawn_skm(mesh_path, loc, rot, anim=None, time=0.0, scale=(1, 1, 1), materials=None):
    a = eas.spawn_actor_from_class(unreal.SkeletalMeshActor, V(loc), R(rot))
    c = a.skeletal_mesh_component
    c.set_editor_property("skeletal_mesh_asset", unreal.load_asset(mesh_path))
    a.set_actor_scale3d(unreal.Vector(*scale))
    for i, m in (materials or {}).items():
        c.set_material(int(i), unreal.load_asset(MATERIALS.get(m, m)))
    if anim:
        seq = unreal.load_asset(anim)
        if seq:
            c.set_animation_mode(unreal.AnimationMode.ANIMATION_SINGLE_NODE)
            c.set_editor_property("animation_data", unreal.SingleAnimationPlayData(anim_to_play=seq, saved_position=time, saved_play_rate=0.0, saved_looping=False, saved_playing=False))
            c.override_animation_data(seq, False, False, time, 0.0)
            c.set_update_animation_in_editor(True)
            c.set_position(time, False)
            PROPS.append((a, seq, time))
    SPAWNED.append(a)
    return a


def spawn_bp(bp_path, loc, rot, scale=(1, 1, 1)):
    cls = unreal.EditorAssetLibrary.load_blueprint_class(bp_path)
    a = eas.spawn_actor_from_class(cls, V(loc), R(rot))
    a.set_actor_scale3d(unreal.Vector(*scale))
    SPAWNED.append(a)
    return a


def describe(a):
    out = []
    for c in a.get_components_by_class(unreal.MeshComponent):
        m = None
        if isinstance(c, unreal.StaticMeshComponent):
            m = c.static_mesh
        elif isinstance(c, unreal.SkeletalMeshComponent):
            m = c.get_editor_property("skeletal_mesh_asset")
        out.append("%s:%s:%s" % (c.get_name(), m.get_name() if m else None,
                                  [x.get_name() if x else None for x in c.get_materials()]))
    return out


IMPORTED = {}


def build(design, spec):
    mesh = IMPORTED.get(design)
    if mesh is not None:
        spawn_sm(mesh, (0, 0, 0), (0, 0, 0))
    for w in spec.get("walls", []):
        if w.get("bp"):
            a = spawn_bp(WALL_BP, w["loc"], w.get("rot", (0, w.get("yaw", 0), 0)))
        else:
            a = spawn_sm(unreal.load_asset(WALL_MESH), w["loc"], (0, w.get("yaw", 0), 0),
                         materials={0: "M_Nuclear_Tower_Soviet"})
    bags = {}
    for b in spec.get("bags", []):
        bags.setdefault(b["mesh"], []).append(b)
    for mesh_path, items in bags.items():
        for b in items:
            spawn_sm(unreal.load_asset(mesh_path), b["loc"], b.get("rot", (0, 0, 0)), b.get("scale", (1, 1, 1)))
    for s in spec.get("statics", []):
        spawn_sm(unreal.load_asset(s["mesh"]), s["loc"], s.get("rot", (0, 0, 0)), s.get("scale", (1, 1, 1)),
                 s.get("materials"))
    for k in spec.get("skeletal", []):
        a = spawn_skm(k["mesh"], k["loc"], k.get("rot", (0, 0, 0)), k.get("anim"), k.get("time", 0.0), k.get("scale", (1, 1, 1)),
                      k.get("materials"))
    for k in spec.get("bps", []):
        a = spawn_bp(k["bp"], k["loc"], k.get("rot", (0, 0, 0)), k.get("scale", (1, 1, 1)))
        for c in a.get_components_by_class(unreal.MeshComponent):
            for i, m in enumerate(c.get_materials()):
                if m and m.get_name() == "WorldGridMaterial":  # SK_DShKPit_Gun lost its M_IS2 slot
                    c.set_material(i, unreal.load_asset(GUN_FALLBACK_MATERIAL))
        log("bp %s -> %s" % (k["bp"].split("/")[-1], describe(a)))


def clear():
    for a in SPAWNED:
        try:
            eas.destroy_actor(a)
        except Exception:
            pass
    SPAWNED.clear()


def designs():
    ids = sorted(f[:-5] for f in os.listdir(SCENES) if f.endswith(".json"))
    return [i for i in ids if not ONLY or i in ONLY]


JOBS = []
for d in designs():
    spec = json.load(open(SCENES + d + ".json"))
    yaws = []
    for cam in spec.get("cameras", []):
        y = cam.get("yaw", YAW)
        if y not in yaws:
            yaws.append(y)
    for y in yaws:
        JOBS.append(("build", d, dict(spec, _yaw=y)))
        for cam in spec.get("cameras", []):
            if cam.get("yaw", YAW) == y:
                JOBS.append(("shot", d, cam))
        JOBS.append(("clear", d, None))
STATE = {"i": 0, "n": 0, "busy": False}
HIDE_CLASSES = ("BP_FogOfWar_Manager_C",)


def hide_fog():
    for a in eas.get_all_level_actors():
        if isinstance(a, unreal.PlayerStart) or a.get_class().get_name() in ("TextRenderActor", "Note") \
                or a.get_components_by_class(unreal.TextRenderComponent) or "Start" in a.get_class().get_name():
            a.set_is_temporarily_hidden_in_editor(True)
            log("hid %s (%s)" % (a.get_name(), a.get_class().get_name()))
        if a.get_class().get_name() in HIDE_CLASSES:
            for c in a.get_components_by_class(unreal.PostProcessComponent):
                c.set_editor_property("enabled", False)


def tick(dt):
    if STATE["busy"]:
        return
    STATE["busy"] = True
    try:
        _tick()
    finally:
        STATE["busy"] = False


def _tick():
    if STATE["i"] >= len(JOBS):
        log("done %d jobs" % len(JOBS))
        unreal.unregister_slate_post_tick_callback(HANDLE)
        open(SHOTS + "render_log.txt", "w").write("\n".join(LOG))
        unreal.SystemLibrary.execute_console_command(None, "QUIT_EDITOR")
        return
    kind, design, data = JOBS[STATE["i"]]
    n = STATE["n"]
    try:
        if kind == "build":
            if n == 0:
                CUR["yaw"] = data["_yaw"]
                build(design, data)
                log("built %s (%d actors)" % (design, len(SPAWNED)))
            if n == 15:
                hang_props()
            if n < 20:
                STATE["n"] += 1
                return
        elif kind == "shot":
            if n == 0:
                cam = W(data["cam"])
                tgt = W(data["target"])
                look = unreal.MathLibrary.find_look_at_rotation(unreal.Vector(*cam), unreal.Vector(*tgt))
                ues.set_level_viewport_camera_info(unreal.Vector(*cam), look)
                if data.get("fov"):
                    unreal.SystemLibrary.execute_console_command(None, "r.Editor.Viewport.FOV %s" % data["fov"])
            if n == 20:
                unreal.AutomationLibrary.finish_loading_before_screenshot()
            if n == 45:
                unreal.AutomationLibrary.take_high_res_screenshot(RES[0], RES[1], SHOTS + "%s_%s.png" % (design, data["name"]))
            if n < 65:
                STATE["n"] += 1
                return
        elif kind == "clear":
            clear()
    except Exception as ex:
        log("error %s %s: %s" % (kind, design, ex))
    STATE["i"] += 1
    STATE["n"] = 0


def ground_z(x, y):
    world = ues.get_editor_world()
    hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, 50000), unreal.Vector(x, y, -50000),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [],
                                                 unreal.DrawDebugTrace.NONE, True)
    return hit.to_tuple()[4].z if hit else 0.0


def pick_origin():
    starts = [a for a in eas.get_all_level_actors() if isinstance(a, unreal.PlayerStart)]
    for a in starts:
        l = a.get_actor_location()
        log("player start %s at %.0f %.0f %.0f" % (a.get_name(), l.x, l.y, l.z))
    if not starts:
        return
    idx = int(_ORIGIN_ENV[5:] or 0) if len(_ORIGIN_ENV) > 5 else 0
    l = starts[min(idx, len(starts) - 1)].get_actor_location()
    off = [float(v) for v in os.environ.get("PR_OFFSET", "0,0").split(",")]
    x, y = l.x + off[0], l.y + off[1]
    ORIGIN[:] = [x, y, ground_z(x, y)]
    log("origin %.0f %.0f %.0f" % tuple(ORIGIN))


KEEP = ("Landscape", "Light", "Sky", "Fog", "PostProcess", "Volume", "Virtual", "Atmosphere", "Cloud", "WorldSettings",
        "Brush", "Info", "Manager")


def hide_clutter():
    """Hide map props (Radixite crystals, wrecks, ruins) in the scene's box so they do not cover the designs."""
    n = 0
    for a in eas.get_all_level_actors():
        cn = a.get_class().get_name()
        if any(k in cn for k in KEEP):
            continue
        l = a.get_actor_location()
        x, y = l.x - ORIGIN[0], l.y - ORIGIN[1]
        if -3200 < x < 6000 and -3400 < y < 3400:
            a.set_is_temporarily_hidden_in_editor(True)
            n += 1
            log("clutter %s (%s) at %.0f %.0f" % (a.get_name(), cn, x, y))
    log("hid %d clutter actors" % n)


def daylight_stage():
    """An empty in-memory level: afternoon sun, sky and the airfield ground of the Soviet bases."""
    unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
    sun = eas.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 900), unreal.Rotator(roll=0, pitch=-46, yaw=-175))
    c = sun.light_component
    c.set_mobility(unreal.ComponentMobility.MOVABLE); c.set_intensity(8.0); c.set_light_color(unreal.LinearColor(1, .93, .82, 1))
    c.set_editor_property("atmosphere_sun_light", True)
    eas.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector())
    sky = eas.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 500))
    k = sky.light_component; k.set_mobility(unreal.ComponentMobility.MOVABLE); k.set_editor_property("real_time_capture", True); k.set_intensity(1.4)
    pp = eas.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector())
    pp.set_editor_property("unbound", True)
    st = pp.get_editor_property("settings")
    for n, v in (("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL), ("auto_exposure_apply_physical_camera_exposure", False),
                 ("auto_exposure_bias", float(os.environ.get("PR_EV", "0.0"))), ("motion_blur_amount", 0.0), ("vignette_intensity", 0.0)):
        st.set_editor_property("override_" + n, True); st.set_editor_property(n, v)
    pp.set_editor_property("settings", st)
    g = eas.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0))
    g.static_mesh_component.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Plane")); g.set_actor_scale3d(unreal.Vector(120, 120, 1))
    g.static_mesh_component.set_material(0, ground_paint())


def ground_paint():
    """Sandy ground from the bunker's own concrete texture at two scales (the landscape material needs a landscape)."""
    mel = unreal.MaterialEditingLibrary
    m = unreal.AssetToolsHelpers.get_asset_tools().create_asset("BP_Ground", "/Game/_BPConcepts", unreal.Material, unreal.MaterialFactoryNew())
    tex = unreal.load_asset(B_ + "RusBunkers/Materials/T_concrete2_bc")
    prev = None
    for tiles in (17.0, 61.0):
        uv = mel.create_material_expression(m, unreal.MaterialExpressionTextureCoordinate); uv.set_editor_property("u_tiling", tiles); uv.set_editor_property("v_tiling", tiles)
        t = mel.create_material_expression(m, unreal.MaterialExpressionTextureSample); t.set_editor_property("texture", tex)
        mel.connect_material_expressions(uv, "", t, "UVs")
        x = mel.create_material_expression(m, unreal.MaterialExpressionMultiply); mel.connect_material_expressions(t, "RGB", x, "A")
        if prev:
            mel.connect_material_expressions(prev, "", x, "B")
        else:
            k = mel.create_material_expression(m, unreal.MaterialExpressionConstant3Vector); k.set_editor_property("constant", unreal.LinearColor(1.9, 1.5, 1.05, 1))
            mel.connect_material_expressions(k, "", x, "B")
        prev = x
    mel.connect_material_property(prev, "", unreal.MaterialProperty.MP_BASE_COLOR)
    r = mel.create_material_expression(m, unreal.MaterialExpressionConstant); r.set_editor_property("r", .95)
    mel.connect_material_property(r, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(m)
    return m


ORIGIN[:] = [0.0, 0.0, 0.0]
daylight_stage()
unreal.SystemLibrary.execute_console_command(None, "r.ScreenPercentage 100")
STATE["busy"] = True
make_paint()
for _d in designs():
    IMPORTED[_d] = import_fbx(_d)
STATE["busy"] = False
HANDLE = unreal.register_slate_post_tick_callback(tick)
log("queued %d jobs for %s" % (len(JOBS), designs()))
