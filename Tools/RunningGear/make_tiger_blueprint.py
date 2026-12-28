"""Sets the detail levels of the live-track mesh and makes Ger_Vehicle_TigerH1_LiveTracks, a child of the regular Tiger H1.
Needs an editor build that has UTrackSuspensionComponent and UTrackLinkAnimInstance."""
import unreal

TIGER = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/Tiger/"
OUT = TIGER + "LiveTracks/"
NAME = "Ger_Vehicle_TigerH1_LiveTracks"
SCREEN_SIZES = (1.0, 0.22, 0.09)
STRIDE_LAST_LEVEL = 4
EAL = unreal.EditorAssetLibrary
SUBOBJECTS, SUBLIB = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem), unreal.SubobjectDataBlueprintFunctionLibrary


def say(*parts):
    print("ZZ", *parts)


def set_detail_levels(mesh):
    infos = mesh.get_editor_property("lod_info")
    for level, info in enumerate(infos):
        info.set_editor_property("screen_size", unreal.PerPlatformFloat(SCREEN_SIZES[level]))
        if level == 2:
            unused = []
            for prefix in ("T_L", "T_R"):
                for number in range(1, 97):
                    if (number - 1) % STRIDE_LAST_LEVEL:
                        bone = unreal.BoneReference()
                        bone.set_editor_property("bone_name", "%s%d" % (prefix, number))
                        unused.append(bone)
            info.set_editor_property("bones_to_remove", unused)
        infos[level] = info
    mesh.set_editor_property("lod_info", infos)
    say([(i.get_editor_property("screen_size"), len(i.get_editor_property("bones_to_remove"))) for i in mesh.get_editor_property("lod_info")])
    EAL.save_loaded_asset(mesh)


def component(blueprint, name):
    for handle in SUBOBJECTS.k2_gather_subobject_data_for_blueprint(blueprint):
        data = SUBOBJECTS.k2_find_subobject_data_from_handle(handle)
        if str(SUBLIB.get_variable_name(data)) == name:
            return handle, SUBLIB.get_object_for_blueprint(data, blueprint)
    return None, None


def main():
    mesh = unreal.load_asset(OUT + "SK_TigerH1_LiveTracks")
    set_detail_levels(mesh)
    path = OUT + NAME
    if EAL.does_asset_exist(path):
        blueprint = unreal.load_asset(path)
    else:
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", EAL.load_blueprint_class(TIGER + "Ger_Vehicle_TigerH1"))
        blueprint = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, OUT[:-1], unreal.Blueprint, factory)
    _, track_mesh = component(blueprint, "TrackMesh")
    say("template", track_mesh.get_path_name())
    old_materials = list(track_mesh.get_editor_property("override_materials"))
    track_mesh.set_editor_property("skeletal_mesh_asset", mesh)
    track_mesh.set_editor_property("anim_class", unreal.TrackLinkAnimInstance.static_class())
    # The wheels keep the paint of the regular Tiger, the links use the material of the mesh.
    track_mesh.set_editor_property("override_materials", old_materials[:1])
    if component(blueprint, "TrackSuspension")[0] is None:
        root = SUBOBJECTS.k2_gather_subobject_data_for_blueprint(blueprint)[0]
        params = unreal.AddNewSubobjectParams()
        params.set_editor_property("parent_handle", root)
        params.set_editor_property("new_class", unreal.TrackSuspensionComponent.static_class())
        params.set_editor_property("blueprint_context", blueprint)
        handle, reason = SUBOBJECTS.add_new_subobject(params)
        say("suspension", reason, SUBOBJECTS.rename_subobject(handle, "TrackSuspension"))
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    EAL.save_loaded_asset(blueprint)
    _, track_mesh = component(blueprint, "TrackMesh")
    for name in ("skeletal_mesh_asset", "anim_class", "override_materials", "physics_asset_override"):
        say(name, track_mesh.get_editor_property(name))
    _, regular = component(unreal.load_asset(TIGER + "Ger_Vehicle_TigerH1"), "TrackMesh")
    say("regular still", regular.get_editor_property("skeletal_mesh_asset"), regular.get_editor_property("anim_class"))
    say("done", component(blueprint, "TrackSuspension")[1])


main()
