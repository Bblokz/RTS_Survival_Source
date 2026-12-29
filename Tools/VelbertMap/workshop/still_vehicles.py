"""Still meshes of German vehicles for the workshop yard: every visible mesh of the vehicle Blueprint in one static mesh, with its own materials. The Blueprints are only read.

    WS_MODE=list   writes what each Blueprint is made of to V:/RR_Velbert/workshop/probe/vehicles.json, saves nothing
    WS_MODE=bake   writes SM_VEL_Still_<Name> into the Workshop folder
"""
import json
import os
import traceback

import unreal

V = "/Game/RTS_Survival/Blueprints/GroundVehicles/"
T = V + "TrackBasedVehicle/"
OUT = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Workshop/Vehicles/"
MODE = os.environ.get("WS_MODE", "list")
VEHICLES = {
    "PantherG": T + "Ger_Heavy/PantherG/Ger_Vehicle_PantherG",
    "TigerH1": T + "Ger_Heavy/Tiger/Ger_Vehicle_TigerH1",
    "TigerII": T + "Ger_Heavy/TigerII/Ger_Vehicle_TigerII",
    "PanzerIV": T + "Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H",
    "JagdPanther": T + "Ger_Heavy/JagdPanther/Ger_Vehicle_JagdPanther",
    "OpelSupply": V + "SupplyTruck/BP_Ger_OpelSupplyTruck",
}


LEAVE_OUT = ("Driver",)                                                      # would stand in its bind pose


def say(text):
    unreal.log("WSP " + str(text))


def mesh_of(comp):
    if isinstance(comp, unreal.StaticMeshComponent):
        return comp.get_editor_property("static_mesh")
    return comp.get_skeletal_mesh_asset() if isinstance(comp, unreal.SkeletalMeshComponent) else None


def parts(actor, depth=0):
    """Rows (component, mesh) of the actor and of its child actors."""
    out = []
    for comp in actor.get_components_by_class(unreal.MeshComponent):
        mesh = mesh_of(comp)
        if mesh:
            out.append((comp, mesh, depth))
    for child in actor.get_components_by_class(unreal.ChildActorComponent):
        inner = child.get_editor_property("child_actor")
        if inner and depth < 3:
            out += parts(inner, depth + 1)
    return out


def rows(actor):
    out = []
    for comp, mesh, depth in parts(actor):
        t, size = comp.get_world_transform(), mesh.get_bounds().box_extent
        r = t.rotation.rotator()
        out.append(dict(comp=comp.get_name(), owner=comp.get_owner().get_class().get_name(), mesh=mesh.get_path_name().split(".")[0], depth=depth,
                        visible=bool(comp.get_editor_property("visible")), hidden=bool(comp.get_editor_property("hidden_in_game")),
                        at=[round(v, 1) for v in (t.translation.x, t.translation.y, t.translation.z)], yaw=round(r.yaw, 1), pitch=round(r.pitch, 1), roll=round(r.roll, 1),
                        half=[round(v) for v in (size.x, size.y, size.z)],
                        materials=[m.get_path_name().split(".")[0] if m else None for m in comp.get_materials()]))
    return out


def lasting(material):
    """The asset behind a material that a construction script made."""
    while isinstance(material, unreal.MaterialInstanceDynamic):
        material = material.get_editor_property("parent")
    return material


def bake(name, actor):
    """One static mesh of all visible parts; its origin is the vehicle's own, wheels on z = 0 as in the game."""
    gs, edits = unreal.GeometryScript_AssetUtils, unreal.GeometryScript_MeshEdits
    whole, materials = unreal.DynamicMesh(), []
    options = unreal.GeometryScriptCopyMeshFromAssetOptions()
    for comp, mesh, _depth in parts(actor):
        if not comp.get_editor_property("visible") or comp.get_editor_property("hidden_in_game") or comp.get_name() in LEAVE_OUT:
            continue
        one = unreal.DynamicMesh()
        if isinstance(mesh, unreal.SkeletalMesh):
            gs.copy_mesh_from_skeletal_mesh(mesh, one, options, unreal.GeometryScriptMeshReadLOD())
        else:
            gs.copy_mesh_from_static_mesh_v2(mesh, one, options, unreal.GeometryScriptMeshReadLOD(), False)
        own = [lasting(m) for m in comp.get_materials()]
        own = [m or own[0] for m in own]                                           # an empty slot (gun of the King Tiger) takes the first one
        got = edits.append_mesh_with_materials(whole, materials, one, own, comp.get_world_transform())
        materials = list(next(v for v in (got if isinstance(got, tuple) else (got,)) if isinstance(v, unreal.Array)))
        say("   %s + %s: %d triangles, materials %s" % (name, comp.get_name(), one.get_triangle_count(), [m.get_name() if m else None for m in own]))
    path = OUT + "SM_VEL_Still_" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)                              # my own, made by this script
    create = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    for key, value in dict(enable_recompute_normals=False, enable_recompute_tangents=True, enable_collision=False).items():
        create.set_editor_property(key, value)
    got = unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(whole, path, create)
    mesh = next(v for v in (got if isinstance(got, tuple) else (got,)) if isinstance(v, unreal.StaticMesh))
    mesh.set_editor_property("static_materials", [unreal.StaticMaterial(material_interface=m, material_slot_name="Slot%02d" % i) for i, m in enumerate(materials)])
    sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    nanite = mesh.get_editor_property("nanite_settings")
    nanite.set_editor_property("enabled", False)
    mesh.set_editor_property("nanite_settings", nanite)
    o = unreal.EditorScriptingMeshReductionOptions()
    o.set_editor_property("auto_compute_lod_screen_size", False)
    o.set_editor_property("reduction_settings", [unreal.EditorScriptingMeshReductionSettings(*p) for p in ((0.7, 1.0), (0.32, 0.45), (0.12, 0.16))])
    sms.set_lods(mesh, o)
    unreal.EditorAssetLibrary.save_loaded_asset(mesh, False)
    box = mesh.get_bounding_box()
    say("STILL %s lods %s box %s %s slots %s" % (name, [mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())], [round(v) for v in (box.min.x, box.min.y, box.min.z)], [round(v) for v in (box.max.x, box.max.y, box.max.z)],
                                                 [s.material_interface.get_name() if s.material_interface else "NONE" for s in mesh.static_materials]))


found = {}
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
for name, path in VEHICLES.items():
    cls = unreal.load_asset(path).generated_class() if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    actor = actors.spawn_actor_from_class(cls, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0)) if cls else None
    if actor is None:
        say("FAILED no vehicle " + path)
        continue
    try:
        if MODE == "bake":
            bake(name, actor)
        else:
            found[name] = rows(actor)
            say("%s %s" % (name, [(r["comp"], r["mesh"].split("/")[-1], r["visible"]) for r in found[name]]))
    except Exception:  # noqa: BLE001
        say("FAILED %s %s" % (name, traceback.format_exc()[-700:].replace("\n", " | ")))
    actors.destroy_actor(actor)
if found:
    json.dump(found, open("V:/RR_Velbert/workshop/probe/vehicles.json", "w"), indent=0)
say("RESULT")
