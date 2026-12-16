"""Imports both roof shrapnel kit icons (compose_roof_shrapnel_icon.py output, copied next to this file) over their
textures with the field kit icon settings (setup_field_kit_roof_grenade.step_icon). Throwaway headless editor:
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -nullrhi -unattended -nosplash -NoLiveCoding
    "-ExecCmds=py D:/UE5Projects/RTS_Survival/Source/Tools/FieldKits/icons/import_roof_shrapnel_icons.py"
Hold Saved/AgentLocks/fieldkit_shared_assets.lockdir while it runs. Grep FIELDKIT_SETUP in the log.
"""
import sys
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import setup_field_kit_roof_grenade as kit  # noqa: E402

try:
    for name in ("T_TechIcon_FieldKitRoofShrapnel", "T_TechIcon_FieldKitTwinRoofShrapnel"):
        kit.ICON = kit.ICON.rsplit("/", 1)[0] + "/" + name
        kit.step_icon()
    kit.log("RESULT " + ("PASS" if not kit.FAILURES else "FAIL " + " | ".join(kit.FAILURES)))
finally:
    unreal.SystemLibrary.quit_editor()
