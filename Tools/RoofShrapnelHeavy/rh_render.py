"""Heavy roof shrapnel cannon concepts (copy of ../GerPakRaised/pr_render.py with roof mounts): lay out each design in a throwaway editor and take viewport pictures.

Nothing is saved. Run (rendering editor, not -nullrhi):
  UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject -ini:...EditorStartupMap=<map> -ExecCmds="py <this file>"
     -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -log=PR_render.log
Reads Saved/RoofShrapnelHeavy/scenes/<id>.json (written by the Blender generator rh_concepts.py) and imports
Saved/RoofShrapnelHeavy/scenes/<id>.fbx into /Game/_RHConcepts (in memory only). Pictures go to
Saved/RoofShrapnelHeavy/shots/<id>_<camera>.png. Env PR_ONLY=A,B limits the designs.
"""
import json
import math
import os

import unreal

SAVED = os.path.join(unreal.Paths.project_saved_dir(), "RoofShrapnelHeavy").replace("\\", "/")
SCENES = SAVED + "/scenes/"
SHOTS = SAVED + "/shots/"
os.makedirs(SHOTS, exist_ok=True)
ONLY = [s for s in os.environ.get("PR_ONLY", "").split(",") if s]
_ORIGIN_ENV = os.environ.get("PR_ORIGIN", "0,0,0")
ORIGIN = [0.0, 0.0, 0.0] if _ORIGIN_ENV.startswith("start") else [float(v) for v in _ORIGIN_ENV.split(",")]
RES = [int(v) for v in os.environ.get("PR_RES", "1920,1080").split(",")]

MATERIALS = {
    "M_RoofShrapnel": "/Game/RTS_Survival/Blueprints/Turrets/EmbInfantryTurrets/German/MI_RoofShrapnel",
    "M_GerCamoConcretePalet_Atlas": "/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/GerBuildingAtlassing/M_GerCamoConcretePalet_Atlas",
    "M_FieldTrench_Bank": "/Game/RTS_Survival/Blueprints/Environment/Trenches/FieldTrench/Materials/M_FieldTrench_Bank",
    "M_TrenchPosition_Steel": "/Game/RTS_Survival/Blueprints/Environment/Trenches/TrenchPositions/Materials/M_TrenchPosition_Steel",
    "M_RailSlug_Glow": "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/RailPakBunker/Materials/M_RailSlug_Glow",
}
GUN_FALLBACK_MATERIAL = "/Game/RTS_Survival/Blueprints/Turrets/Russian/HullWeapons/Meshes/M_IS2"
WALL_MESH = "/Game/RTS_Survival/Meshes/RustedRefinery/SM_RustedRefinery_WalkableWall"
WALL_BP = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Wall/Rus_Building_Wall_Soviet"
LOG = []

eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)


def log(msg):
    print("RH_RENDER " + msg)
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
    task.destination_path = "/Game/_RHConcepts"
    task.destination_name = "SM_RH_" + design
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
    mesh = unreal.load_asset("/Game/_RHConcepts/SM_RH_" + design)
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


def roof_z(x, y, host_actor):
    """Highest hit on the host at world x, y (complex trace), else None."""
    world = ues.get_editor_world()
    hits = unreal.SystemLibrary.line_trace_multi(world, unreal.Vector(x, y, ORIGIN[2] + 2000), unreal.Vector(x, y, ORIGIN[2] - 200),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], unreal.DrawDebugTrace.NONE, True)
    for h in hits or []:
        t = h.to_tuple()
        hit = t[9]
        if hit is not None and (hit == host_actor or hit.get_attach_parent_actor() == host_actor
                                or (t[10] is not None and t[10].get_owner() == host_actor)):
            return t[4].z
    blocking = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, ORIGIN[2] + 2000), unreal.Vector(x, y, ORIGIN[2] - 200),
                                                      unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], unreal.DrawDebugTrace.NONE, True)
    t = blocking.to_tuple() if blocking else None
    log("roof trace fell back to first blocking hit %s" % (t[9].get_name() if t and t[9] else None))
    return t[4].z if t else None


def build(design, spec):
    mesh = IMPORTED.get(design)
    for h in spec.get("hosts", []):
        if h.get("bp"):
            host = spawn_bp(h["bp"], h["loc"], (0, h.get("yaw", 0), 0))
            log("host %s -> %s" % (h["name"], describe(host)))
        else:
            host = spawn_sm(unreal.load_asset(h["mesh"]), h["loc"], (0, h.get("yaw", 0), 0))
        st = h.get("station")
        if not st:
            continue
        mx, my = h["loc"][0] + h["mount"][0], h["loc"][1] + h["mount"][1]
        w = W((mx, my, 0))
        z = roof_z(w[0], w[1], host)
        rz = (z - ORIGIN[2]) if z is not None else 200.0
        log("%s %s mount (%.0f,%.0f) roof z %.1f" % (design, h["name"], h["mount"][0], h["mount"][1], rz))
        off = lambda p: (p[0] + mx, p[1] + my, p[2] + rz)
        if st.get("fbx") and mesh is not None:
            spawn_sm(mesh, off((0, 0, 0)), (0, 0, 0))
        for s in st.get("statics", []):
            spawn_sm(unreal.load_asset(s["mesh"]), off(s["loc"]), s.get("rot", (0, 0, 0)), s.get("scale", (1, 1, 1)), s.get("materials"))
        for k in st.get("skeletal", []):
            spawn_skm(k["mesh"], off(k["loc"]), k.get("rot", (0, 0, 0)), k.get("anim"), k.get("scale", (1, 1, 1)), k.get("materials"))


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


if _ORIGIN_ENV.startswith("start"):
    pick_origin()
hide_fog()
hide_clutter()
unreal.SystemLibrary.execute_console_command(None, "r.ScreenPercentage 100")
STATE["busy"] = True
for _d in designs():
    IMPORTED[_d] = import_fbx(_d)
STATE["busy"] = False
HANDLE = unreal.register_slate_post_tick_callback(tick)
log("queued %d jobs for %s" % (len(JOBS), designs()))
