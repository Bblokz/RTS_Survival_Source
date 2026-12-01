"""Viewport shots of the Shield banners on Ger_Berlin (send through UECP execute_python, one shot per call).

SHOT = name of a pose below; OUT = folder. The owner pose is solved by banner_owner_camera_pnp.py from layout_A.png
(27 points, 2.1 px RMS): camera at UE (-2363, -16588, 4639), yaw -0.3, pitch -28.45, hfov 77.7 deg over the 1300 px
concept frame (principal point ~(600, 275)). Crop the viewport shot to that frame afterwards (crop_owner_frame()).
"""
import unreal

POSES = {
    # name: (location, (pitch, yaw))
    'owner': ((-2362.9, -16588.3, 4638.8), (-28.45, -0.3)),
}


def set_pose(name):
    loc, (pitch, yaw) = POSES[name]
    unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(
        unreal.Vector(*loc), unreal.Rotator(roll=0.0, pitch=pitch, yaw=yaw))
