"""Renders the cut-out Panther G with the Sperber lamp for the research icon (compose_sperber_icon.py).
Uses Saved/ClaudeExports/TechIcons/ue_render_unit.py: writes renders/PantherG_Sperber_color.png and _mask.png.
Run in a rendering editor (not -nullrhi), headless with -RenderOffscreen: "-ExecCmds=py <copy of this file>".
Captures on editor post-ticks after a wait: a single -ExecCmds pass draws grey default materials.
"""
import json

import unreal

exec(open("D:/UE5Projects/RTS_Survival/Saved/ClaudeExports/TechIcons/ue_render_unit.py").read())  # noqa: S102

PLACEMENTS = "D:/UE5Projects/RTS_Survival/Saved/ClaudeExports/LampBeams/final/placements.json"
PANTHER_G = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/PantherG/Ger_Vehicle_PantherG"
LAMP_MESH = "/Game/RTS_Survival/Blueprints/TechTree/GerTechs/FieldKits/SperberNightSight/SM_SperberLamp"
CAPTURE_AT_SECONDS = (25.0, 45.0)
QUIT_AT_SECONDS = 50.0
_state = {"elapsed": 0.0, "done": set(), "handle": None}


def render_icon(label):
    try:
        with open(PLACEMENTS) as handle:
            spec = json.load(handle)["SM_PantherG_Turret"]
        # The turret child actor component sits where the turret mesh does (relative identity) at rest.
        parts = [
            dict(asset=PANTHER_G, yaw=-60.0, hide=("Selection", "Collision", "Decal", "Preview")),
            dict(asset=LAMP_MESH, yaw=0.0, attach_to="Turret", rel_loc=tuple(spec["location_cm"]),
                 rel_rot=(0.0, spec["pitch_degrees"], 0.0)),
        ]
        spawned = []
        try:
            actors, comps = _stage_parts(parts, spawned)
            # Frame on the tank only: the 9 m beam would shrink it to a speck.
            tank_comps = [c for c in comps if c.get_owner() != spawned[1]]
            _capture_staged("PantherG_Sperber", actors, tank_comps, spawned, res=1024, padding=1.0)
        finally:
            _destroy(spawned)
        unreal.log("SPERBER_ICON pass %s done" % label)
    except Exception as error:  # noqa: BLE001
        unreal.log_error("SPERBER_ICON FAILED %s %s" % (label, error))


def on_tick(delta_seconds):
    _state["elapsed"] += delta_seconds
    for index, at in enumerate(CAPTURE_AT_SECONDS):
        if _state["elapsed"] >= at and index not in _state["done"]:
            _state["done"].add(index)
            render_icon("after %.0f s" % _state["elapsed"])
    if _state["elapsed"] >= QUIT_AT_SECONDS:
        unreal.unregister_slate_post_tick_callback(_state["handle"])
        unreal.SystemLibrary.quit_editor()


render_icon("warm-up")
_state["handle"] = unreal.register_slate_post_tick_callback(on_tick)
