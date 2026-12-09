"""SK_Domruine great roof pillars: import the FBX of gen_dom_pillars.py and build the damageable, undying pillar
Blueprints (2026-12-09).

Run in the live editor (never `py <file>`; no level is opened, loaded or saved; nothing is placed):

    g = {}; exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps/dom_pillars_build.py").read(), g)
    print(g["run"]())                      # meshes that do not exist yet + Blueprints + verify
    print(g["run"](replace=["SM_Dom_Column_C"]))   # import a regenerated mesh again over its asset
    print(g["verify"]())                   # read-only

Source: BlenderTanks/CustomMapItems/Environment/BerlinDom/Model/gen_dom_pillars.py -> pillars_out/*.fbx,
dom_pillars_kit.json (a copy lives next to this file: the editor's python bridge only reads inside the project).
Only assets inside HOME are created and saved. The ruin kit's materials and debris meshes are referenced, never saved.
A mesh that already exists is only imported again when named in replace; Blueprints are updated in place.

What is built
- SM_Dom_Column_A/B/C, SM_Dom_ColumnDrum_A/B: slot 0 MI_BerlinRuin_Wall, slot 1 MI_BerlinRuin_Rubble (as step_kit of
  dom_map_build.py), UCX hulls kept, lightmap channel 1.
- BP_DomColumn_Base: child of the C++ ADestructableEnvActor with a Movable DefaultSceneRoot (as every hole-taking
  ruin that was tested in play) and the kit's one graph.
  The graph is authored through the UECP Blueprint actions, NOT by this script (python cannot author graphs):
      function KeepStanding:          Health = HELD_HEALTH
      EventGraph, Event BeginPlay:    Set Timer by Function Name (KeepStanding, 1 s, looping)
  run() reports when the function is missing.
- BP_DomColumn_A/B/C: children without graphs. Components, all their own:
  - StaticMesh: the pillar mesh, Movable, the ruin kit's collision baked into the template (object type Destructible;
    blocks Visibility, Projectile, TraceEnemy and TracePlayer; overlaps BuildingPlacement; ignores pawns and camera),
    no decals, does not affect navigation, the Dom walls' custom primitive data tint.
  - WallHoleDamage on StaticMesh: NoGrid, DamagedMaterials [MI_BerlinRuin_Wall_Holes, None], kit debris,
    MaxHiddenShareWhileAlive 1, bCollapseIntoChunksOnDeath false.
  - No nav modifier: the map generator blocks the footprint itself (footprint_radius_cm per mesh in
    dom_pillars_kit.json: the plinth corners, and on Column_C the fallen stones).
  Class defaults: Health START_HEALTH, DamageReduction 0, AimOffsetPoints on the pillar's axis.

Why the pillar takes holes but never dies (no C++)
- ADestructableEnvActor::TakeDamage takes the damage off Health, forwards the hit to the hole component, and only
  dies at Health <= 0. The hole component allows (1 - Health / highest Health seen) x MaxHiddenShareWhileAlive x face
  area of removed surface, so an actor that simply had endless health would never show a hole.
- The class starts at START_HEALTH (the hole component records it as the maximum in its BeginPlay). One second later,
  and every second after that, KeepStanding puts Health back to HELD_HEALTH = half of it. The pillar is therefore
  always "half destroyed" for the hole budget (which is then far larger than six holes of the largest size) and its
  Health can never reach zero: a death would need 10 million damage inside one second.
- Nothing else can kill it: no crush overlap is set up, there is no tank breach component, BP_OnUnitDies is not
  implemented, and bCollapseIntoChunksOnDeath is false (true would hide the mesh and destroy the actor on a death).
"""
import json
import re

import unreal

SRC = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinDom/Model/"
KIT_COPY = "D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps/dom_pillars_kit.json"   # copy of SRC's
HOME = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Dom/Pillars"
RUIN_KIT = "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/"
WALL_MI = RUIN_KIT + "Materials/MI_BerlinRuin_Wall"
RUBBLE_MI = RUIN_KIT + "Materials/MI_BerlinRuin_Rubble"
HOLES_MI = RUIN_KIT + "Materials/MI_BerlinRuin_Wall_Holes"
DEBRIS = [RUIN_KIT + "Debris/SM_BerlinRuin_Debris_%d" % i for i in range(6)]
BASE_NAME = "BP_DomColumn_Base"
KEEP_FUNCTION = "KeepStanding"
START_HEALTH = 20000000.0          # class default; the hole component records it as the pillar's maximum
HELD_HEALTH = 10000000.0           # what KeepStanding holds it at (the graph's literal): half lost, never dead
WALL_CPD = (1.0, 0.9, 0.8, 0.7)    # dom_map_build.WALL_CPD: the tint of the Dom kit walls
# Blueprint -> (mesh, aim points on the axis, cm). Shells aimed at the axis strike the side facing the shooter.
COLUMNS = {
    "BP_DomColumn_A": ("SM_Dom_Column_A", (200, 420, 650, 900)),
    "BP_DomColumn_B": ("SM_Dom_Column_B", (200, 420, 650, 900)),
    "BP_DomColumn_C": ("SM_Dom_Column_C", (180, 330, 480)),
}
# Shell holes: radius 0.8 cm per mm of calibre (75 mm -> 60 cm), at most 90 cm: the rubble core (r 95) stays whole.
HOLE = dict(radius_per_mm=0.8, max_radius=90.0, min_radius=12.0, area_per_piece=5000.0, max_pieces=3)

EAL = unreal.EditorAssetLibrary
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SDL = unreal.SubobjectDataBlueprintFunctionLibrary
BEL = unreal.BlueprintEditorLibrary


def load_kit():
    try:
        return json.load(open(SRC + "dom_pillars_kit.json"))
    except (PermissionError, OSError):
        return json.load(open(KIT_COPY))


# ---------------------------------------------------------------- meshes
def step_import(only=None, replace=()):
    """replace: names of existing meshes to import again over the asset (after the generator changed them)."""
    kit = load_kit()
    names = [n for n in kit["meshes"] if not only or n in only]
    todo = [n for n in names if n in replace or not EAL.does_asset_exist(HOME + "/" + n)]
    log = ["skipped (exists): %s" % [n for n in names if n not in todo]]
    if not todo:
        return log
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    try:
        for name in todo:
            ui = unreal.FbxImportUI()
            ui.set_editor_property("import_mesh", True)
            ui.set_editor_property("import_as_skeletal", False)
            ui.set_editor_property("import_materials", False)
            ui.set_editor_property("import_textures", False)
            ui.set_editor_property("import_animations", False)
            ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
            data = ui.get_editor_property("static_mesh_import_data")
            data.set_editor_property("combine_meshes", True)
            data.set_editor_property("auto_generate_collision", False)
            data.set_editor_property("one_convex_hull_per_ucx", True)
            data.set_editor_property("generate_lightmap_u_vs", False)
            data.set_editor_property("build_nanite", False)
            data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
            data.set_editor_property("vertex_color_import_option", unreal.VertexColorImportOption.REPLACE)
            task = unreal.AssetImportTask()
            task.filename = SRC + "pillars_out/" + name + ".fbx"
            task.destination_path = HOME
            task.destination_name = name
            task.automated = True
            task.save = False
            task.replace_existing = name in replace
            task.options = ui
            unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    finally:
        unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
    mats = [unreal.load_asset(WALL_MI), unreal.load_asset(RUBBLE_MI)]
    for name in todo:
        mesh = unreal.load_asset(HOME + "/" + name)
        if mesh is None:
            log.append(name + ": NOT IMPORTED")
            continue
        for i in range(len(mesh.get_editor_property("static_materials"))):
            mesh.set_material(i, mats[min(i, 1)])
        mesh.set_editor_property("light_map_coordinate_index", 1)
        mesh.set_editor_property("light_map_resolution", 64)
        ok = EAL.save_asset(mesh.get_path_name(), False)
        log.append("%s imported, saved=%s" % (name, ok))
    return log


def hull_count(mesh):
    body = mesh.get_editor_property("body_setup")
    return len(body.get_editor_property("agg_geom").get_editor_property("convex_elems")) if body else 0


# ---------------------------------------------------------------- Blueprint plumbing (as ruin_blueprints_build.py)
def _named(bp):
    """{variable name: (handle, template)} of the Blueprint's components, the root under '__root__'."""
    out = {}
    for handle in list(SDS.k2_gather_subobject_data_for_blueprint(bp)):
        data = SDL.get_data(handle)
        template = SDL.get_object(data)
        if template is None or isinstance(template, unreal.Actor):
            out.setdefault("__actor__", (handle, template))
            continue
        name = str(SDL.get_variable_name(data))
        out[name] = (handle, template)
        if isinstance(template, unreal.SceneComponent) and SDL.is_root_component(data):
            out["__root__"] = (handle, template)
    if "__root__" not in out and isinstance(out.get("DefaultSceneRoot", (None, None))[1], unreal.SceneComponent):
        out["__root__"] = out["DefaultSceneRoot"]
    return out


def _add_component(bp, parent_handle, cls, name):
    params = unreal.AddNewSubobjectParams(parent_handle=parent_handle, new_class=cls, blueprint_context=bp)
    handle, fail = SDS.add_new_subobject(params)
    if not fail.is_empty():
        raise RuntimeError("%s: adding %s failed: %s" % (bp.get_name(), name, fail))
    SDS.rename_subobject(handle, unreal.Text(name))
    return handle


def _blueprint(name, parent_class):
    path = HOME + "/" + name
    if EAL.does_asset_exist(path):
        return unreal.load_asset(path), False
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", parent_class)
    bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, HOME, unreal.Blueprint, factory)
    if bp is None:
        raise RuntimeError("could not create " + path)
    return bp, True


def ensure_base():
    base, created = _blueprint(BASE_NAME, unreal.DestructableEnvActor)
    named = _named(base)
    if "__root__" not in named:
        _add_component(base, named["__actor__"][0], unreal.SceneComponent, "DefaultSceneRoot")
        named = _named(base)
    named["__root__"][1].set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    BEL.compile_blueprint(base)
    cdo = unreal.get_default_object(base.generated_class())
    cdo.set_editor_property("health", START_HEALTH)
    cdo.set_editor_property("damage_reduction", 0.0)
    EAL.save_loaded_asset(base, False)
    return base, created


def base_has_graph(base):
    return BEL.find_graph(base, KEEP_FUNCTION) is not None


def setup_mesh_template(comp, mesh):
    comp.set_editor_property("static_mesh", mesh)
    comp.set_editor_property("override_materials", [])
    comp.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    comp.set_editor_property("can_ever_affect_navigation", False)
    comp.set_editor_property("receives_decals", False)
    comp.set_editor_property("cast_shadow", True)
    # What FRTS_CollisionSetup::SetupDestructibleEnvActorMeshCollision does at BeginPlay, baked into the template.
    channel, response = unreal.CollisionChannel, unreal.CollisionResponseType
    comp.set_collision_enabled(unreal.CollisionEnabled.QUERY_AND_PHYSICS)
    comp.set_collision_object_type(channel.ECC_DESTRUCTIBLE)
    comp.set_collision_response_to_all_channels(response.ECR_IGNORE)
    comp.set_collision_response_to_channel(channel.ECC_BUILDING_PLACEMENT, response.ECR_OVERLAP)
    for blocked in (channel.ECC_VISIBILITY, channel.ECC_PROJECTILE, channel.ECC_ENEMY, channel.ECC_PLAYER):
        comp.set_collision_response_to_channel(blocked, response.ECR_BLOCK)
    for index, value in enumerate(WALL_CPD):
        comp.set_default_custom_primitive_data_float(index, float(value))


def setup_holes_template(comp):
    comp.set_editor_property("WallMeshComponentName", "StaticMesh")
    comp.set_editor_property("DamagedMaterials", [unreal.load_asset(HOLES_MI), None])
    comp.set_editor_property("DebrisMeshes", [unreal.load_asset(p) for p in DEBRIS])
    hole = comp.get_editor_property("HoleSettings")
    hole.set_editor_property("hole_radius_per_calibre_mm", HOLE["radius_per_mm"])
    hole.set_editor_property("max_hole_radius", HOLE["max_radius"])
    # The lost health is held at one half (KeepStanding); with 1.0 the hole budget is half the face area, never reached.
    hole.set_editor_property("max_hidden_share_while_alive", 1.0)
    comp.set_editor_property("HoleSettings", hole)
    grid = comp.get_editor_property("GridSettings")
    grid.set_editor_property("grid_axis", unreal.WallHoleGridAxis.NO_GRID)
    grid.set_editor_property("hole_centre_outset_share", 0.0)
    grid.set_editor_property("min_hole_radius", HOLE["min_radius"])
    grid.set_editor_property("area_per_debris_piece", HOLE["area_per_piece"])
    grid.set_editor_property("max_pieces_per_hit", HOLE["max_pieces"])
    comp.set_editor_property("GridSettings", grid)
    collapse = comp.get_editor_property("CollapseSettings")
    collapse.set_editor_property("collapse_into_chunks_on_death", False)   # true would hide the mesh and destroy the actor
    comp.set_editor_property("CollapseSettings", collapse)


def build_column(name, base):
    mesh_name, aim_heights = COLUMNS[name]
    mesh = unreal.load_asset(HOME + "/" + mesh_name)
    if mesh is None:
        raise RuntimeError(mesh_name + " is not imported")
    bp, created = _blueprint(name, base.generated_class())
    named = _named(bp)
    if "StaticMesh" not in named:
        _add_component(bp, named["__root__"][0], unreal.StaticMeshComponent, "StaticMesh")
    if "WallHoleDamage" not in named:
        _add_component(bp, named["__actor__"][0], unreal.WallHoleDamageComponent, "WallHoleDamage")
    named = _named(bp)
    setup_mesh_template(named["StaticMesh"][1], mesh)
    setup_holes_template(named["WallHoleDamage"][1])
    BEL.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property("health", START_HEALTH)
    cdo.set_editor_property("damage_reduction", 0.0)
    cdo.set_editor_property("aim_offset_points", [unreal.Vector(0.0, 0.0, float(z)) for z in aim_heights])
    BEL.compile_blueprint(bp)
    saved = EAL.save_loaded_asset(bp, False)
    return "%s %s, saved=%s" % (name, "created" if created else "updated", saved)


# ---------------------------------------------------------------- verify
def _hull_gap(mesh):
    """Bounds of the UCX hulls against the render bounds (cm): how far the collision reaches past the mesh."""
    body = mesh.get_editor_property("body_setup")
    lo, hi = [1e9] * 3, [-1e9] * 3
    for elem in body.get_editor_property("agg_geom").get_editor_property("convex_elems"):
        text = elem.export_text().split("IndexData")[0]
        for m in re.findall(r"X=([-\d.eE+]+),Y=([-\d.eE+]+),Z=([-\d.eE+]+)", text):
            for i in range(3):
                lo[i], hi[i] = min(lo[i], float(m[i])), max(hi[i], float(m[i]))
    box = mesh.get_bounding_box()
    return max(box.min.x - lo[0], box.min.y - lo[1], box.min.z - lo[2], hi[0] - box.max.x, hi[1] - box.max.y,
               hi[2] - box.max.z)


def verify():
    """Read-only: meshes against dom_pillars_kit.json, and the Blueprints' class defaults and component templates."""
    kit = load_kit()
    sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    lines, bad = [], []
    for name, want in kit["meshes"].items():
        mesh = unreal.load_asset(HOME + "/" + name) if EAL.does_asset_exist(HOME + "/" + name) else None
        if mesh is None:
            bad.append(name + ": missing")
            continue
        box = mesh.get_bounding_box()
        lo, hi = want["bounds_m_unreal"]
        err = max(abs(box.min.x - lo[0] * 100), abs(box.max.x - hi[0] * 100), abs(box.min.y - lo[1] * 100),
                  abs(box.max.y - hi[1] * 100), abs(box.min.z - lo[2] * 100), abs(box.max.z - hi[2] * 100))
        tris, hulls = mesh.get_num_triangles(0), hull_count(mesh)
        mats = [mesh.get_material(i).get_name() if mesh.get_material(i) else "None"
                for i in range(len(mesh.get_editor_property("static_materials")))]
        if err > 5.0 or tris != want["tris"] or hulls != want["hulls"] or not sub.has_vertex_colors(mesh) \
                or mats != ["MI_BerlinRuin_Wall", "MI_BerlinRuin_Rubble"][:want["slots"]]:
            bad.append("%s: bounds err %.1f, tris %d/%d, hulls %d/%d, vertex colours %s, materials %s" % (
                name, err, tris, want["tris"], hulls, want["hulls"], sub.has_vertex_colors(mesh), mats))
        lines.append("%s size (%.0f, %.0f, %.0f) min z %.1f tris %d hulls %d (reach past mesh %.0f cm) %s" % (
            name, box.max.x - box.min.x, box.max.y - box.min.y, box.max.z - box.min.z, box.min.z, tris, hulls,
            _hull_gap(mesh), mats))
    base = unreal.load_asset(HOME + "/" + BASE_NAME) if EAL.does_asset_exist(HOME + "/" + BASE_NAME) else None
    if base is None:
        bad.append(BASE_NAME + ": missing")
    elif not base_has_graph(base):
        bad.append(BASE_NAME + ": no %s function - author the graph through UECP (see the docstring)" % KEEP_FUNCTION)
    for name, (mesh_name, aim_heights) in COLUMNS.items():
        bp = unreal.load_asset(HOME + "/" + name) if EAL.does_asset_exist(HOME + "/" + name) else None
        if bp is None:
            bad.append(name + ": missing")
            continue
        cls = bp.generated_class()
        cdo = unreal.get_default_object(cls)
        named = _named(bp)
        mesh_comp, holes = named.get("StaticMesh", (None, None))[1], named.get("WallHoleDamage", (None, None))[1]
        problems = []
        if base is not None and not unreal.MathLibrary.class_is_child_of(cls, base.generated_class()):
            problems.append("not a child of the base")
        if cdo.get_editor_property("health") != START_HEALTH or cdo.get_editor_property("damage_reduction") != 0.0:
            problems.append("health %s reduction %s" % (cdo.get_editor_property("health"),
                                                         cdo.get_editor_property("damage_reduction")))
        aims = [round(p.z) for p in cdo.get_editor_property("aim_offset_points")]
        if aims != list(aim_heights):
            problems.append("aim points %s" % aims)
        if mesh_comp is None or holes is None:
            problems.append("components missing")
        else:
            ch, cr = unreal.CollisionChannel, unreal.CollisionResponseType
            resp = {c: mesh_comp.get_collision_response_to_channel(c) for c in (
                ch.ECC_VISIBILITY, ch.ECC_PROJECTILE, ch.ECC_ENEMY, ch.ECC_PLAYER, ch.ECC_PAWN, ch.ECC_CAMERA,
                ch.ECC_BUILDING_PLACEMENT)}
            want = [cr.ECR_BLOCK] * 4 + [cr.ECR_IGNORE] * 2 + [cr.ECR_OVERLAP]
            if list(resp.values()) != want or mesh_comp.get_collision_object_type() != ch.ECC_DESTRUCTIBLE:
                problems.append("collision %s" % [str(v) for v in resp.values()])
            if mesh_comp.get_editor_property("static_mesh").get_name() != mesh_name:
                problems.append("mesh")
            if mesh_comp.get_editor_property("can_ever_affect_navigation"):
                problems.append("affects navigation")
            damaged = [m.get_name() if m else "None" for m in holes.get_editor_property("DamagedMaterials")]
            hole = holes.get_editor_property("HoleSettings")
            grid = holes.get_editor_property("GridSettings")
            collapse = holes.get_editor_property("CollapseSettings")
            if damaged != ["MI_BerlinRuin_Wall_Holes", "None"] or len(holes.get_editor_property("DebrisMeshes")) != 6 \
                    or grid.get_editor_property("grid_axis") != unreal.WallHoleGridAxis.NO_GRID \
                    or collapse.get_editor_property("collapse_into_chunks_on_death") \
                    or hole.get_editor_property("max_hidden_share_while_alive") != 1.0 \
                    or abs(hole.get_editor_property("max_hole_radius") - HOLE["max_radius"]) > 0.01:
                problems.append("hole component %s" % damaged)
        lines.append("%s -> %s, health %.0f, aims z %s, components %s" % (
            name, mesh_name, cdo.get_editor_property("health"), aims,
            sorted(n for n in named if not n.startswith("__"))))
        if problems:
            bad.append("%s: %s" % (name, "; ".join(problems)))
    return "\n".join(lines + ["PROBLEMS: %s" % (bad or "none")])


def run(only=None, replace=()):
    log = step_import(only, replace)
    base, created = ensure_base()
    log.append("%s %s, graph %s" % (BASE_NAME, "created" if created else "kept",
                                    "present" if base_has_graph(base) else "MISSING (author it through UECP)"))
    for name in COLUMNS:
        try:
            log.append(build_column(name, base))
        except Exception as error:  # noqa: BLE001 - report every piece, keep going
            log.append("%s: ERROR %r" % (name, error))
    return "\n".join(log + [verify()])
