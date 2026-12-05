"""Renders the StG 44 Burrower (cellar miner body, StG 44 in the gun socket, aiming) for the Burrower StG 44 field
kit icon, with Saved/ClaudeExports/TechIcons/ue_render_unit.py. Writes renders/Burrower_STG_color.png + _mask.png
(and a second, slightly turned pose Burrower_STG_B). Run in a rendering editor (not -nullrhi), e.g. headless with
-RenderOffscreen: "-ExecCmds=py <this file>". Captures on editor ticks after a wait (see CAPTURE_AT_SECONDS).
"""
import unreal

TECH_ICONS = "D:/UE5Projects/RTS_Survival/Saved/ClaudeExports/TechIcons/"
exec(open(TECH_ICONS + "ue_render_unit.py").read())

SQ = "/Game/RTS_Survival/Blueprints/Squads/"
ANIMS = SQ + "SquadUnits/Anims/"
BURROWER = SQ + "Ger/Burrowers/Mesh/SK_BurrowerKumpel"
STG44 = SQ + "InfantryWeapons/German/STG44/Meshes/SM_Weapon_MP44"
AIM = ANIMS + "AO_Rifle_Standing/Aim_Space_Ironsights"
SK_COMP = "SkeletalMeshComponent0"
# Weapon offset copied from the squad unit Blueprints (Weapon child actor on GunSocket).
GUN_ON_SOCKET = dict(attach_to=SK_COMP, attach_socket="GunSocket", rel_loc=(-16.24, 5.25, 1.79),
                     rel_rot=(2.0, -5.0, -179.92))

POSES = {
    "Burrower_STG": -70.0,
    "Burrower_STG_B": -100.0,
}

# One -ExecCmds script never lets the engine tick, so materials still compiling or loading from the DDC draw as the
# grey default material and textures stay unstreamed. Capture on post-tick callbacks instead: warm the assets up,
# then render after the shaders and textures had real time to arrive, then once more, then quit.
CAPTURE_AT_SECONDS = (25.0, 50.0)
QUIT_AT_SECONDS = 55.0
_state = {"elapsed": 0.0, "done": set(), "handle": None}


def _render_all(label):
    for name, yaw in POSES.items():
        try:
            render_scene(name, [dict(asset=BURROWER, yaw=yaw, anim=AIM, anim_time=1.0),
                                dict(asset=STG44, **GUN_ON_SOCKET)])
            unreal.log("BURROWER_ICON rendered %s %s" % (name, label))
        except Exception as error:  # noqa: BLE001
            unreal.log_error("BURROWER_ICON FAILED %s %s" % (name, error))


def _on_tick(delta_seconds):
    _state["elapsed"] += delta_seconds
    for index, at in enumerate(CAPTURE_AT_SECONDS):
        if _state["elapsed"] >= at and index not in _state["done"]:
            _state["done"].add(index)
            _render_all("after %.0f s" % _state["elapsed"])
    if _state["elapsed"] >= QUIT_AT_SECONDS:
        unreal.unregister_slate_post_tick_callback(_state["handle"])
        unreal.SystemLibrary.quit_editor()


# Warm-up capture: loads the meshes, materials and anim so their shaders and textures start arriving.
_render_all("warm-up")
_state["handle"] = unreal.register_slate_post_tick_callback(_on_tick)
