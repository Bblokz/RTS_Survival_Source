"""Renders the Harvester Scavenging tech icon scenes (harvester sawing into a wreck) in a throwaway RHI editor.

Run (no -nullrhi: scene captures need a GPU):
  UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject -unattended -nosplash -NoLiveCoding -NoSound
      -DisablePlugins=Fab,BpGeneratorUltimate
      -ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall
      -ExecCmds="py D:/UE5Projects/RTS_Survival/Source/Tools/TechSetup/HarvesterScavenging/render_harvester_scavenging.py"
Writes <job>_color.png / <job>_mask.png to Saved/ClaudeExports/TechIcons/renders (ue_render_unit.RENDER_DIR), then
quits the editor. Every job is rendered twice with a pause in between: the first capture can catch unstreamed
(flat grey) textures. compose_tech_icons.py --harvester-scavenging turns the renders into the icon.
"""
import time

import unreal

RENDER_SCRIPT = r"D:/UE5Projects/RTS_Survival/Saved/ClaudeExports/TechIcons/ue_render_unit.py"
exec(open(RENDER_SCRIPT).read())  # noqa: S102 - the studio renderer is a plain script, not a module

V = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/"
HARVESTER_PZ1 = V + "Ger_Light/Panzer1/Ger_Harvester_Panzer1"
HARVESTER_PZ4 = V + "Ger_Medium/PanzerIV/Harvester/Ger_Harvester_PanzerIV"
WRECKS = "/Game/RTS_Survival/Blueprints/Environment/ScavengeObjects/DestroyedTanks/German/"
WRECK_38T = WRECKS + "Light/PZ38T/SM_PZ38_T_Destroyed_1"
WRECK_PZIV = WRECKS + "Medium/PZIV/SM_PzIV_Destroyed"

# Camera azimuth -30: screen-right is about world (0.5, 0.87). Harvester yaw -60 faces (0.5, -0.87): towards the
# viewer and screen-left, so the wreck goes ahead of it on that line.
JOBS = {
    "HarvScav_Pz1_38T": [dict(asset=HARVESTER_PZ1, yaw=-60.0, hide=("Crew",)),
                         dict(asset=WRECK_38T, loc=(260.0, -450.0, 0.0), yaw=20.0)],
    "HarvScav_Pz4_38T": [dict(asset=HARVESTER_PZ4, yaw=-60.0, hide=("Crew",)),
                         dict(asset=WRECK_38T, loc=(330.0, -570.0, 0.0), yaw=20.0)],
    "HarvScav_Pz4_PzIV": [dict(asset=HARVESTER_PZ4, yaw=-60.0, hide=("Crew",)),
                          dict(asset=WRECK_PZIV, loc=(350.0, -610.0, 0.0), yaw=35.0)],
    # Wreck alone, for a dimmed background layer if the composite needs one.
    "HarvScav_Wreck38T": [dict(asset=WRECK_38T, yaw=20.0)],
}

WARMUP_SECONDS = 25.0
SECOND_PASS_SECONDS = 20.0
_state = {"phase": 0, "t0": time.time(), "handle": None}


def _render_all(tag):
    for name, parts in JOBS.items():
        try:
            render_scene(name, parts)
        except Exception as error:  # noqa: BLE001 - keep the batch going
            unreal.log_error(f"HARVSCAV_RENDER_FAIL {tag} {name}: {error!r}")
    unreal.log(f"HARVSCAV_RENDER pass {tag} done")


def _tick(delta_seconds):
    elapsed = time.time() - _state["t0"]
    if _state["phase"] == 0 and elapsed > WARMUP_SECONDS:
        clear_studio()
        _render_all("warmup")
        _state.update(phase=1, t0=time.time())
    elif _state["phase"] == 1 and elapsed > SECOND_PASS_SECONDS:
        _render_all("final")
        _state["phase"] = 2
        unreal.unregister_slate_post_tick_callback(_state["handle"])
        unreal.log("HARVSCAV_RENDER finished")
        unreal.SystemLibrary.quit_editor()


_state["handle"] = unreal.register_slate_post_tick_callback(_tick)
unreal.log("HARVSCAV_RENDER scheduled")
