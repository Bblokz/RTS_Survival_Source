"""Wall weapon platform concepts: lay out each design in a throwaway editor and take viewport pictures.

Nothing is saved. Run (rendering editor, not -nullrhi):
  UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject -ini:...EditorStartupMap=<map> -ExecCmds="py <this file>"
     -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -log=WP_render.log
Reads Saved/SkirmishAI/WallPlatform/scenes/<id>.json (written by the Blender generator wp_concepts.py) and imports
Saved/SkirmishAI/WallPlatform/scenes/<id>.fbx into /Game/_WPConcepts (in memory only). Pictures go to
Saved/SkirmishAI/WallPlatform/shots/<id>_<camera>.png. Env WP_ONLY=A,B limits the designs.
"""
import json
import math
import os

import unreal

SAVED = os.path.join(unreal.Paths.project_saved_dir(), "SkirmishAI", "WallPlatform").replace("\\", "/")
SCENES = SAVED + "/scenes/"
SHOTS = SAVED + "/shots/"
os.makedirs(SHOTS, exist_ok=True)
ONLY = [s for s in os.environ.get("WP_ONLY", "").split(",") if s]
_ORIGIN_ENV = os.environ.get("WP_ORIGIN", "0,0,0")
ORIGIN = [0.0, 0.0, 0.0] if _ORIGIN_ENV.startswith("start") else [float(v) for v in _ORIGIN_ENV.split(",")]
RES = [int(v) for v in os.environ.get("WP_RES", "1920,1080").split(",")]

MATERIALS = {
    "MI_SovietConcrete": "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBunkers/Materials/MI_SovietConcrete",
    "M_ZoneIndustry_Atlas2": "/Game/RTS_Survival/Meshes/Industrial/Zone/Textures/Atlas/M_ZoneIndustry_Atlas2",
    "M_Nuclear_Tower_Soviet": "/Game/RTS_Survival/Meshes/Buildings/Industrial/Textures/M_Nuclear_Tower_Soviet",
    "MI_Rus_SandBag_01": "/Game/SandBagPack/Materials/MI_Rus_SandBag_01",
    "MI_Rus_BunkerConcrete_05": "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBunkers/Materials/MI_Rus_BunkerConcrete_05",
    "MI_Emblem_DirectorOfShield": "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/SovietFlags/Mat/Emblems/MI_Emblem_DirectorOfShield",
}
GUN_FALLBACK_MATERIAL = "/Game/RTS_Survival/Blueprints/Turrets/Russian/HullWeapons/Meshes/M_IS2"
WALL_MESH = "/Game/RTS_Survival/Meshes/RustedRefinery/SM_RustedRefinery_WalkableWall"
WALL_BP = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Wall/Rus_Building_Wall_Soviet"
LOG = []

eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)


def log(msg):
    print("WP_RENDER " + msg)
    LOG.append(msg)


YAW = float(os.environ.get("WP_YAW", "0"))
CUR = {"yaw": YAW}


def W(p):
    """Design point (cm) -> world point: rotated by WP_YAW about the design origin, then moved to ORIGIN."""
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
    task.destination_path = "/Game/_WPConcepts"
    task.destination_name = "SM_WP_" + design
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
    task.options = opts
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    mesh = unreal.load_asset("/Game/_WPConcepts/SM_WP_" + design)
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


def spawn_skm(mesh_path, loc, rot, anim=None, scale=(1, 1, 1), materials=None):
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
            c.set_editor_property("animation_data", unreal.SingleAnimationPlayData(anim_to_play=seq, saved_position=0.0, saved_play_rate=0.0, saved_looping=False, saved_playing=False))
            c.override_animation_data(seq, False, False, 0.0, 0.0)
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
        a = spawn_skm(k["mesh"], k["loc"], k.get("rot", (0, 0, 0)), k.get("anim"), k.get("scale", (1, 1, 1)),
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
            if n == 40:
                unreal.AutomationLibrary.finish_loading_before_screenshot()
            if n == 80:
                unreal.AutomationLibrary.take_high_res_screenshot(RES[0], RES[1], SHOTS + "%s_%s.png" % (design, data["name"]))
            if n < 110:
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
    off = [float(v) for v in os.environ.get("WP_OFFSET", "0,0").split(",")]
    x, y = l.x + off[0], l.y + off[1]
    ORIGIN[:] = [x, y, ground_z(x, y)]
    log("origin %.0f %.0f %.0f" % tuple(ORIGIN))


if _ORIGIN_ENV.startswith("start"):
    pick_origin()
hide_fog()
unreal.SystemLibrary.execute_console_command(None, "r.ScreenPercentage 100")
STATE["busy"] = True
for _d in designs():
    IMPORTED[_d] = import_fbx(_d)
STATE["busy"] = False
HANDLE = unreal.register_slate_post_tick_callback(tick)
log("queued %d jobs for %s" % (len(JOBS), designs()))
