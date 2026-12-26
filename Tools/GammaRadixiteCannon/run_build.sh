#!/bin/sh
# Headless asset build. usage: run_build.sh [steps]   (see ue_build.py; default own assets only)
export MSYS_NO_PATHCONV=1
. "$(dirname "$0")/own_settings.sh"
export GC_STEPS="${1:-mesh,anim,turret,bxp}"
LOG=D:/UE5Projects/RTS_Survival/Saved/GammaCannon/build_editor.log
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" \
  D:/UE5Projects/RTS_Survival/RTS_Survival.uproject -run=pythonscript \
  -script="D:/UE5Projects/RTS_Survival/Source/Tools/GammaRadixiteCannon/ue_build.py" \
  -nullrhi -unattended -nosplash -nosound -DisablePlugins=Fab -NoLiveCoding -GameUserSettingsINI="$OWN_SETTINGS" -abslog=$LOG > /dev/null 2>&1
echo "exit $?"
grep -E "GCBUILD|Traceback|LogPython: Error|LogBlueprint: Error|LogFbx: (Error|Warning)" $LOG | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-900
