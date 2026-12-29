"""Warm-up of the skin without C++: a part that wears M_VEL_DTH_Cover and is drawn from the start of the match, where nobody can see it.
What is drawn for the first time is grey until its shader is ready; without this, grey slabs lie there for a moment when the first canister bursts.
One piece lies 500 m below one corner of the map, the other hangs 500 m above the opposite one: the box round both holds every camera, so it is always drawn.
    sh run_assets.sh <this file> skin_warm                trial: actor of its own on the map copy Tests/VEL_DTH_RealMap8 (made from VEL_DTH_RealMap7)
    DTH_LIVE=1 sh run_assets.sh <this file> skin_warm     live, only in main's window: the part goes into BP_VEL_DTH_DeadCanister_Bare, which stands on the map already"""
import os
import sys
import traceback

LIVE = os.environ.get("DTH_LIVE") == "1"
os.environ["DTH_STEPS"] = "none"
if not LIVE:
    os.environ["DTH_TRIAL"] = "Trial7"
sys.path[:0] = ["D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/death"]
import unreal  # noqa: E402
import build_assets as ba  # noqa: E402

DEATH = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Death"
SKIN = DEATH + ("/Materials" if LIVE else "/Trial7") + "/M_VEL_DTH_Cover"
TILE = "/Game/RTS_Survival/Environment/PurpleDeathGrowth/Meshes/SM_PD_GroundTile"
CORNER = (100000.0, 100000.0, 50000.0)


def warm(bp):
    handles = ba.SDS.k2_gather_subobject_data_for_blueprint(bp)
    known = [h for h in handles if str(ba.SDL.get_variable_name(ba.SDL.get_data(h))) == "SkinWarmUp"]
    handle = known[0] if known else None
    if not handle:
        handle, why = ba.SDS.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=handles[0], new_class=unreal.InstancedStaticMeshComponent, blueprint_context=bp))
        if not ba.check(ba.SDL.is_handle_valid(handle), "add: %s" % why):
            return
        ba.SDS.rename_subobject(handle, unreal.Text("SkinWarmUp"))
    c = ba.SDL.get_object_for_blueprint(ba.SDL.get_data(handle), bp)
    skin = unreal.load_asset(SKIN)
    ba.check(skin, "no skin " + SKIN)
    c.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    c.set_editor_property("static_mesh", unreal.load_asset(TILE))
    c.set_editor_property("override_materials", [skin])
    c.set_editor_property("absolute_rotation", True)
    for k, v in dict(cast_shadow=False, receives_decals=False, affect_distance_field_lighting=False, can_ever_affect_navigation=False).items():
        c.set_editor_property(k, v)
    c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    c.clear_instances()
    for sign in (-1, 1):
        c.add_instance(unreal.Transform(location=unreal.Vector(*[sign * v for v in CORNER])))
    ba.say("warm-up in %s: %d pieces, wears %s" % (bp.get_name(), c.get_instance_count(), c.get_material(0).get_path_name()))


def run():
    if LIVE:
        bp = ba.make_bp("BP_VEL_DTH_DeadCanister_Bare", unreal.Actor)
        warm(bp)
        ba.finish(bp)
        return
    bp = ba.make_bp("BP_VEL_DTH_SkinWarmUp", unreal.Actor)
    warm(bp)
    made = ba.finish(bp)
    levels = unreal.EditorLoadingAndSavingUtils
    levels.load_map(DEATH + "/Tests/VEL_DTH_RealMap7")
    actor = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(made, unreal.Vector(-24300, 35200, 0))
    part = actor.get_component_by_class(unreal.InstancedStaticMeshComponent)
    ba.check(part and part.get_instance_count() == 2, "pieces on the map")
    ba.check(levels.save_map(actor.get_world(), DEATH + "/Tests/VEL_DTH_RealMap8"), "save map copy")


try:
    run()
except Exception:
    ba.fails.append(traceback.format_exc())
ba.say("WARM DONE fails=%d %s" % (len(ba.fails), ba.fails))
