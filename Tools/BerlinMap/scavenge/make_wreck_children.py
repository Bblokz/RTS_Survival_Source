# Creates the Berlin scavengeable wreck children of ScavObj_Berlin_WreckBase, copying hull, turret, decals and the
# nav obstacle from the decorative BP_Env_Destroyed* originals so a swapped actor looks the same.
# Run inline in the editor's Python (paste the text; do not `py <file>` it inside execute_python).
# The base (ScavObj_Berlin_WreckBase) is a duplicate of BP_Env_DestroyedT34 reparented to Bp_ScavengableObject_Tank;
# its components are StaticMesh (hull, the scav mesh), StaticMesh1 (turret), Decal, Decal1.
import unreal

SUB = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
LIB = unreal.SubobjectDataBlueprintFunctionLibrary
BEL = unreal.BlueprintEditorLibrary
EAL = unreal.EditorAssetLibrary

DEST = "/Game/RTS_Survival/Blueprints/Environment/Berlin/ScavengeWrecks"
BASE = DEST + "/ScavObj_Berlin_WreckBase"
SRC = "/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Military/DestTanks/"
CRUSH = unreal.CrushDestructionType

# name: (original, turret component in original or None, subtype, damage reduction, crush type, scale min/max, offset min/max)
WRECKS = {
    "T34": ("BP_Env_DestroyedT34", "StaticMesh1", "TANK_T34_76", 15.0, "MEDIUM_OR_HEAVY_TANK", 0.8, 1.33, 0.0, 150.0),
    "PzII": ("BP_Env_DestroyedPzII", "Turret", "TANK_PZ_II_F", 10.0, "MEDIUM_OR_HEAVY_TANK", 0.8, 1.33, 50.0, 150.0),
    "PzIII": ("BP_Env_DestroyedPzIII", None, "TANK_PZ_III_J", 15.0, "MEDIUM_OR_HEAVY_TANK", 0.8, 1.33, 50.0, 290.0),
    "KV1E": ("BP_Env_Destroyed_KV1E", "Turret", "TANK_KV_1E", 15.0, "HEAVY_TANK", 0.8, 1.33, 50.0, 290.0),
    "IS3": ("BP_Env_Destroyed_IS_3", "Turret", "TANK_IS_3", 15.0, "HEAVY_TANK", 1.0, 2.0, 100.0, 350.0),
    "Pz38T": ("BP_Env_DestroyedPz38T", "Turret", "TANK_PZ38T", 10.0, "MEDIUM_OR_HEAVY_TANK", 0.8, 1.33, 50.0, 150.0),
}

# Actor-relative turret transform (location, Rotator(roll, pitch, yaw)) for originals whose turret sits on socket T_0.
TURRET_ON_SOCKET = {
    "KV1E": ((133.297, 44.162, 142.380), (0.0, 0.0, 0.0)),
    "IS3": ((74.133, 0.0, 146.456), (0.0, 0.0, 30.0)),
}

SCENE_PROPS =["relative_location", "relative_rotation", "relative_scale3d"]
MESH_PROPS = ["static_mesh", "override_materials", "can_ever_affect_navigation", "cast_shadow"]
DECAL_PROPS = ["decal_material", "decal_size", "sort_order", "fade_screen_size"]


def templates(bp):
    out = {}
    for handle in SUB.k2_gather_subobject_data_for_blueprint(bp):
        obj = LIB.get_object_for_blueprint(LIB.get_data(handle), bp)
        if obj is not None:
            out[obj.get_name().replace("_GEN_VARIABLE", "")] = obj
    return out


def copy_props(src, dst, props):
    for prop in props:
        dst.set_editor_property(prop, src.get_editor_property(prop))


def make_child(name):
    original, turret_name, subtype, damage_reduction, crush, s_min, s_max, o_min, o_max = WRECKS[name]
    path = f"{DEST}/ScavObj_Berlin_{name}_Wreck"
    if not EAL.does_asset_exist(path):
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", unreal.load_asset(BASE).generated_class())
        unreal.AssetToolsHelpers.get_asset_tools().create_asset(path.split("/")[-1], DEST, unreal.Blueprint, factory)
    bp = unreal.load_asset(path)
    BEL.compile_blueprint(bp)
    src = templates(unreal.load_asset(SRC + original))
    dst = templates(bp)
    copy_props(src["StaticMesh"], dst["StaticMesh"], SCENE_PROPS + MESH_PROPS)
    if turret_name:
        copy_props(src[turret_name], dst["StaticMesh1"], SCENE_PROPS + MESH_PROPS)
        if name in TURRET_ON_SOCKET:
            # The KV-1E and IS-3 originals attach the turret to the hull's socket T_0; the base's StaticMesh1 hangs off
            # the root, so use the turret's actor-relative transform (measured on a spawned original, hull at identity).
            loc, rot = TURRET_ON_SOCKET[name]
            dst["StaticMesh1"].set_editor_property("relative_location", unreal.Vector(*loc))
            dst["StaticMesh1"].set_editor_property("relative_rotation", unreal.Rotator(*rot))
    else:
        dst["StaticMesh1"].set_editor_property("static_mesh", None)
    for decal in ("Decal", "Decal1"):
        copy_props(src[decal], dst[decal], SCENE_PROPS + DECAL_PROPS)
    nav_src = src["RTSNavCollisionEnvObstacle"]
    dst["NavModifier"].set_editor_property("area_class", nav_src.get_editor_property("area_class"))
    dst["NavModifier"].set_editor_property("failsafe_extent", nav_src.get_editor_property("failsafe_extent"))
    BEL.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property("Tank Subtype", getattr(unreal.TankSubtype, subtype))
    cdo.set_editor_property("DamageReduction", damage_reduction)
    cdo.set_editor_property("CrushType", getattr(CRUSH, crush))
    cdo.set_editor_property("DecalScaleMin", s_min)
    cdo.set_editor_property("DecalScaleMax", s_max)
    cdo.set_editor_property("DecalOffsetMin", o_min)
    cdo.set_editor_property("DecalOffsetMax", o_max)
    return path


def make_all():
    return [make_child(name) for name in WRECKS]
