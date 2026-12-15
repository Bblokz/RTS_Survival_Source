"""SK_Wrack tall wreck pieces as placeable Blueprints (2026-12-12, owner: "to make it more artistic, I need access to
higher walls to place there").

The map's own walls are kit instances plus generated nav boxes (wr_terrain_gen.py): the instances carry the project's
ruin collision (stops shells, traces and clicks, ignores units), which does not cut the navmesh by itself. A bare
SM_WRK_* mesh dropped in by hand would therefore either let units walk through it (ruin collision) or block pawns
(the mesh default). These Blueprints carry both halves, so a hand-placed piece behaves like a generated one:

  BP_WRK_<piece>   Actor, all Static:
    StaticMesh  the kit mesh, ruin collision (as wr_map_build.set_collision "wall"), no nav
    NavBlock    BoxComponent, no collision, NavArea_Null over the piece's footprint (as the generated nav boxes)

Run in the live editor after the kit meshes exist (wr_map_build.step_kit):

    import wr_tall_bp as B; print(B.run())

Only the Blueprints under HOME are created and saved. Run modules (walls) are 5 m long from the pivot along +X, the
frames stand on their pivot. The generated map uses instances, not these Blueprints: a terrain_gen rebuild does not
touch Blueprints placed by hand (step_rebuild only replaces the generated WR_ actors).
"""
import unreal

import wr_map_build as G

HOME = "/Game/RTS_Survival/Blueprints/Environment/Wrack/Kit/Placeable"
KIT = G.ENV + "Wrack/Kit/SM_WRK_"
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SDL = unreal.SubobjectDataBlueprintFunctionLibrary
EAL = unreal.EditorAssetLibrary
BEL = unreal.BlueprintEditorLibrary

# piece: (nav box centre cm, half extents cm) - run modules: x 0..500, the wall plate plus the generator's margin
PIECES = {
    "BulkTall_A": ((250.0, 0.0), (250.0, 50.0)),
    "BulkTall_B": ((250.0, 0.0), (250.0, 50.0)),
    "SuperWall": ((250.0, 0.0), (250.0, 50.0)),
    "HullTall": ((250.0, 0.0), (250.0, 75.0)),
    "Break_A": ((250.0, 0.0), (250.0, 90.0)),
    "Break_B": ((250.0, 0.0), (250.0, 90.0)),
    "FrameTall_A": ((0.0, 0.0), (90.0, 95.0)),
    "FrameTall_B": ((0.0, 0.0), (90.0, 95.0)),
}


def _named(bp):
    out = {}
    for handle in list(SDS.k2_gather_subobject_data_for_blueprint(bp)):
        data = SDL.get_data(handle)
        template = SDL.get_object(data)
        if template is None or isinstance(template, unreal.Actor):
            out.setdefault("__actor__", (handle, template))
            continue
        out[str(SDL.get_variable_name(data))] = (handle, template)
        if isinstance(template, unreal.SceneComponent) and SDL.is_root_component(data):
            out["__root__"] = (handle, template)
    return out


def _add(bp, parent, cls, name):
    handle, fail = SDS.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=parent, new_class=cls,
                                                                      blueprint_context=bp))
    if not fail.is_empty():
        raise RuntimeError("%s: adding %s failed: %s" % (bp.get_name(), name, fail))
    SDS.rename_subobject(handle, unreal.Text(name))
    return handle


def build(piece):
    name = "BP_WRK_" + piece
    path = HOME + "/" + name
    mesh = unreal.load_asset(KIT + piece)
    if mesh is None:
        raise RuntimeError("SM_WRK_%s is not imported" % piece)
    created = not EAL.does_asset_exist(path)
    if created:
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", unreal.Actor)
        bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, HOME, unreal.Blueprint, factory)
    else:
        bp = unreal.load_asset(path)
    named = _named(bp)
    if "__root__" not in named:
        _add(bp, named["__actor__"][0], unreal.SceneComponent, "DefaultSceneRoot")
        named = _named(bp)
    root_handle = named["__root__"][0]
    if "StaticMesh" not in named:
        _add(bp, root_handle, unreal.StaticMeshComponent, "StaticMesh")
    if "NavBlock" not in named:
        _add(bp, root_handle, unreal.BoxComponent, "NavBlock")
    named = _named(bp)
    named["__root__"][1].set_editor_property("mobility", unreal.ComponentMobility.STATIC)
    sm = named["StaticMesh"][1]
    sm.set_editor_property("static_mesh", mesh)
    sm.set_editor_property("mobility", unreal.ComponentMobility.STATIC)
    G.set_collision(sm, "wall")
    (cx, cy), (hx, hy) = PIECES[piece]
    hi = mesh.get_bounding_box().max.z
    box = named["NavBlock"][1]
    box.set_editor_property("mobility", unreal.ComponentMobility.STATIC)
    box.set_editor_property("relative_location", unreal.Vector(cx, cy, (hi - 500.0) * 0.5))
    box.set_editor_property("box_extent", unreal.Vector(hx, hy, (hi + 500.0) * 0.5))
    box.set_collision_profile_name("NoCollision")
    box.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    box.set_editor_property("generate_overlap_events", False)
    box.set_editor_property("can_ever_affect_navigation", True)
    box.set_editor_property("dynamic_obstacle", True)
    box.set_editor_property("area_class_override", unreal.NavArea_Null)
    box.set_editor_property("use_system_default_obstacle_area_class", False)
    box.set_editor_property("hidden_in_game", True)
    BEL.compile_blueprint(bp)
    saved = EAL.save_loaded_asset(bp, False)
    return "%s %s saved=%s" % (name, "created" if created else "updated", saved)


def verify():
    out = []
    for piece in PIECES:
        bp = unreal.load_asset(HOME + "/BP_WRK_" + piece)
        if bp is None:
            out.append(piece + " MISSING")
            continue
        named = _named(bp)
        sm, box = named["StaticMesh"][1], named["NavBlock"][1]
        out.append("%s mesh=%s nav=%s area=%s ext=%s" % (
            piece, sm.get_editor_property("static_mesh").get_name(), box.get_editor_property("can_ever_affect_navigation"),
            box.get_editor_property("area_class_override").get_name() if box.get_editor_property("area_class_override") else None,
            box.get_editor_property("box_extent")))
    return out


def run():
    return [build(p) for p in PIECES] + verify()
