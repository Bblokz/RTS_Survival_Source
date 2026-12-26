"""Reads the player's real camera: arm length, tilt, field of view (read-only)."""
import unreal
BP = "/Game/RTS_Survival/Blueprints/Player/RTS_BP_CameraPawn"
SUB, LIB = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem), unreal.SubobjectDataBlueprintFunctionLibrary
bp = unreal.load_asset(BP)
for h in SUB.k2_gather_subobject_data_for_blueprint(bp):
    o = LIB.get_object_for_blueprint(LIB.get_data(h), bp)
    if isinstance(o, unreal.SpringArmComponent):
        print("TOWER arm", o.get_name(), "length", o.target_arm_length, "rot", o.get_editor_property("relative_rotation"), "loc", o.get_editor_property("relative_location"),
              "socket", o.socket_offset, "target", o.target_offset, "collision", o.do_collision_test)
    elif isinstance(o, unreal.CameraComponent):
        print("TOWER camera", o.get_name(), "fov", o.field_of_view, "rot", o.get_editor_property("relative_rotation"), "loc", o.get_editor_property("relative_location"))
